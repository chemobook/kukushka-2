/* Kukushka 2.0 - Telegram bot link
 *
 * The clock is the bot client: it long-polls getUpdates over HTTPS and shows
 * incoming text messages full screen. No webhook, no public IP, no server.
 * The token lives in NVS and is never logged.
 *
 * Latency: a settings save cannot abort an HTTPS transfer that is already in
 * flight, so the getUpdates long-poll window is kept short (2 s). Telegram
 * answers immediately when a message arrives, so the window only bounds how
 * long a changed setting can wait for the current transfer to end. A save
 * notifies the task (sticky task notification); the notification is consumed
 * between polls and forces one cheap getMe on the kept-alive session, so the
 * web page sees the fresh link state too.
 *
 * One esp_http_client handle is reused for every request to the same bot, so
 * the TLS session survives between polls. The handle is dropped on token
 * change, Wi-Fi loss and any transport error, and the next request opens a
 * fresh session. */
#include "kk_telegram.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"

#include "kk_audio.h"
#include "kk_clock.h"
#include "kk_net.h"
#include "kk_settings.h"
#include "kk_ui.h"

static const char *TAG = "kk_telegram";

#define TG_API "https://api.telegram.org"
/* getUpdates long-poll window in seconds. Telegram returns early as soon as a
 * message arrives, so this does not slow message delivery down; it bounds the
 * worst case for a settings change, which has to wait for the current
 * transfer to return. */
#define TG_POLL_SECONDS 20
/* Transport connect/read timeout for the poll. It must be larger than the
 * long-poll window or every poll would look like a timeout, but it also caps
 * how long a stalled transfer can delay a settings change. */
#define TG_POLL_TIMEOUT_MS 28000
#define TG_ME_TIMEOUT_MS 4000
/* Interruptible pauses: kk_telegram_config_changed() wakes the task at once,
 * these values only pace status re-checks and error retries. */
#define TG_IDLE_RETRY_MS 2000
#define TG_ERROR_RETRY_MS 15000
/* Minimum spacing between getUpdates starts. An idle poll already lasts
 * TG_POLL_SECONDS; this only applies when polls return early because messages
 * keep arriving, so a message flood cannot turn into a request storm. */
#define TG_MIN_POLL_GAP_MS 1000
/* TCP keep-alive notices a silently dead peer. The TLS session itself is kept
 * by repeating esp_http_client_perform() on one handle (HTTP/1.1 keep-alive). */
#define TG_KEEPALIVE_IDLE_S 30
#define TG_KEEPALIVE_INTERVAL_S 10
#define TG_KEEPALIVE_COUNT 3
#define TG_BUF_BYTES (64 * 1024)
#define TG_TEXT_MAX 256

_Static_assert(TG_POLL_TIMEOUT_MS > TG_POLL_SECONDS * 1000,
               "poll timeout must exceed the long-poll window");

typedef struct {
    size_t len;
    size_t cap;
    bool overflow;
    char *buf;
} http_ctx_t;

static char *s_buf;             /* shared PSRAM buffer for polls */
static SemaphoreHandle_t s_mtx;
static TaskHandle_t s_task;

/* The single HTTP handle of the bot link. Every getMe/getUpdates call for the
 * same token goes through it, so the TLS session is reused between polls.
 * Only telegram_task creates, performs and drops it. */
static esp_http_client_handle_t s_client;
static char s_client_token[KK_TG_TOKEN_MAX + 1];

static kk_telegram_status_t s_status;
static long long s_offset;                  /* next update_id to confirm */
static bool s_got_me;

static esp_err_t http_event(esp_http_client_event_t *evt)
{
    if (evt->event_id != HTTP_EVENT_ON_DATA || !evt->data || evt->data_len <= 0) {
        return ESP_OK;
    }
    http_ctx_t *ctx = (http_ctx_t *)evt->user_data;
    if (!ctx || !ctx->buf) {
        return ESP_OK;
    }
    size_t need = ctx->len + (size_t)evt->data_len;
    if (need + 1 > ctx->cap) {
        ctx->overflow = true;
        return ESP_OK;
    }
    memcpy(ctx->buf + ctx->len, evt->data, (size_t)evt->data_len);
    ctx->len = need;
    ctx->buf[ctx->len] = '\0';
    return ESP_OK;
}

/* Drops the keep-alive handle, closing its TLS session. The next request opens
 * a fresh connection. Called on token change, Wi-Fi loss and transport errors;
 * never called while a request is in flight. */
static void client_drop(void)
{
    if (s_client) {
        esp_http_client_cleanup(s_client);
        s_client = NULL;
    }
    s_client_token[0] = '\0';
}

/* Returns the keep-alive handle for `token`, creating it on first use and
 * after a token change (the token is part of the URL, so it cannot be reused
 * across bots). esp_http_client keeps the connection open between perform()
 * calls as long as the server allows it, which is what avoids a TLS handshake
 * on every poll. */
static esp_http_client_handle_t client_for(const char *token)
{
    if (s_client && strcmp(s_client_token, token) == 0) {
        return s_client;
    }
    client_drop();

    char url[512];
    snprintf(url, sizeof(url), TG_API "/bot%s/getMe", token);
    const esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = TG_ME_TIMEOUT_MS,
        .buffer_size = 4096,
        .buffer_size_tx = 1024,
        .user_agent = "Kukushka/2.0",
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = http_event,
        .keep_alive_enable = true,
        .keep_alive_idle = TG_KEEPALIVE_IDLE_S,
        .keep_alive_interval = TG_KEEPALIVE_INTERVAL_S,
        .keep_alive_count = TG_KEEPALIVE_COUNT,
    };
    s_client = esp_http_client_init(&cfg);
    if (!s_client) {
        return NULL;
    }
    strlcpy(s_client_token, token, sizeof(s_client_token));
    /* Logged on boot, token change and after a link failure only: with the
     * keep-alive handle this is not a per-poll event. */
    ESP_LOGI(TAG, "opened HTTPS session");
    return s_client;
}

/* One HTTPS GET against the Bot API. `suffix` is e.g. "getMe" or
 * "getUpdates?timeout=2". Returns the HTTP status or a negative value.
 * A transport failure drops the keep-alive handle: a socket that died
 * mid-transfer (or a wedged parser) must not be reused. */
static int tg_get(const char *token, const char *suffix, char *buf, size_t cap, int timeout_ms)
{
    char url[512];
    snprintf(url, sizeof(url), TG_API "/bot%s/%s", token, suffix);
    buf[0] = '\0';
    http_ctx_t ctx = {.len = 0, .cap = cap, .overflow = false, .buf = buf};

    esp_http_client_handle_t client = client_for(token);
    if (!client) {
        return -1;
    }
    if (esp_http_client_set_url(client, url) != ESP_OK) {
        client_drop();
        return -1;
    }
    esp_http_client_set_user_data(client, &ctx);
    esp_http_client_set_timeout_ms(client, timeout_ms);

    esp_err_t err = esp_http_client_perform(client);
    /* `ctx` lives on this stack frame; the handle outlives the call. */
    esp_http_client_set_user_data(client, NULL);
    if (err != ESP_OK) {
        client_drop();
        ESP_LOGW(TAG, "%s: transport %s", suffix, esp_err_to_name(err));
        return -2;
    }
    if (ctx.overflow) {
        ESP_LOGW(TAG, "%s: response over %u bytes", suffix, (unsigned)cap);
        return -3;
    }
    return esp_http_client_get_status_code(client);
}

static void status_lock(void)
{
    xSemaphoreTake(s_mtx, portMAX_DELAY);
}

static void status_unlock(void)
{
    xSemaphoreGive(s_mtx);
}

static void publish_connected(bool on);

static void set_error(const char *text)
{
    status_lock();
    strlcpy(s_status.last_error, text ? text : "", sizeof(s_status.last_error));
    status_unlock();
    if (text && text[0]) {
        publish_connected(false);
    }
}

/* Mirrors the link state into the clock's status bar. Called without the
 * status mutex held: the UI takes the display lock inside. */
static bool s_ui_connected;

static void publish_connected(bool on)
{
    status_lock();
    s_status.connected = on;
    status_unlock();
    if (s_ui_connected != on) {
        s_ui_connected = on;
        kk_ui_telegram_state(on);
    }
}

static void copy_bot_username(const char *name)
{
    status_lock();
    strlcpy(s_status.bot_username, name ? name : "", sizeof(s_status.bot_username));
    status_unlock();
}

static bool parse_ok(cJSON *root, char *err, size_t errlen)
{
    cJSON *ok = cJSON_GetObjectItem(root, "ok");
    if (cJSON_IsTrue(ok)) {
        return true;
    }
    cJSON *desc = cJSON_GetObjectItem(root, "description");
    if (desc && cJSON_IsString(desc)) {
        strlcpy(err, desc->valuestring, errlen);
    } else {
        strlcpy(err, "bot API error", errlen);
    }
    return false;
}

/* Resolves @bot_username so the web page can show which bot is connected. */
static bool tg_get_me(const char *token)
{
    char small[1024];
    int status = tg_get(token, "getMe", small, sizeof(small), TG_ME_TIMEOUT_MS);
    if (status < 0) {
        set_error("network unavailable");
        return false;
    }
    cJSON *root = cJSON_Parse(small);
    if (!root) {
        set_error("bad response");
        return false;
    }
    char err[64] = "getMe failed";
    bool ok = parse_ok(root, err, sizeof(err));
    if (ok) {
        cJSON *result = cJSON_GetObjectItem(root, "result");
        cJSON *name = result ? cJSON_GetObjectItem(result, "username") : NULL;
        if (name && cJSON_IsString(name)) {
            copy_bot_username(name->valuestring);
        }
        status_lock();
        strlcpy(s_status.last_error, "", sizeof(s_status.last_error));
        status_unlock();
        publish_connected(true);
    } else {
        set_error(err);
    }
    cJSON_Delete(root);
    return ok;
}

/* Matches a comma/semicolon/space separated allowlist of @usernames and chat
 * ids against one incoming message. An empty list matches nothing. */
static bool allow_match(const char *allow, long long chat_id, const char *username)
{
    if (!allow || allow[0] == '\0') {
        return false;
    }
    char idbuf[24];
    snprintf(idbuf, sizeof(idbuf), "%lld", chat_id);
    const char *p = allow;
    while (*p) {
        while (*p == ',' || *p == ';' || *p == ' ' || *p == '\t') {
            p++;
        }
        const char *start = p;
        while (*p && *p != ',' && *p != ';' && *p != ' ' && *p != '\t') {
            p++;
        }
        size_t len = (size_t)(p - start);
        if (len == 0) {
            continue;
        }
        char item[64];
        if (len >= sizeof(item)) {
            len = sizeof(item) - 1;
        }
        memcpy(item, start, len);
        item[len] = '\0';
        const char *name = item[0] == '@' ? item + 1 : item;
        if (strcmp(name, idbuf) == 0) {
            return true;
        }
        if (username && username[0] && strcasecmp(name, username) == 0) {
            return true;
        }
    }
    return false;
}

/* Keeps the preview text printable and inside the display buffer. Copies whole
 * UTF-8 characters only, so an ellipsis can never follow a split character. */
static void copy_text(char *dst, size_t dst_len, const char *src)
{
    size_t o = 0;
    size_t limit = dst_len - 4; /* room for the ellipsis and NUL */
    const char *p = src;
    while (*p) {
        unsigned char c = (unsigned char)*p;
        size_t clen = 1;
        if ((c & 0xE0) == 0xC0) {
            clen = 2;
        } else if ((c & 0xF0) == 0xE0) {
            clen = 3;
        } else if ((c & 0xF8) == 0xF0) {
            clen = 4;
        }
        if (o + clen > limit) {
            break;
        }
        if (clen == 1) {
            if (c == '\r') {
                p++;
                continue;
            }
            if (c < 0x20 && c != '\n' && c != '\t') {
                p++;
                continue;
            }
            if (c == '\t') {
                dst[o++] = ' ';
                p++;
                continue;
            }
        }
        memcpy(dst + o, p, clen);
        o += clen;
        p += clen;
    }
    if (*p) {
        dst[o++] = 0xE2; /* … */
        dst[o++] = 0x80;
        dst[o++] = 0xA6;
    }
    dst[o] = '\0';
}

static void recorded_ignored(const char *sender, long long chat)
{
    status_lock();
    copy_text(s_status.ignored_sender, sizeof(s_status.ignored_sender), sender ? sender : "");
    s_status.ignored_chat = chat;
    status_unlock();
}

/* True inside the configured quiet window (equal hours disable it). */
static bool quiet_now(const kk_settings_t *cfg)
{
    if (cfg->tg_quiet_start == cfg->tg_quiet_end) {
        return false;
    }
    struct tm now;
    kk_clock_now_tm(&now);
    int hour = now.tm_hour;
    int start = cfg->tg_quiet_start;
    int end = cfg->tg_quiet_end;
    return start < end ? (hour >= start && hour < end) : (hour >= start || hour < end);
}

/* Melody 0: rising two-tone. 1: soft pair. 2: single ping. The whole sequence
 * goes to the audio task so the I2S stream stays continuous. */
static void play_beeps(uint8_t melody, uint8_t volume)
{
    static const kk_beep_step_t telegram[] = {{880, 140, 90}, {1175, 220, 0}};
    static const kk_beep_step_t gentle[] = {{660, 160, 90}, {880, 240, 0}};
    static const kk_beep_step_t ping[] = {{1320, 180, 0}};
    switch (melody) {
    case 1:
        kk_audio_beep_seq(gentle, 2, volume);
        break;
    case 2:
        kk_audio_beep_seq(ping, 1, volume);
        break;
    default:
        kk_audio_beep_seq(telegram, 2, volume);
        break;
    }
}

static bool deliver(const char *sender, const char *text, long long chat, int64_t epoch)
{
    char clean[TG_TEXT_MAX];
    copy_text(clean, sizeof(clean), text);
    if (clean[0] == '\0') {
        return true;
    }

    if (!kk_ui_telegram_message(sender, clean, epoch)) {
        return false;
    }

    status_lock();
    copy_text(s_status.last_sender, sizeof(s_status.last_sender), sender);
    copy_text(s_status.last_text, sizeof(s_status.last_text), clean);
    s_status.last_message_epoch = epoch;
    s_status.last_chat = chat;
    strlcpy(s_status.ignored_sender, "", sizeof(s_status.ignored_sender));
    s_status.ignored_chat = 0;
    status_unlock();

    ESP_LOGI(TAG, "message from chat %lld (%d bytes)", chat, (int)strlen(clean));

    /* Plain buzzer tones: short fixed-frequency beeps, no chime scheduling. */
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    if (cfg.tg_sound && cfg.tg_volume > 0 && !quiet_now(&cfg)) {
        play_beeps(cfg.tg_melody, cfg.tg_volume);
    }
    return true;
}

static bool handle_update(cJSON *update, const char *allow)
{
    cJSON *msg = cJSON_GetObjectItem(update, "message");
    if (!msg) {
        return true;
    }
    cJSON *from = cJSON_GetObjectItem(msg, "from");
    cJSON *chat = cJSON_GetObjectItem(msg, "chat");
    cJSON *text = cJSON_GetObjectItem(msg, "text");
    if (!cJSON_IsString(text)) {
        text = cJSON_GetObjectItem(msg, "caption");
    }
    long long chat_id = 0;
    if (cJSON_IsObject(chat)) {
        cJSON *cid = cJSON_GetObjectItem(chat, "id");
        if (cJSON_IsNumber(cid)) {
            chat_id = (long long)cid->valuedouble;
        }
    }
    const char *username = "";
    char sender[KK_TG_SENDER_MAX] = "Telegram";
    if (cJSON_IsObject(from)) {
        cJSON *un = cJSON_GetObjectItem(from, "username");
        if (cJSON_IsString(un)) {
            username = un->valuestring;
        }
        cJSON *fn = cJSON_GetObjectItem(from, "first_name");
        if (cJSON_IsString(fn) && fn->valuestring[0]) {
            strlcpy(sender, fn->valuestring, sizeof(sender));
        } else if (username[0]) {
            strlcpy(sender, username, sizeof(sender));
        }
    }
    if (!cJSON_IsString(text) || !text->valuestring[0]) {
        return true; /* Skip updates without displayable text. */
    }
    if (!allow_match(allow, chat_id, username)) {
        recorded_ignored(sender, chat_id);
        ESP_LOGI(TAG, "ignored chat %lld (allowlist)", chat_id);
        return true;
    }
    cJSON *date = cJSON_GetObjectItem(msg, "date");
    int64_t epoch = cJSON_IsNumber(date) ? (int64_t)date->valuedouble : (int64_t)time(NULL);
    return deliver(sender, text->valuestring, chat_id, epoch);
}

static void handle_updates(cJSON *result, const char *allow)
{
    cJSON *update;
    cJSON_ArrayForEach(update, result) {
        cJSON *uid = cJSON_GetObjectItem(update, "update_id");
        if (!cJSON_IsNumber(uid) || (long long)uid->valuedouble < s_offset) {
            continue;
        }
        if (!handle_update(update, allow)) {
            break; /* Retry this update and the rest of the batch on the next poll. */
        }
        s_offset = (long long)uid->valuedouble + 1;
    }
}

/* Result of one getUpdates attempt. */
typedef enum {
    TG_POLL_OK = 0,       /* parsed, updates (if any) handled */
    TG_POLL_TRANSPORT,    /* connect/TLS/HTTP failure: retry later */
    TG_POLL_TOO_BIG,      /* response did not fit the shared buffer */
    TG_POLL_BOT_ERROR,    /* ok:false from the Bot API */
} tg_poll_result_t;

/* One getUpdates call. The Bot API holds the request open for up to
 * TG_POLL_SECONDS while there is no message and returns early as soon as one
 * arrives, so this is both the message latency and the settings-apply bound.
 * `limit` is 3 for the normal path and 1 for the overflow recovery path. */
static tg_poll_result_t tg_poll(const char *token, int limit)
{
    char suffix[160];
    if (s_offset > 0) {
        snprintf(suffix, sizeof(suffix),
                 "getUpdates?timeout=%d&limit=%d&allowed_updates=%%5B%%22message%%22%%5D&offset=%lld",
                 TG_POLL_SECONDS, limit, s_offset);
    } else {
        snprintf(suffix, sizeof(suffix),
                 "getUpdates?timeout=%d&limit=%d&allowed_updates=%%5B%%22message%%22%%5D", TG_POLL_SECONDS,
                 limit);
    }
    int status = tg_get(token, suffix, s_buf, TG_BUF_BYTES, TG_POLL_TIMEOUT_MS);
    if (status == -3) {
        set_error("response too large");
        ESP_LOGW(TAG, "poll: response exceeds buffer (limit=%d)", limit);
        return TG_POLL_TOO_BIG;
    }
    if (status < 0) {
        set_error("network unavailable");
        return TG_POLL_TRANSPORT;
    }
    kk_settings_t current;
    kk_settings_copy(&current);
    if (!current.tg_enabled || strcmp(current.tg_token, token) != 0) {
        return TG_POLL_OK;
    }
    cJSON *root = cJSON_Parse(s_buf);
    if (!root) {
        set_error("bad response");
        return TG_POLL_BOT_ERROR;
    }
    char err[64] = "getUpdates failed";
    bool ok = parse_ok(root, err, sizeof(err));
    if (!ok) {
        set_error(err);
        ESP_LOGW(TAG, "poll: %s (http %d)", err, status);
    } else {
        status_lock();
        strlcpy(s_status.last_error, "", sizeof(s_status.last_error));
        status_unlock();
        publish_connected(true);
        cJSON *result = cJSON_GetObjectItem(root, "result");
        if (cJSON_IsArray(result)) {
            handle_updates(result, current.tg_allow);
        }
    }
    cJSON_Delete(root);
    return ok ? TG_POLL_OK : TG_POLL_BOT_ERROR;
}

static void telegram_task(void *arg)
{
    (void)arg;
    bool need_me = true;
    char token[KK_TG_TOKEN_MAX + 1] = "";

    for (;;) {
        kk_settings_t cfg;
        kk_settings_copy(&cfg);

        if (!cfg.tg_enabled || cfg.tg_token[0] == '\0') {
            /* No polling while the bot is off; release the TLS session too.
             * The token is kept, so re-enabling the same bot does not replay
             * updates that were already behind s_offset. */
            client_drop();
            s_got_me = false;
            need_me = true;

            status_lock();
            s_status.enabled = false;
            s_status.token_set = cfg.tg_token[0] != '\0';
            if (!cfg.tg_token[0]) {
                strlcpy(s_status.last_error, "no token", sizeof(s_status.last_error));
            } else {
                strlcpy(s_status.last_error, "bot disabled", sizeof(s_status.last_error));
            }
            status_unlock();
            publish_connected(false);
            /* A settings save notifies us, so enabling the bot or entering a
             * token takes effect immediately instead of after this bound. */
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(TG_IDLE_RETRY_MS));
            continue;
        }

        status_lock();
        s_status.enabled = true;
        s_status.token_set = true;
        status_unlock();

        if (strcmp(token, cfg.tg_token) != 0) {
            strlcpy(token, cfg.tg_token, sizeof(token));
            client_drop();     /* the token is part of the URL: new session */
            s_offset = 0;      /* update ids belong to one bot */
            s_got_me = false;
            need_me = true;
        }

        /* A save (or the web "Test connection" button) notifies the task.
         * Notifications are sticky, so one that arrived during the previous
         * transfer is consumed here, between polls. It forces a getMe round
         * trip: cheap on the kept-alive session, and it refreshes the link
         * state the web page shows. */
        if (ulTaskNotifyTake(pdTRUE, 0) > 0) {
            need_me = true;
        }

        kk_net_status_t net;
        kk_net_status(&net);
        if (net.state != KK_WIFI_CONNECTED) {
            /* The socket died with the old link; also a new DHCP address may
             * have been handed out. */
            client_drop();
            s_got_me = false;
            need_me = true;
            set_error("waiting for Wi-Fi");
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(TG_IDLE_RETRY_MS));
            continue;
        }

        if (need_me || !s_got_me) {
            if (!tg_get_me(token)) {
                need_me = true;
                /* A bad token or a dead link would hammer the API at the poll
                 * rate, so pace the retries; a settings save cuts this wait. */
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(TG_ERROR_RETRY_MS));
                continue;
            }
            s_got_me = true;
            need_me = false;
        }

        TickType_t poll_start = xTaskGetTickCount();
        tg_poll_result_t poll_result = tg_poll(token, 3);
        if (poll_result == TG_POLL_TOO_BIG) {
            /* Keep the link alive: fetch one update at a time until the backlog
             * is drained, then go back to the normal limit. */
            poll_result = tg_poll(token, 1);
        }
        uint32_t poll_ms = (uint32_t)(xTaskGetTickCount() - poll_start) * portTICK_PERIOD_MS;
        if (poll_result != TG_POLL_OK) {
            if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(TG_ERROR_RETRY_MS)) > 0) {
                need_me = true;
            }
        } else if (poll_ms < TG_MIN_POLL_GAP_MS) {
            /* Messages were already waiting, so the next poll would start at
             * once: keep at least a second between getUpdates calls. A save
             * cuts this wait and forces the getMe below. */
            if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(TG_MIN_POLL_GAP_MS - poll_ms)) > 0) {
                need_me = true;
            }
        }
    }
}

esp_err_t kk_telegram_init(void)
{
    if (s_task) {
        return ESP_OK;
    }
    s_mtx = xSemaphoreCreateMutex();
    if (!s_mtx) {
        ESP_LOGE(TAG, "no mutex");
        return ESP_ERR_NO_MEM;
    }
    s_buf = heap_caps_malloc(TG_BUF_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_buf) {
        s_buf = heap_caps_malloc(TG_BUF_BYTES, MALLOC_CAP_8BIT);
    }
    if (!s_buf) {
        ESP_LOGE(TAG, "no buffer (internal %u)", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        return ESP_ERR_NO_MEM;
    }
    s_status.token_set = false;

    /* Internal RAM again: a task stack in PSRAM can fault while the flash
     * cache is disabled during NVS writes. */
    BaseType_t created = xTaskCreate(telegram_task, "kk_telegram", 12288, NULL, 4, &s_task);
    if (created != pdPASS) {
        ESP_LOGE(TAG, "no task (psram %u)",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "task started");
    return ESP_OK;
}

void kk_telegram_config_changed(void)
{
    /* Only gives the notification, no lock and no network call: the HTTP
     * handler that saved the settings must return at once. The polling task
     * picks the notification up between transfers (messages are sticky), so
     * the worst case is the rest of the current long poll. */
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

void kk_telegram_status(kk_telegram_status_t *out)
{
    if (!out || !s_mtx) {
        return;
    }
    status_lock();
    *out = s_status;
    status_unlock();
}

void kk_telegram_sound_test(void)
{
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    if (cfg.tg_volume == 0) {
        return;
    }
    play_beeps(cfg.tg_melody, cfg.tg_volume);
}

void kk_telegram_test_message(void)
{
    kk_ui_telegram_test("Telegram", "This is a test message. Incoming bot messages look like this on the clock screen.");
}
