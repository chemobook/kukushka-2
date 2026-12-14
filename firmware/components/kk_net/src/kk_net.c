#include "kk_net.h"

#include <string.h>
#include <sys/socket.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "mdns.h"

#include "kk_board.h"
#include "kk_clock.h"
#include "kk_settings.h"

static const char *TAG = "kk_net";

/* --- recovery policy -----------------------------------------------------
 *
 * The clock is configured over its own access point, so the AP must always be
 * reachable while the station has no usable link. Two timers enforce this:
 *
 *  - s_ap_restore_timer re-asserts WIFI_MODE_APSTA when the AP interface is
 *    found down (after the AP was stopped on purpose after a good join, or
 *    after a mode switch dropped it). It retries with a bounded backoff.
 *  - s_watchdog_timer periodically checks the driver mode, the AP interface
 *    and the station liveness, and repairs whatever drifted.
 *
 * The station reconnect retries 5 s, 10 s, 20 s, then every 30 s. A missing
 * router is never treated as fatal: the retries keep going and the AP stays
 * available for reconfiguration.
 */
#define KK_RECONNECT_MIN_MS 5000U
#define KK_RECONNECT_MAX_MS 30000U
#define KK_AP_RESTORE_FAST_MS 1500U
/* After the AP was intentionally stopped (ap_always == false) the station
 * gets a moment to recover before the radio is switched back to APSTA. */
#define KK_AP_RESTORE_SUPPRESSED_MS 15000U
#define KK_AP_RETRY_MIN_MS 2000U
#define KK_AP_RETRY_MAX_MS 30000U
#define KK_WATCHDOG_PERIOD_MS 10000U
#define KK_AP_DOWN_TICKS_TO_RESTART 2
#define KK_CONNECT_ATTEMPT_TIMEOUT_MS 45000
#define KK_AP_STOP_DELAY_US (120ULL * 1000 * 1000)
/* A disconnect raised by our own esp_wifi_disconnect() (network switch) must
 * not be treated as a link loss. The window is short and self-terminating. */
#define KK_IGNORE_DISCONNECT_MS 1500U

static SemaphoreHandle_t s_mtx;
static SemaphoreHandle_t s_join_mtx;
static struct {
    char ssid[KK_SSID_MAX + 1];
    char password[KK_PASS_MAX + 1];
    bool finish_setup;
    uint32_t started_ms;
} s_join;

static kk_net_status_t s_status;
static esp_netif_t *s_netif_ap;
static esp_netif_t *s_netif_sta;
static esp_timer_handle_t s_reconnect_timer;
static esp_timer_handle_t s_ap_stop_timer;
static esp_timer_handle_t s_ap_restore_timer;
static esp_timer_handle_t s_watchdog_timer;
static bool s_inited;
static bool s_mdns_started;
static bool s_sntp_started;
static volatile bool s_ap_running;     /* soft-AP interface is up (WIFI_EVENT_AP_START) */
static volatile bool s_sta_connected;  /* STA link up, waiting for or holding a lease */
static volatile bool s_sta_got_ip;     /* STA currently owns a valid lease */
static volatile bool s_sta_connecting; /* an esp_wifi_connect() attempt is in flight */
static volatile bool s_sta_cfg_valid;  /* a station configuration was accepted by the driver */
static volatile bool s_ap_suppressed;  /* AP was stopped on purpose after a good join */
static volatile uint32_t s_ignore_disconnect_until_ms;
static uint32_t s_retry_delay_ms = KK_RECONNECT_MIN_MS;
static uint32_t s_retry_count;
static uint32_t s_connect_started_ms;
static int s_ap_down_ticks;
static int s_ap_restore_failures;

static void schedule_reconnect(uint32_t delay_ms);
static void schedule_ap_restore(uint32_t delay_ms);
static void schedule_next_reconnect(void);
static void next_backoff(void);
static esp_err_t start_connect(const char *why);
static void ap_restore_cb(void *arg);
static void watchdog_cb(void *arg);
static void reconnect_cb(void *arg);

static esp_err_t configure_sta(const char *ssid, const char *password)
{
    wifi_config_t config = {0};
    size_t ssid_len = strlen(ssid);
    size_t password_len = strlen(password);
    if (!ssid_len || ssid_len > sizeof(config.sta.ssid) || password_len > sizeof(config.sta.password)) {
        return ESP_ERR_INVALID_ARG;
    }
    memcpy(config.sta.ssid, ssid, ssid_len);
    memcpy(config.sta.password, password, password_len);
    return esp_wifi_set_config(WIFI_IF_STA, &config);
}

static void set_join_status(bool pending, const char *error)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
    s_status.join_pending = pending;
    strlcpy(s_status.join_error, error, sizeof(s_status.join_error));
    xSemaphoreGive(s_mtx);
}

static void set_state(kk_wifi_state_t st)
{
    if (s_mtx) {
        xSemaphoreTake(s_mtx, portMAX_DELAY);
    }
    s_status.state = st;
    if (s_mtx) {
        xSemaphoreGive(s_mtx);
    }
}

static void set_error(const char *err)
{
    if (s_mtx) {
        xSemaphoreTake(s_mtx, portMAX_DELAY);
    }
    strlcpy(s_status.last_error, err ? err : "", sizeof(s_status.last_error));
    if (s_mtx) {
        xSemaphoreGive(s_mtx);
    }
}

/* Milliseconds since boot. 32-bit wraparound-safe arithmetic is used for the
 * timeouts below, so a clock running for weeks stays correct. */
static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* Remember the first error of a multi-step bring-up without aborting. */
static void keep_first_error(esp_err_t *first_err, esp_err_t err)
{
    if (err != ESP_OK && *first_err == ESP_OK) {
        *first_err = err;
    }
}

static void clear_sta_info(void)
{
    if (s_mtx) {
        xSemaphoreTake(s_mtx, portMAX_DELAY);
    }
    s_status.ip[0] = '\0';
    s_status.ssid[0] = '\0';
    s_status.rssi = 0;
    if (s_mtx) {
        xSemaphoreGive(s_mtx);
    }
}

/* The setup AP has to be reachable whenever the station cannot provide a
 * working network: that is the only way to configure or repair the clock. */
static bool ap_should_be_up(void)
{
    return kk_settings_ap_always() || !s_sta_got_ip;
}

static bool mode_has_ap(wifi_mode_t mode)
{
    return ((int)mode & (int)WIFI_MODE_AP) != 0;
}

static void next_backoff(void)
{
    if (s_retry_delay_ms < KK_RECONNECT_MIN_MS) {
        s_retry_delay_ms = KK_RECONNECT_MIN_MS;
    }
    s_retry_delay_ms = (s_retry_delay_ms >= KK_RECONNECT_MAX_MS) ? KK_RECONNECT_MAX_MS
                                                                : s_retry_delay_ms * 2;
}

static void reset_backoff(void)
{
    s_retry_delay_ms = KK_RECONNECT_MIN_MS;
    s_retry_count = 0;
}

/* True when the disconnect means "the router is not usable right now": keep
 * retrying slowly. Other reasons (beacon loss, deauth, AP restart) usually mean
 * the network was there a moment ago, so a fast retry is worth it. */
static bool reason_ap_absent(uint8_t reason)
{
    switch (reason) {
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_ASSOC_FAIL:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_CONNECTION_FAIL:
        return true;
    default:
        return false;
    }
}

static const char *disconnect_reason_name(uint8_t reason)
{
    switch (reason) {
    case WIFI_REASON_NO_AP_FOUND:
        return "no AP found";
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
        return "no compatible AP found";
    case WIFI_REASON_AUTH_FAIL:
        return "authentication failed";
    case WIFI_REASON_ASSOC_FAIL:
        return "association failed";
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        return "handshake timeout";
    case WIFI_REASON_CONNECTION_FAIL:
        return "connection failed";
    case WIFI_REASON_BEACON_TIMEOUT:
        return "beacon timeout";
    case WIFI_REASON_ASSOC_LEAVE:
        return "left the AP";
    case WIFI_REASON_ROAMING:
        return "roaming";
    default:
        return "other";
    }
}

static void start_mdns(void)
{
    if (s_mdns_started) {
        return;
    }
    if (mdns_init() != ESP_OK) {
        ESP_LOGW(TAG, "mdns init failed");
        return;
    }
    mdns_hostname_set("kukushka");
    mdns_instance_name_set("Kukushka 2.0");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
    s_mdns_started = true;
    ESP_LOGI(TAG, "mDNS: kukushka.local");
}

static void start_sntp_once(void)
{
    if (!s_sntp_started) {
        kk_clock_start_sntp();
        s_sntp_started = true;
    }
}

/* --- timers -------------------------------------------------------------- */

static void schedule_reconnect(uint32_t delay_ms)
{
    if (!s_reconnect_timer) {
        return;
    }
    esp_timer_stop(s_reconnect_timer);
    esp_timer_start_once(s_reconnect_timer, (uint64_t)delay_ms * 1000);
}

static void schedule_ap_restore(uint32_t delay_ms)
{
    if (!s_ap_restore_timer) {
        return;
    }
    esp_timer_stop(s_ap_restore_timer);
    esp_timer_start_once(s_ap_restore_timer, (uint64_t)delay_ms * 1000);
}

/* Keep the pending restore deadline. Repeated station disconnect events must
 * not postpone it forever: the AP has to come back even while the reconnect
 * attempts keep failing. */
static void ensure_ap_restore_scheduled(uint32_t delay_ms)
{
    if (!s_ap_restore_timer || esp_timer_is_active(s_ap_restore_timer)) {
        return;
    }
    esp_timer_start_once(s_ap_restore_timer, (uint64_t)delay_ms * 1000);
}

static void schedule_next_reconnect(void)
{
    uint32_t delay = s_retry_delay_ms;
    if (delay < KK_RECONNECT_MIN_MS) {
        delay = KK_RECONNECT_MIN_MS;
    }
    if (delay > KK_RECONNECT_MAX_MS) {
        delay = KK_RECONNECT_MAX_MS;
    }
    next_backoff();
    s_retry_count++;
    ESP_LOGI(TAG, "next reconnect in %u ms (attempt %u)", (unsigned)delay, (unsigned)s_retry_count);
    schedule_reconnect(delay);
}

/* Re-assert APSTA. Only called from timer callbacks (esp_timer task): the
 * driver may block while switching mode and the Wi-Fi event task must stay
 * responsive. `reconnect` asks for a station connect attempt afterwards, which
 * is only wanted when the AP is restored on its own (not while the caller is
 * in the middle of reconfiguring the station). */
static esp_err_t restore_apsta(const char *why, bool reconnect)
{
    wifi_mode_t mode = WIFI_MODE_NULL;
    esp_err_t err = esp_wifi_get_mode(&mode);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "%s: cannot read Wi-Fi mode (%s)", why, esp_err_to_name(err));
        return err;
    }
    if (mode_has_ap(mode)) {
        return ESP_OK;
    }
    ESP_LOGW(TAG, "%s: AP interface is down, restoring APSTA", why);
    err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "restoring APSTA failed: %s", esp_err_to_name(err));
        set_error("AP restore failed");
        return err;
    }
    s_ap_down_ticks = 0;
    s_ap_restore_failures = 0;
    /* Switching mode may restart the station interface and abort an in-flight
     * connect attempt without a disconnect event: do not leave a stale
     * "attempt in flight" flag behind, it would block every retry. */
    s_sta_connecting = false;
    wifi_ap_record_t ap = {0};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
        s_sta_connected = false;
        s_sta_got_ip = false;
        clear_sta_info();
        set_state(KK_WIFI_OFFLINE);
        if (reconnect) {
            start_connect("ap-restore");
        }
    }
    return ESP_OK;
}

static void restart_wifi_interfaces(const char *why)
{
    if (!s_inited) {
        return;
    }
    ESP_LOGW(TAG, "%s: AP enabled in the mode but not running, cycling Wi-Fi", why);
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) {
        err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi cycle failed: %s", esp_err_to_name(err));
        set_error("Wi-Fi restart failed");
        schedule_ap_restore(KK_AP_RETRY_MAX_MS);
        return;
    }
    s_ap_down_ticks = 0;
    s_ap_restore_failures = 0;
    /* The cycle restarted the station interface: rebuild the link state. */
    s_sta_connecting = false;
    s_sta_connected = false;
    s_sta_got_ip = false;
    clear_sta_info();
    set_state(KK_WIFI_OFFLINE);
    if (kk_settings_wifi_configured()) {
        start_connect("wifi-cycle");
    }
}

static void ap_restore_cb(void *arg)
{
    (void)arg;
    if (!s_inited || !ap_should_be_up()) {
        return;
    }
    wifi_mode_t mode = WIFI_MODE_NULL;
    if (esp_wifi_get_mode(&mode) != ESP_OK) {
        schedule_ap_restore(KK_AP_RETRY_MAX_MS);
        return;
    }
    if (mode_has_ap(mode)) {
        s_ap_down_ticks = 0;
        s_ap_restore_failures = 0;
        return;
    }
    if (restore_apsta("recovery", true) == ESP_OK) {
        return;
    }
    if (s_ap_restore_failures < 3) {
        s_ap_restore_failures++;
    }
    uint32_t delay = KK_AP_RETRY_MIN_MS << s_ap_restore_failures;
    if (delay > KK_AP_RETRY_MAX_MS) {
        delay = KK_AP_RETRY_MAX_MS;
    }
    ESP_LOGW(TAG, "AP restore retry in %u ms", (unsigned)delay);
    schedule_ap_restore(delay);
}

/* Called with s_join_mtx held. Keep the old configuration available even
 * when the submitted Wi-Fi password or DHCP fails. */
static void fail_join(const char *error)
{
    memset(&s_join, 0, sizeof(s_join));
    s_sta_cfg_valid = false;
    s_sta_connecting = false;
    s_sta_connected = false;
    s_sta_got_ip = false;
    esp_wifi_disconnect();
    clear_sta_info();
    kk_settings_t saved;
    kk_settings_copy(&saved);
    if (saved.wifi_ssid[0] && configure_sta(saved.wifi_ssid, saved.wifi_pass) == ESP_OK) {
        s_sta_cfg_valid = true;
        set_state(KK_WIFI_OFFLINE);
        schedule_next_reconnect();
    } else {
        set_state(KK_WIFI_AP);
    }
    set_join_status(false, error);
    ensure_ap_restore_scheduled(KK_AP_RESTORE_FAST_MS);
}

static void watchdog_cb(void *arg)
{
    (void)arg;
    if (!s_inited) {
        return;
    }
    wifi_mode_t mode = WIFI_MODE_NULL;
    if (esp_wifi_get_mode(&mode) != ESP_OK) {
        return;
    }

    /* 1. The setup AP must survive every state transition. */
    if (ap_should_be_up()) {
        bool ap_mode = mode_has_ap(mode);
        bool ap_up = s_ap_running || (s_netif_ap && esp_netif_is_netif_up(s_netif_ap));
        if (!ap_mode) {
            ESP_LOGW(TAG, "AP watchdog: AP missing from the mode, restoring");
            schedule_ap_restore(KK_AP_RESTORE_FAST_MS);
            s_ap_down_ticks = 0;
        } else if (!ap_up) {
            if (++s_ap_down_ticks >= KK_AP_DOWN_TICKS_TO_RESTART) {
                restart_wifi_interfaces("watchdog");
            }
        } else {
            s_ap_down_ticks = 0;
        }
    } else {
        s_ap_down_ticks = 0;
    }

    /* 2. The station reconnect must never die silently. */
    xSemaphoreTake(s_join_mtx, portMAX_DELAY);
    bool trying_new_network = s_join.ssid[0] != '\0';
    if (trying_new_network && now_ms() - s_join.started_ms > KK_CONNECT_ATTEMPT_TIMEOUT_MS) {
        fail_join("Wi-Fi connection timed out");
    }
    xSemaphoreGive(s_join_mtx);
    if (!trying_new_network && kk_settings_wifi_configured() && !s_sta_got_ip) {
        bool retry_pending = s_reconnect_timer && esp_timer_is_active(s_reconnect_timer);
        if (s_sta_connecting) {
            uint32_t elapsed_ms = now_ms() - s_connect_started_ms;
            if (elapsed_ms > KK_CONNECT_ATTEMPT_TIMEOUT_MS) {
                ESP_LOGW(TAG, "connect attempt stuck for %u ms, resetting", (unsigned)elapsed_ms);
                s_sta_connecting = false;
                esp_wifi_disconnect();
                schedule_next_reconnect();
            }
        } else if (s_sta_connected) {
            /* The link came up but DHCP never completed: restart the station
             * instead of waiting forever. */
            uint32_t waiting_ms = now_ms() - s_connect_started_ms;
            if (waiting_ms > KK_CONNECT_ATTEMPT_TIMEOUT_MS) {
                ESP_LOGW(TAG, "link up for %u ms without an address, restarting", (unsigned)waiting_ms);
                s_sta_connected = false;
                esp_wifi_disconnect();
                schedule_next_reconnect();
            }
        } else if (!retry_pending) {
            ESP_LOGW(TAG, "STA offline without a pending retry, reconnecting");
            schedule_next_reconnect();
        }
    }

    /* 3. A stale "connected" state must not hide a dead link. */
    if (s_sta_got_ip && s_netif_sta && !esp_netif_is_netif_up(s_netif_sta)) {
        ESP_LOGW(TAG, "STA netif is down while marked connected, forcing reconnect");
        s_sta_got_ip = false;
        s_sta_connected = false;
        clear_sta_info();
        set_state(KK_WIFI_OFFLINE);
        if (kk_settings_wifi_configured()) {
            schedule_next_reconnect();
        }
        if (ap_should_be_up()) {
            schedule_ap_restore(KK_AP_RESTORE_FAST_MS);
        }
    }
}

static esp_err_t start_connect(const char *why)
{
    if (!s_inited || s_sta_got_ip || !s_sta_cfg_valid) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_sta_connecting) {
        return ESP_OK; /* an attempt is already in flight, its events drive it */
    }
    s_sta_connecting = true;
    s_connect_started_ms = now_ms();
    set_state(KK_WIFI_CONNECTING);
    esp_err_t err = esp_wifi_connect();
    if (err == ESP_OK) {
        return ESP_OK;
    }
    s_sta_connecting = false;
    if (err == ESP_ERR_WIFI_STATE) {
        /* The driver reports an attempt already in progress. If a link exists,
         * just wait for the address; the watchdog handles a stuck DHCP. */
        wifi_ap_record_t ap = {0};
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
            s_sta_connected = true;
            s_connect_started_ms = now_ms();
            set_state(KK_WIFI_CONNECTING);
            return ESP_OK;
        }
    }
    ESP_LOGW(TAG, "%s: esp_wifi_connect failed: %s", why, esp_err_to_name(err));
    set_error(esp_err_to_name(err));
    set_state(KK_WIFI_OFFLINE);
    if (err == ESP_ERR_WIFI_MODE || err == ESP_ERR_WIFI_NOT_STARTED) {
        /* The driver is not in a usable mode: restore APSTA and retry. */
        schedule_ap_restore(KK_AP_RESTORE_FAST_MS);
    }
    schedule_next_reconnect();
    return err;
}

static void reconnect_cb(void *arg)
{
    (void)arg;
    xSemaphoreTake(s_join_mtx, portMAX_DELAY);
    if (s_inited && !s_sta_got_ip && !s_join.ssid[0] &&
        !s_sta_connecting && !s_sta_connected && kk_settings_wifi_configured()) {
        ESP_LOGI(TAG, "reconnecting to the saved network");
        (void)start_connect("reconnect");
    }
    xSemaphoreGive(s_join_mtx);
}

static void ap_stop_cb(void *arg)
{
    (void)arg;
    if (!s_inited) {
        return;
    }
    if (kk_settings_ap_always() || !s_sta_got_ip) {
        return; /* configuration changed while the timer was pending */
    }
    ESP_LOGI(TAG, "AP off after a successful join");
    /* Mark the intent before switching: if the station briefly drops because
     * of the mode switch, the disconnect handler must not restore the AP at
     * once (a fast station reconnect keeps it off). */
    s_ap_suppressed = true;
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        /* Keeping the AP up is harmless; retry after the next join. */
        ESP_LOGW(TAG, "AP stop failed: %s", esp_err_to_name(err));
        s_ap_suppressed = false;
    }
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    switch (id) {
    case WIFI_EVENT_STA_START:
        /* The station interface is (re)started: if a network is saved and no
         * lease is held, begin a connection attempt. */
        if (!s_sta_got_ip) {
            (void)start_connect("sta-start");
        }
        break;
    case WIFI_EVENT_STA_STOP:
        /* A mode switch stopped the interface: no stale link/lease may survive
         * it, otherwise the retry logic believes it is still connected. */
        ESP_LOGI(TAG, "STA interface stopped");
        s_sta_connected = false;
        s_sta_connecting = false;
        s_sta_got_ip = false;
        break;
    case WIFI_EVENT_STA_CONNECTED:
        ESP_LOGI(TAG, "STA link up, waiting for an address");
        s_sta_connected = true;
        s_sta_connecting = false;
        s_connect_started_ms = now_ms();
        set_state(KK_WIFI_CONNECTING);
        break;
    case WIFI_EVENT_STA_DISCONNECTED: {
        wifi_event_sta_disconnected_t *ev = (wifi_event_sta_disconnected_t *)data;
        uint8_t reason = ev ? ev->reason : 0;
        xSemaphoreTake(s_join_mtx, portMAX_DELAY);
        if (reason == WIFI_REASON_ASSOC_LEAVE && s_ignore_disconnect_until_ms &&
            (int32_t)(now_ms() - s_ignore_disconnect_until_ms) < 0) {
            /* Transition caused by our own esp_wifi_disconnect() while the
             * user switches networks; the new attempt owns the state. */
            s_ignore_disconnect_until_ms = 0;
            ESP_LOGI(TAG, "ignoring the disconnect of the previous link");
            xSemaphoreGive(s_join_mtx);
            break;
        }
        bool was_connected = s_sta_connected;
        s_sta_connected = false;
        s_sta_connecting = false;
        s_sta_got_ip = false;
        clear_sta_info();
        if (s_ap_stop_timer) {
            esp_timer_stop(s_ap_stop_timer);
        }
        ESP_LOGW(TAG, "STA disconnected (reason %u: %s)", (unsigned)reason,
                 disconnect_reason_name(reason));
        if (s_join.ssid[0]) {
            fail_join(disconnect_reason_name(reason));
            xSemaphoreGive(s_join_mtx);
            break;
        }
        xSemaphoreGive(s_join_mtx);
        if (!kk_settings_wifi_configured()) {
            /* The user forgot the network: the setup AP is the only way back. */
            set_state(KK_WIFI_AP);
            ensure_ap_restore_scheduled(KK_AP_RESTORE_FAST_MS);
            break;
        }
        if (was_connected && !reason_ap_absent(reason)) {
            /* A healthy link just dropped (beacon loss, deauth, AP restart):
             * start the retry schedule from the fast end again. */
            reset_backoff();
        }
        set_state(KK_WIFI_OFFLINE);
        /* Never leave the clock without its setup AP again: 15 s after the
         * AP was intentionally stopped, 1.5 s otherwise, then retry. An
         * already pending restore keeps its own deadline. */
        ensure_ap_restore_scheduled(s_ap_suppressed ? KK_AP_RESTORE_SUPPRESSED_MS
                                                    : KK_AP_RESTORE_FAST_MS);
        schedule_next_reconnect();
        break;
    }
    case WIFI_EVENT_AP_START:
        s_ap_running = true;
        s_ap_down_ticks = 0;
        if (s_ap_restore_timer) {
            esp_timer_stop(s_ap_restore_timer);
        }
        if (s_mtx) {
            xSemaphoreTake(s_mtx, portMAX_DELAY);
        }
        s_status.ap_clients = 0; /* a restarted AP has no clients */
        if (s_mtx) {
            xSemaphoreGive(s_mtx);
        }
        ESP_LOGI(TAG, "AP interface up ('%s'), IP %s", s_status.ap_ssid, s_status.ap_ip);
        break;
    case WIFI_EVENT_AP_STOP:
        s_ap_running = false;
        ESP_LOGW(TAG, "AP interface down");
        if (ap_should_be_up()) {
            ensure_ap_restore_scheduled(KK_AP_RESTORE_FAST_MS);
        }
        break;
    case WIFI_EVENT_AP_STACONNECTED:
        ESP_LOGI(TAG, "client joined the AP");
        if (s_mtx) {
            xSemaphoreTake(s_mtx, portMAX_DELAY);
        }
        s_status.ap_clients++;
        if (s_mtx) {
            xSemaphoreGive(s_mtx);
        }
        break;
    case WIFI_EVENT_AP_STADISCONNECTED:
        if (s_mtx) {
            xSemaphoreTake(s_mtx, portMAX_DELAY);
        }
        if (s_status.ap_clients > 0) {
            s_status.ap_clients--;
        }
        if (s_mtx) {
            xSemaphoreGive(s_mtx);
        }
        break;
    case WIFI_EVENT_SCAN_DONE:
        break;
    default:
        break;
    }
}

static void on_ip_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    if (id != IP_EVENT_STA_GOT_IP) {
        return;
    }
    ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
    xSemaphoreTake(s_join_mtx, portMAX_DELAY);
    wifi_ap_record_t ap = {0};
    esp_err_t ap_err = esp_wifi_sta_get_ap_info(&ap);
    if (ap_err != ESP_OK || !s_sta_cfg_valid || ev->esp_netif != s_netif_sta ||
        ev->ip_info.ip.addr == 0) {
        xSemaphoreGive(s_join_mtx);
        return;
    }
    bool joining = s_join.ssid[0] != '\0';
    if (joining) {
        if (strcmp(s_join.ssid, (const char *)ap.ssid) != 0) {
            xSemaphoreGive(s_join_mtx);
            return;
        }
        esp_err_t err = kk_settings_set_wifi(s_join.ssid, s_join.password);
        if (err == ESP_OK && s_join.finish_setup) {
            err = kk_settings_set_setup_done(true);
        }
        if (err != ESP_OK) {
            fail_join(esp_err_to_name(err));
            xSemaphoreGive(s_join_mtx);
            return;
        }
        memset(&s_join, 0, sizeof(s_join));
    }

    s_sta_got_ip = true;
    s_sta_connected = true;
    s_sta_connecting = false;
    reset_backoff();
    if (s_reconnect_timer) {
        esp_timer_stop(s_reconnect_timer);
    }

    if (s_mtx) {
        xSemaphoreTake(s_mtx, portMAX_DELAY);
    }
    snprintf(s_status.ip, sizeof(s_status.ip), IPSTR, IP2STR(&ev->ip_info.ip));
    s_status.rssi = ap.rssi;
    strlcpy(s_status.ssid, (const char *)ap.ssid, sizeof(s_status.ssid));
    s_status.state = KK_WIFI_CONNECTED;
    s_status.last_error[0] = '\0';
    if (joining) {
        s_status.join_pending = false;
    }
    if (s_mtx) {
        xSemaphoreGive(s_mtx);
    }

    ESP_LOGI(TAG, "STA connected: %s ip %s rssi %d", s_status.ssid, s_status.ip, ap.rssi);
    start_mdns();
    start_sntp_once();

    if (kk_settings_ap_always()) {
        /* The AP stays available. A pending restore is left alone: its callback
         * re-checks the mode and only acts if the AP really is missing. */
        s_ap_suppressed = false;
    } else if (s_ap_stop_timer) {
        esp_timer_stop(s_ap_stop_timer);
        esp_timer_start_once(s_ap_stop_timer, KK_AP_STOP_DELAY_US);
    }
    xSemaphoreGive(s_join_mtx);
}

/* --- captive portal DNS -------------------------------------------------- */
/* Answers every A query with the AP address so the phone shows the wizard. */

static void dns_server_task(void *arg)
{
    (void)arg;
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(53),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    int sock = -1;
    for (int attempt = 0; attempt < 10; attempt++) {
        sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock >= 0 && bind(sock, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
            break;
        }
        ESP_LOGW(TAG, "captive DNS socket/bind failed (attempt %d)", attempt + 1);
        if (sock >= 0) {
            close(sock);
            sock = -1;
        }
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
    if (sock < 0) {
        ESP_LOGE(TAG, "captive DNS unavailable");
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "captive DNS on :53");

    uint8_t buf[512];
    for (;;) {
        struct sockaddr_in from;
        socklen_t fromlen = sizeof(from);
        int len = recvfrom(sock, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fromlen);
        if (len < 0) {
            /* Do not spin on a persistent socket error. */
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (len < 12) {
            continue;
        }
        /* header: id, flags, qdcount, ancount, nscount, arcount */
        uint16_t qdcount = (uint16_t)((buf[4] << 8) | buf[5]);
        if (qdcount != 1) {
            continue;
        }
        int pos = 12;
        while (pos < len && buf[pos] != 0) {
            pos += buf[pos] + 1;
        }
        if (pos + 5 > len) {
            continue;
        }
        pos++; /* zero label */
        uint16_t qtype = (uint16_t)((buf[pos] << 8) | buf[pos + 1]);
        int question_end = pos + 4;
        if (qtype != 1 && qtype != 255) { /* A or ANY */
            continue;
        }
        if (question_end + 16 > (int)sizeof(buf)) {
            continue;
        }

        uint8_t resp[512];
        memcpy(resp, buf, (size_t)question_end);
        resp[2] = 0x81; /* response, recursion available */
        resp[3] = 0x80;
        resp[6] = 0; /* ancount = 1 */
        resp[7] = 1;
        resp[8] = 0;
        resp[9] = 0;
        resp[10] = 0;
        resp[11] = 0;
        int r = question_end;
        resp[r++] = 0xC0;
        resp[r++] = 0x0C; /* pointer to question name */
        resp[r++] = 0x00;
        resp[r++] = 0x01; /* A */
        resp[r++] = 0x00;
        resp[r++] = 0x01; /* IN */
        resp[r++] = 0x00;
        resp[r++] = 0x00;
        resp[r++] = 0x00;
        resp[r++] = 0x3C; /* TTL 60 */
        resp[r++] = 0x00;
        resp[r++] = 0x04;
        resp[r++] = 192;
        resp[r++] = 168;
        resp[r++] = 4;
        resp[r++] = 1;
        sendto(sock, resp, (size_t)r, 0, (struct sockaddr *)&from, fromlen);
    }
}

esp_err_t kk_net_init(void)
{
    if (s_inited) {
        return ESP_OK;
    }
    s_mtx = xSemaphoreCreateMutex();
    s_join_mtx = xSemaphoreCreateMutex();
    if (!s_mtx || !s_join_mtx) {
        return ESP_ERR_NO_MEM;
    }
    memset(&s_status, 0, sizeof(s_status));
    s_retry_delay_ms = KK_RECONNECT_MIN_MS;

    esp_err_t first_err = ESP_OK;

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_netif_init failed: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "default event loop failed: %s", esp_err_to_name(err));
        return err;
    }
    s_netif_ap = esp_netif_create_default_wifi_ap();
    s_netif_sta = esp_netif_create_default_wifi_sta();
    if (!s_netif_ap || !s_netif_sta) {
        ESP_LOGE(TAG, "cannot create network interfaces (ap=%p sta=%p)", s_netif_ap, s_netif_sta);
        return ESP_ERR_NO_MEM;
    }

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_init failed: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "wifi storage setup failed: %s", esp_err_to_name(err));
    }
    err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cannot register Wi-Fi events: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip_event, NULL, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cannot register IP events: %s", esp_err_to_name(err));
        return err;
    }

    const esp_timer_create_args_t rargs = {.callback = reconnect_cb, .name = "kk_reconnect"};
    const esp_timer_create_args_t aargs = {.callback = ap_stop_cb, .name = "kk_ap_stop"};
    const esp_timer_create_args_t pargs = {.callback = ap_restore_cb, .name = "kk_ap_restore"};
    const esp_timer_create_args_t wargs = {.callback = watchdog_cb, .name = "kk_watchdog"};
    err = esp_timer_create(&rargs, &s_reconnect_timer);
    keep_first_error(&first_err, err);
    err = esp_timer_create(&aargs, &s_ap_stop_timer);
    keep_first_error(&first_err, err);
    err = esp_timer_create(&pargs, &s_ap_restore_timer);
    keep_first_error(&first_err, err);
    err = esp_timer_create(&wargs, &s_watchdog_timer);
    keep_first_error(&first_err, err);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cannot create network timers: %s", esp_err_to_name(err));
    }

    char suffix[5];
    kk_board_ap_suffix(suffix);
    snprintf(s_status.ap_ssid, sizeof(s_status.ap_ssid), "Kukushka-%s", suffix);
    esp_netif_ip_info_t ap_info;
    if (esp_netif_get_ip_info(s_netif_ap, &ap_info) == ESP_OK && ap_info.ip.addr != 0) {
        snprintf(s_status.ap_ip, sizeof(s_status.ap_ip), IPSTR, IP2STR(&ap_info.ip));
    } else {
        strlcpy(s_status.ap_ip, "192.168.4.1", sizeof(s_status.ap_ip));
    }
    strlcpy(s_status.last_error, "", sizeof(s_status.last_error));

    kk_settings_t cfg;
    kk_settings_copy(&cfg);

    wifi_config_t ap_cfg = {0};
    strlcpy((char *)ap_cfg.ap.ssid, s_status.ap_ssid, sizeof(ap_cfg.ap.ssid));
    ap_cfg.ap.ssid_len = strlen(s_status.ap_ssid);
    strlcpy((char *)ap_cfg.ap.password, cfg.ap_pass, sizeof(ap_cfg.ap.password));
    ap_cfg.ap.channel = 1;
    ap_cfg.ap.max_connection = 4;
    ap_cfg.ap.authmode = strlen(cfg.ap_pass) >= 8 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    ap_cfg.ap.pmf_cfg.required = false;

    err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_set_mode failed: %s", esp_err_to_name(err));
        set_error(esp_err_to_name(err));
        return err;
    }
    err = esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "AP configuration failed: %s", esp_err_to_name(err));
        set_error(esp_err_to_name(err));
        keep_first_error(&first_err, err);
    }

    /* The station is configured before start so the STA_START event can issue
     * a connect attempt right away with the saved network. */
    if (cfg.wifi_ssid[0]) {
        err = configure_sta(cfg.wifi_ssid, cfg.wifi_pass);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "saved network rejected: %s", esp_err_to_name(err));
            set_error(esp_err_to_name(err));
            keep_first_error(&first_err, err);
        } else {
            s_sta_cfg_valid = true;
            ESP_LOGI(TAG, "connecting to '%s'", cfg.wifi_ssid);
            set_state(KK_WIFI_CONNECTING);
        }
    } else {
        set_state(KK_WIFI_AP);
        ESP_LOGI(TAG, "no saved network, AP only");
    }

    /* The event handlers are live from this point on. */
    s_inited = true;
    err = esp_wifi_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_start failed: %s", esp_err_to_name(err));
        set_error(esp_err_to_name(err));
        s_inited = false;
        return err;
    }
    err = esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "cannot enable Wi-Fi power save: %s", esp_err_to_name(err));
    }

    if (s_sta_cfg_valid) {
        /* Backup for the STA_START event, which may have fired during start. */
        (void)start_connect("init");
    }

    if (s_watchdog_timer) {
        err = esp_timer_start_periodic(s_watchdog_timer, (uint64_t)KK_WATCHDOG_PERIOD_MS * 1000);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "cannot start the network watchdog: %s", esp_err_to_name(err));
            keep_first_error(&first_err, err);
        }
    }

    if (xTaskCreate(dns_server_task, "kk_dns", 4096, NULL, 3, NULL) != pdPASS) {
        ESP_LOGW(TAG, "cannot start the captive DNS task");
        keep_first_error(&first_err, ESP_ERR_NO_MEM);
    }


    ESP_LOGI(TAG, "AP '%s' up (%s), state=%s", s_status.ap_ssid,
             ap_cfg.ap.authmode == WIFI_AUTH_OPEN ? "open" : "WPA2", kk_net_state_name(s_status.state));
    return first_err;
}

void kk_net_status(kk_net_status_t *out)
{
    if (!out) {
        return;
    }
    if (s_mtx) {
        xSemaphoreTake(s_mtx, portMAX_DELAY);
    }
    *out = s_status;
    if (s_mtx) {
        xSemaphoreGive(s_mtx);
    }
}

const char *kk_net_state_name(kk_wifi_state_t state)
{
    switch (state) {
    case KK_WIFI_AP:
        return "ap";
    case KK_WIFI_CONNECTING:
        return "connecting";
    case KK_WIFI_CONNECTED:
        return "connected";
    case KK_WIFI_OFFLINE:
    default:
        return "offline";
    }
}

int kk_net_scan(kk_wifi_ap_t *out, int max, int timeout_ms)
{
    if (!out || max <= 0 || !s_inited) {
        return 0;
    }
    wifi_scan_config_t scan_cfg = {.show_hidden = false};
    esp_err_t err = esp_wifi_scan_start(&scan_cfg, true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(err));
        set_error("scan failed");
        return 0;
    }
    uint16_t count = 0;
    esp_wifi_scan_get_ap_num(&count);
    if (count > 32) {
        count = 32;
    }
    wifi_ap_record_t records[32];
    uint16_t got = count;
    if (count == 0 || esp_wifi_scan_get_ap_records(&got, records) != ESP_OK) {
        return 0;
    }

    /* strongest first, one entry per SSID */
    int n = 0;
    for (int i = 0; i < got && n < max; i++) {
        if (records[i].ssid[0] == '\0') {
            continue;
        }
        bool dup = false;
        for (int j = 0; j < n; j++) {
            if (strcmp(out[j].ssid, (const char *)records[i].ssid) == 0) {
                dup = true;
                if (records[i].rssi > out[j].rssi) {
                    out[j].rssi = records[i].rssi;
                }
                break;
            }
        }
        if (dup) {
            continue;
        }
        strlcpy(out[n].ssid, (const char *)records[i].ssid, sizeof(out[n].ssid));
        out[n].rssi = records[i].rssi;
        out[n].auth = records[i].authmode != WIFI_AUTH_OPEN;
        out[n].channel = records[i].primary;
        n++;
    }
    /* insertion sort by rssi desc */
    for (int i = 1; i < n; i++) {
        kk_wifi_ap_t key = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].rssi < key.rssi) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = key;
    }
    (void)timeout_ms;
    return n;
}

esp_err_t kk_net_connect(const char *ssid, const char *password, bool finish_setup)
{
    if (!ssid || !ssid[0] || strlen(ssid) > KK_SSID_MAX ||
        (password && strlen(password) > KK_PASS_MAX)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_inited) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_join_mtx, portMAX_DELAY);
    if (s_join.ssid[0]) {
        xSemaphoreGive(s_join_mtx);
        return ESP_ERR_INVALID_STATE;
    }

    if (s_ap_stop_timer) {
        esp_timer_stop(s_ap_stop_timer);
    }
    if (s_reconnect_timer) {
        esp_timer_stop(s_reconnect_timer);
    }
    reset_backoff();
    s_ap_suppressed = false;
    bool had_link = s_sta_connected || s_sta_connecting || s_sta_got_ip;
    s_sta_cfg_valid = false;
    s_sta_connected = false;
    s_sta_got_ip = false;
    s_sta_connecting = false;
    s_ignore_disconnect_until_ms = had_link ? now_ms() + KK_IGNORE_DISCONNECT_MS : 0;
    esp_wifi_disconnect();
    clear_sta_info();

    esp_err_t err = restore_apsta("connect", false);
    if (err == ESP_OK) {
        err = configure_sta(ssid, password ? password : "");
    }
    if (err == ESP_OK) {
        strlcpy(s_join.ssid, ssid, sizeof(s_join.ssid));
        strlcpy(s_join.password, password ? password : "", sizeof(s_join.password));
        s_join.finish_setup = finish_setup;
        s_join.started_ms = now_ms();
        set_join_status(true, "");
        s_sta_cfg_valid = true;
        err = start_connect("connect");
    }
    if (err != ESP_OK) {
        fail_join(esp_err_to_name(err));
    }
    xSemaphoreGive(s_join_mtx);
    return err;
}

esp_err_t kk_net_disconnect(void)
{
    if (!s_inited) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_join_mtx, portMAX_DELAY);
    esp_err_t err = kk_settings_clear_wifi();
    if (err != ESP_OK) {
        xSemaphoreGive(s_join_mtx);
        return err;
    }
    memset(&s_join, 0, sizeof(s_join));
    set_join_status(false, "");
    if (s_reconnect_timer) {
        esp_timer_stop(s_reconnect_timer);
    }
    if (s_ap_stop_timer) {
        esp_timer_stop(s_ap_stop_timer);
    }
    s_sta_got_ip = false;
    s_sta_connected = false;
    s_sta_connecting = false;
    s_sta_cfg_valid = false;
    s_ap_suppressed = false;
    reset_backoff();
    err = restore_apsta("disconnect", false);
    esp_wifi_disconnect();
    clear_sta_info();
    set_state(KK_WIFI_AP);
    set_error("");
    xSemaphoreGive(s_join_mtx);
    return err;
}

bool kk_net_wait(kk_wifi_state_t state, int timeout_ms)
{
    int waited = 0;
    while (waited < timeout_ms) {
        kk_net_status_t st;
        kk_net_status(&st);
        if (st.state == state) {
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
        waited += 100;
    }
    return false;
}

const char *kk_net_ap_ssid(void)
{
    return s_status.ap_ssid;
}

const char *kk_net_ap_ip(void)
{
    return s_status.ap_ip;
}
