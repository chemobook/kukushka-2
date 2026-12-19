#include "kk_web.h"

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/base64.h"

#include "kk_alarm.h"
#include "kk_alarm_logic.h"
#include "kk_audio.h"
#include "kk_board.h"
#include "kk_chime.h"
#include "kk_clock.h"
#include "kk_content.h"
#include "kk_display.h"
#include "kk_i18n.h"
#include "kk_net.h"
#include "kk_settings.h"
#include "kk_telegram.h"
#include "kk_ui.h"
#include "kk_version.h"

static const char *TAG = "kk_web";
static httpd_handle_t s_server;

/* Embedded gzip assets. The component CMakeLists.txt gzips every file in
 * firmware/web into the build directory and embeds them with
 * target_add_binary_data(). ESP-IDF derives symbol names from the embedded file
 * name, so app.js.gz becomes _binary_app_js_gz_start/_binary_app_js_gz_end (and
 * index.html.gz -> _binary_index_html_gz_start, and so on). Only the compressed
 * form is embedded: every browser this UI targets accepts Content-Encoding:
 * gzip. */
extern const unsigned char _binary_index_html_gz_start[] asm("_binary_index_html_gz_start");
extern const unsigned char _binary_index_html_gz_end[] asm("_binary_index_html_gz_end");
extern const unsigned char _binary_app_js_gz_start[] asm("_binary_app_js_gz_start");
extern const unsigned char _binary_app_js_gz_end[] asm("_binary_app_js_gz_end");
extern const unsigned char _binary_locale_js_gz_start[] asm("_binary_locale_js_gz_start");
extern const unsigned char _binary_locale_js_gz_end[] asm("_binary_locale_js_gz_end");
extern const unsigned char _binary_style_css_gz_start[] asm("_binary_style_css_gz_start");
extern const unsigned char _binary_style_css_gz_end[] asm("_binary_style_css_gz_end");
extern const unsigned char _binary_clock_fonts_css_gz_start[] asm("_binary_clock_fonts_css_gz_start");
extern const unsigned char _binary_clock_fonts_css_gz_end[] asm("_binary_clock_fonts_css_gz_end");
extern const unsigned char _binary_display_html_gz_start[] asm("_binary_display_html_gz_start");
extern const unsigned char _binary_display_html_gz_end[] asm("_binary_display_html_gz_end");

typedef struct {
    const unsigned char *start;
    const unsigned char *end;
    const char *type;
} kk_asset_t;

#define KK_ASSET_HTML(name)                                                                        \
    {                                                                                              \
        _binary_##name##_gz_start, _binary_##name##_gz_end, "text/html; charset=utf-8"             \
    }

#define KK_ASSET_JS(name)                                                                          \
    {                                                                                              \
        _binary_##name##_gz_start, _binary_##name##_gz_end,                                        \
            "application/javascript; charset=utf-8"                                                 \
    }

#define KK_ASSET_CSS(name)                                                                         \
    {                                                                                              \
        _binary_##name##_gz_start, _binary_##name##_gz_end, "text/css; charset=utf-8"              \
    }

static const kk_asset_t ASSET_INDEX = KK_ASSET_HTML(index_html);
static const kk_asset_t ASSET_APP_JS = KK_ASSET_JS(app_js);
static const kk_asset_t ASSET_LOCALE_JS = KK_ASSET_JS(locale_js);
static const kk_asset_t ASSET_STYLE_CSS = KK_ASSET_CSS(style_css);
static const kk_asset_t ASSET_CLOCK_FONTS_CSS = KK_ASSET_CSS(clock_fonts_css);
static const kk_asset_t ASSET_DISPLAY_HTML = KK_ASSET_HTML(display_html);

static uint16_t *s_screen_buf;

/* --- helpers ------------------------------------------------------------- */

static void send_json(httpd_req_t *req, cJSON *root, const char *status)
{
    char *out = cJSON_PrintUnformatted(root);
    if (!out) {
        httpd_resp_send_500(req);
        return;
    }
    httpd_resp_set_type(req, "application/json");
    if (status) {
        httpd_resp_set_status(req, status);
    }
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr(req, out);
    cJSON_free(out);
    cJSON_Delete(root);
}

static void send_error(httpd_req_t *req, const char *status, const char *code, const char *message)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "error", code);
    cJSON_AddStringToObject(root, "message", message ? message : code);
    send_json(req, root, status);
}

static cJSON *read_json(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len > 4096) {
        return NULL;
    }
    char *buf = malloc((size_t)req->content_len + 1);
    if (!buf) {
        return NULL;
    }
    int received = 0;
    while (received < req->content_len) {
        int r = httpd_req_recv(req, buf + received, (size_t)(req->content_len - received));
        if (r <= 0) {
            free(buf);
            return NULL;
        }
        received += r;
    }
    buf[received] = '\0';
    cJSON *root = cJSON_Parse(buf);
    free(buf);
    return root;
}

static bool require_json_content(httpd_req_t *req)
{
    char type[64] = {0};
    size_t len = httpd_req_get_hdr_value_len(req, "Content-Type");
    if (len == 0 || len >= sizeof(type)) {
        return false;
    }
    if (httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK) {
        return false;
    }
    return strstr(type, "application/json") != NULL;
}

/* --- authentication ------------------------------------------------------
 *
 * Deny by default: every /api/v1 route needs HTTP Basic auth against the
 * persisted admin password. The only exception is a narrow first-run window
 * (device not provisioned yet and still in AP/offline mode) that exposes the
 * wizard calls needed to join a home network. AP mode is NOT trusted: the AP
 * WPA2 key is shared with everyone at the table, so it must not grant API
 * access. A missing admin password also denies access instead of opening it.
 */

/* Best-effort timing-independent compare so a wrong password does not leak its
 * matching prefix length through response timing. */
static bool secret_equal(const char *a, const char *b)
{
    size_t la = strlen(a);
    size_t lb = strlen(b);
    size_t n = la > lb ? la : lb;
    size_t diff = la ^ lb;
    for (size_t i = 0; i < n; i++) {
        char ca = i < la ? a[i] : '\0';
        char cb = i < lb ? b[i] : '\0';
        diff |= (size_t)(unsigned char)(ca ^ cb);
    }
    return diff == 0;
}

/* Extracts the password from an "Authorization: Basic base64(user:pass)" header.
 * The user part is ignored so any username (or none) works with the password. */
static bool parse_basic_auth(httpd_req_t *req, char *pass, size_t pass_size)
{
    size_t len = httpd_req_get_hdr_value_len(req, "Authorization");
    if (len == 0 || len > 200) {
        return false;
    }
    char hdr[201];
    if (httpd_req_get_hdr_value_str(req, "Authorization", hdr, sizeof(hdr)) != ESP_OK) {
        return false;
    }
    if (strncasecmp(hdr, "Basic ", 6) != 0) {
        return false;
    }
    unsigned char decoded[160];
    size_t out_len = 0;
    if (mbedtls_base64_decode(decoded, sizeof(decoded) - 1, &out_len,
                              (const unsigned char *)hdr + 6, strlen(hdr + 6)) != 0) {
        return false;
    }
    decoded[out_len] = '\0';
    const char *colon = strchr((const char *)decoded, ':');
    const char *value = colon ? colon + 1 : (const char *)decoded;
    if (strlen(value) >= pass_size) {
        return false;
    }
    strlcpy(pass, value, pass_size);
    return true;
}

/* True for a password made by make_ap_password(): exactly 8 characters from
 * an upper-case alphabet without 0, 1, I and O. */
static bool generated_password(const char *s)
{
    static const char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    if (strlen(s) != 8) {
        return false;
    }
    for (const char *p = s; *p; p++) {
        if (!strchr(alphabet, *p)) {
            return false;
        }
    }
    return true;
}

/* Never writes a response; used where an anonymous bootstrap reply is allowed. */
static bool credentials_match(httpd_req_t *req)
{
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    if (cfg.admin_pass[0] == '\0') {
        return false; /* deny by default until an admin password exists */
    }
    char pass[KK_ADMIN_PASS_MAX + 1];
    if (!parse_basic_auth(req, pass, sizeof(pass))) {
        return false;
    }
    if (secret_equal(pass, cfg.admin_pass)) {
        return true;
    }
    /* Generated passwords are 8 upper-case letters and digits. Phones often
     * type the first letter in upper case and the rest in lower case, so
     * accept any letter case for them. A password the owner chose stays
     * case-sensitive. */
    if (generated_password(cfg.admin_pass)) {
        for (char *p = pass; *p; p++) {
            *p = (char)toupper((unsigned char)*p);
        }
        return secret_equal(pass, cfg.admin_pass);
    }
    return false;
}

static void send_unauthorized(httpd_req_t *req)
{
    /* Let the web app render its password form instead of a browser login prompt. */
    send_error(req, "401 Unauthorized", "unauthorized", "admin password required");
}

/* Checks credentials and answers 401 itself when they are missing or wrong. */
static bool authenticated(httpd_req_t *req)
{
    if (credentials_match(req)) {
        return true;
    }
    send_unauthorized(req);
    return false;
}

/* First-run provisioning window: the device has never been set up and has no
 * home network, so the wizard must be reachable before any password was typed.
 * The persisted admin password (shown on the device screen) still gates
 * everything else, and the window closes for good once setup is complete. */
static bool bootstrap_window_open(void)
{
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    if (cfg.setup_done) {
        return false;
    }
    kk_net_status_t net;
    kk_net_status(&net);
    return net.state == KK_WIFI_AP || net.state == KK_WIFI_OFFLINE || net.join_pending;
}

/* allow_bootstrap = true for the three wizard calls only. Everything else is
 * protected in every network state, including AP mode. */
static bool authorize(httpd_req_t *req, bool allow_bootstrap)
{
    if (allow_bootstrap && bootstrap_window_open()) {
        return true;
    }
    return authenticated(req);
}

/* --- assets -------------------------------------------------------------- */

/* Sends one pre-compressed asset. The gzip stream is embedded verbatim by the
 * build system, so no runtime compression and no extra RAM are involved. */
static esp_err_t send_asset(httpd_req_t *req, const kk_asset_t *asset)
{
    if (!asset || !asset->start || !asset->end || asset->end <= asset->start || !asset->type) {
        send_error(req, "500 Internal Server Error", "internal", "asset not embedded");
        return ESP_OK;
    }
    httpd_resp_set_type(req, asset->type);
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(req, "Vary", "Accept-Encoding");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    return httpd_resp_send(req, (const char *)asset->start, (ssize_t)(asset->end - asset->start));
}

static esp_err_t asset_handler(httpd_req_t *req)
{
    const char *path = req->uri;
    const kk_asset_t *asset = &ASSET_INDEX;

    if (strcmp(path, "/app.js") == 0) {
        asset = &ASSET_APP_JS;
    } else if (strcmp(path, "/locale.js") == 0) {
        asset = &ASSET_LOCALE_JS;
    } else if (strcmp(path, "/style.css") == 0) {
        asset = &ASSET_STYLE_CSS;
    } else if (strcmp(path, "/clock_fonts.css") == 0) {
        asset = &ASSET_CLOCK_FONTS_CSS;
    } else if (strcmp(path, "/display") == 0) {
        asset = &ASSET_DISPLAY_HTML;
    }
    return send_asset(req, asset);
}

static esp_err_t captive_handler(httpd_req_t *req)
{
    if (strncmp(req->uri, "/api/", 5) == 0) {
        send_error(req, "404 Not Found", "not_found", "unknown API route");
        return ESP_OK;
    }
    kk_net_status_t net;
    kk_net_status(&net);
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    if ((net.state == KK_WIFI_AP || net.state == KK_WIFI_OFFLINE) && !cfg.setup_done) {
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "/setup");
        httpd_resp_send(req, NULL, 0);
        return ESP_OK;
    }
    /* unknown path outside the portal: hand the SPA its index */
    return send_asset(req, &ASSET_INDEX);
}

/* --- status -------------------------------------------------------------- */

/* Builds the status document. Wi-Fi secrets are only included when the caller
 * has authenticated: an anonymous request must never learn the AP password. */
static cJSON *status_json(bool include_secrets)
{
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    kk_net_status_t net;
    kk_net_status(&net);
    struct tm now;
    kk_clock_now_tm(&now);
    char hhmm[24], hms[24], date_iso[32];
    kk_clock_format_hm(hhmm, sizeof(hhmm), &now, true, false);
    kk_clock_format_hm(hms, sizeof(hms), &now, true, true);
    snprintf(date_iso, sizeof(date_iso), "%04d-%02d-%02d", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "fw", kk_version());
    cJSON_AddStringToObject(root, "build", kk_build_date());
    cJSON_AddStringToObject(root, "generation", kk_generation());
    cJSON_AddStringToObject(root, "device_name", cfg.device_name);
    cJSON_AddStringToObject(root, "lang", cfg.lang);
    cJSON_AddNumberToObject(root, "uptime_s", (double)(esp_timer_get_time() / 1000000));
    cJSON_AddNumberToObject(root, "heap_free", (double)esp_get_free_heap_size());
    cJSON_AddNumberToObject(root, "heap_internal",
                            (double)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(root, "psram_free",
                            (double)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    float temp_c = 0;
    if (kk_board_temperature(&temp_c)) {
        cJSON_AddNumberToObject(root, "temp_c", (double)((int)(temp_c * 10.0f + 0.5f)) / 10.0);
    } else {
        cJSON_AddNullToObject(root, "temp_c");
    }

    cJSON *wifi = cJSON_CreateObject();
    cJSON_AddStringToObject(wifi, "mode", net.ap_clients || net.state != KK_WIFI_AP ? "apsta" : "ap");
    cJSON_AddStringToObject(wifi, "state", kk_net_state_name(net.state));
    if (net.state == KK_WIFI_CONNECTED) {
        cJSON_AddStringToObject(wifi, "ssid", net.ssid);
        cJSON_AddStringToObject(wifi, "ip", net.ip);
        cJSON_AddNumberToObject(wifi, "rssi", net.rssi);
    } else {
        cJSON_AddNullToObject(wifi, "ssid");
        cJSON_AddNullToObject(wifi, "ip");
        cJSON_AddNullToObject(wifi, "rssi");
    }
    cJSON_AddStringToObject(wifi, "ap_ssid", net.ap_ssid);
    cJSON_AddStringToObject(wifi, "ap_ip", net.ap_ip);
    if (include_secrets) {
        cJSON_AddStringToObject(wifi, "ap_password", cfg.ap_pass);
    }
    cJSON_AddNumberToObject(wifi, "ap_clients", net.ap_clients);
    cJSON_AddBoolToObject(wifi, "join_pending", net.join_pending);
    cJSON_AddStringToObject(wifi, "join_error", net.join_error);
    cJSON_AddItemToObject(root, "wifi", wifi);

    cJSON *time = cJSON_CreateObject();
    cJSON_AddNumberToObject(time, "epoch", (double)kk_clock_now());
    cJSON_AddStringToObject(time, "hhmm", hhmm);
    cJSON_AddStringToObject(time, "hms", hms);
    cJSON_AddStringToObject(time, "date_iso", date_iso);
    cJSON_AddNumberToObject(time, "weekday", now.tm_wday);
    cJSON_AddStringToObject(time, "tz", kk_clock_tz());
    cJSON_AddBoolToObject(time, "synced", kk_clock_synced());
    cJSON_AddItemToObject(root, "time", time);

    kk_alarm_t next;
    long in_seconds = 0;
    cJSON *alarms = cJSON_CreateObject();
    cJSON_AddNumberToObject(alarms, "count", kk_alarm_count());
    if (kk_alarm_next(&now, &next, &in_seconds)) {
        cJSON *nj = cJSON_CreateObject();
        cJSON_AddNumberToObject(nj, "id", next.id);
        cJSON_AddNumberToObject(nj, "hour", next.hour);
        cJSON_AddNumberToObject(nj, "minute", next.minute);
        cJSON_AddStringToObject(nj, "label", next.label);
        cJSON_AddNumberToObject(nj, "in_s", (double)in_seconds);
        cJSON_AddItemToObject(alarms, "next", nj);
    } else {
        cJSON_AddNullToObject(alarms, "next");
    }
    cJSON_AddItemToObject(root, "alarms", alarms);

    uint8_t ring_id = 0;
    char ring_label[KK_ALARM_LABEL_MAX + 1] = {0};
    bool ring_snoozed = false;
    if (kk_alarm_is_ringing(&ring_id, ring_label, sizeof(ring_label), &ring_snoozed)) {
        cJSON *r = cJSON_CreateObject();
        cJSON_AddNumberToObject(r, "alarm_id", ring_id);
        cJSON_AddStringToObject(r, "label", ring_label);
        cJSON_AddBoolToObject(r, "snoozed", ring_snoozed);
        cJSON_AddItemToObject(root, "ringing", r);
    } else {
        cJSON_AddNullToObject(root, "ringing");
    }

    cJSON *setup = cJSON_CreateObject();
    cJSON_AddBoolToObject(setup, "needed", !cfg.setup_done);
    cJSON_AddBoolToObject(setup, "completed", cfg.setup_done);
    cJSON_AddItemToObject(root, "setup", setup);

    return root;
}

static esp_err_t status_handler(httpd_req_t *req)
{
    bool authed = credentials_match(req);
    if (!authed) {
        send_unauthorized(req);
        return ESP_OK;
    }
    send_json(req, status_json(authed), NULL);
    return ESP_OK;
}

/* --- config -------------------------------------------------------------- */

static void config_fill(cJSON *root)
{
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    cJSON_AddStringToObject(root, "device_name", cfg.device_name);
    cJSON_AddStringToObject(root, "lang", cfg.lang);
    cJSON_AddStringToObject(root, "tz", cfg.tz);
    cJSON_AddNumberToObject(root, "brightness", cfg.brightness);
    cJSON_AddStringToObject(root, "theme", kk_settings_theme_name(cfg.theme));
    cJSON_AddNumberToObject(root, "clock_format", cfg.clock_format);
    cJSON_AddNumberToObject(root, "clock_font", cfg.clock_font);
    cJSON_AddBoolToObject(root, "show_seconds", cfg.show_seconds);
    cJSON_AddBoolToObject(root, "show_date", cfg.show_date);
    cJSON_AddBoolToObject(root, "chime_enabled", cfg.chime_enabled);
    cJSON_AddNumberToObject(root, "chime_volume", cfg.chime_volume);
    cJSON_AddStringToObject(root, "chime_sound", kk_chime_slug(KK_CHIME_SIX_PIPS));
    cJSON_AddBoolToObject(root, "ap_always", cfg.ap_always);
}

static esp_err_t config_get_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    cJSON *root = cJSON_CreateObject();
    config_fill(root);
    send_json(req, root, NULL);
    return ESP_OK;
}

static esp_err_t config_patch_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    if (!require_json_content(req)) {
        send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
        return ESP_OK;
    }
    cJSON *root = read_json(req);
    if (!root) {
        send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
        return ESP_OK;
    }

    /* validate everything first so a bad field does not half-apply */
    if (cJSON_GetObjectItem(root, "lang")) {
        cJSON *v = cJSON_GetObjectItem(root, "lang");
        if (!cJSON_IsString(v) || kk_i18n_find(v->valuestring) < 0) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "unknown language");
            return ESP_OK;
        }
    }
    if (cJSON_GetObjectItem(root, "tz")) {
        cJSON *v = cJSON_GetObjectItem(root, "tz");
        if (!cJSON_IsString(v) || !kk_clock_tz_find(v->valuestring)) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "unknown timezone");
            return ESP_OK;
        }
    }
    if (cJSON_GetObjectItem(root, "theme")) {
        cJSON *v = cJSON_GetObjectItem(root, "theme");
        if (!cJSON_IsString(v) || kk_settings_theme_from_name(v->valuestring) < 0) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "unknown theme");
            return ESP_OK;
        }
    }
    if (cJSON_GetObjectItem(root, "brightness")) {
        cJSON *v = cJSON_GetObjectItem(root, "brightness");
        if (!cJSON_IsNumber(v) || v->valueint < 0 || v->valueint > 100) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "brightness 0..100");
            return ESP_OK;
        }
    }
    if (cJSON_GetObjectItem(root, "clock_format")) {
        cJSON *v = cJSON_GetObjectItem(root, "clock_format");
        if (!cJSON_IsNumber(v) || (v->valueint != 12 && v->valueint != 24)) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "clock_format 12 or 24");
            return ESP_OK;
        }
    }
    if (cJSON_GetObjectItem(root, "clock_font")) {
        cJSON *v = cJSON_GetObjectItem(root, "clock_font");
        if (!cJSON_IsNumber(v) || v->valueint < 0 || v->valueint > 3) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "clock_font 0..3");
            return ESP_OK;
        }
    }
    if (cJSON_GetObjectItem(root, "chime_enabled")) {
        cJSON *v = cJSON_GetObjectItem(root, "chime_enabled");
        if (!cJSON_IsBool(v)) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "chime_enabled must be boolean");
            return ESP_OK;
        }
    }
    if (cJSON_GetObjectItem(root, "chime_volume")) {
        cJSON *v = cJSON_GetObjectItem(root, "chime_volume");
        if (!cJSON_IsNumber(v) || v->valueint < 0 || v->valueint > 100) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "chime_volume 0..100");
            return ESP_OK;
        }
    }

    cJSON *v;
    if ((v = cJSON_GetObjectItem(root, "theme"))) {
        esp_err_t err = kk_settings_set_theme_name(v->valuestring);
        if (err != ESP_OK) {
            cJSON_Delete(root);
            send_error(req, "500 Internal Server Error", "theme_save_failed", esp_err_to_name(err));
            return ESP_OK;
        }
    }
    if ((v = cJSON_GetObjectItem(root, "lang"))) {
        esp_err_t err = kk_settings_set_lang(v->valuestring);
        if (err != ESP_OK) {
            cJSON_Delete(root);
            send_error(req, "500 Internal Server Error", "language_save_failed", esp_err_to_name(err));
            return ESP_OK;
        }
        kk_i18n_set_lang(v->valuestring);
    }
    if ((v = cJSON_GetObjectItem(root, "device_name")) && cJSON_IsString(v)) {
        if (kk_settings_set_device_name(v->valuestring) != ESP_OK) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "device_name 1..32 chars");
            return ESP_OK;
        }
    }
    if ((v = cJSON_GetObjectItem(root, "tz"))) {
        kk_settings_set_tz(v->valuestring);
        kk_clock_apply_tz(v->valuestring);
    }
    if ((v = cJSON_GetObjectItem(root, "brightness"))) {
        kk_settings_set_brightness((uint8_t)v->valueint);
        kk_display_set_brightness((uint8_t)v->valueint);
    }
    if ((v = cJSON_GetObjectItem(root, "clock_format"))) {
        kk_settings_set_clock_format((uint8_t)v->valueint);
    }
    if ((v = cJSON_GetObjectItem(root, "clock_font"))) {
        kk_settings_set_clock_font((uint8_t)v->valueint);
    }
    if ((v = cJSON_GetObjectItem(root, "show_seconds")) && cJSON_IsBool(v)) {
        kk_settings_set_show_seconds(cJSON_IsTrue(v));
    }
    if ((v = cJSON_GetObjectItem(root, "show_date")) && cJSON_IsBool(v)) {
        kk_settings_set_show_date(cJSON_IsTrue(v));
    }
    if ((v = cJSON_GetObjectItem(root, "chime_enabled")) && cJSON_IsBool(v)) {
        kk_settings_set_chime_enabled(cJSON_IsTrue(v));
    }
    if ((v = cJSON_GetObjectItem(root, "chime_volume")) && cJSON_IsNumber(v)) {
        kk_settings_set_chime_volume((uint8_t)v->valueint);
    }
    if ((v = cJSON_GetObjectItem(root, "ap_always")) && cJSON_IsBool(v)) {
        kk_settings_set_ap_always(cJSON_IsTrue(v));
    }

    cJSON_Delete(root);
    kk_ui_refresh();

    cJSON *out = cJSON_CreateObject();
    config_fill(out);
    send_json(req, out, NULL);
    return ESP_OK;
}

/* --- languages / timezones ---------------------------------------------- */

static esp_err_t languages_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "default", "en");
    cJSON *items = cJSON_CreateArray();
    for (int i = 0; i < kk_lang_info_count; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "code", kk_i18n_code_at(i));
        cJSON_AddStringToObject(o, "name", kk_i18n_name_at(i));
        cJSON_AddItemToArray(items, o);
    }
    cJSON_AddItemToObject(root, "items", items);
    send_json(req, root, NULL);
    return ESP_OK;
}

static esp_err_t timezones_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON *items = cJSON_CreateArray();
    for (int i = 0; i < kk_tz_count; i++) {
        const kk_tz_t *tz = kk_clock_tz_at(i);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "id", tz->id);
        cJSON_AddStringToObject(o, "label", tz->label);
        cJSON_AddNumberToObject(o, "offset_min", tz->offset_min);
        char off[24];
        int abs_min = tz->offset_min < 0 ? -tz->offset_min : tz->offset_min;
        snprintf(off, sizeof(off), "UTC%s%d:%02d", tz->offset_min < 0 ? "-" : "+", abs_min / 60, abs_min % 60);
        cJSON_AddStringToObject(o, "offset", off);
        cJSON_AddItemToArray(items, o);
    }
    cJSON_AddItemToObject(root, "items", items);
    send_json(req, root, NULL);
    return ESP_OK;
}

/* --- wifi ---------------------------------------------------------------- */

/* Shared scan implementation behind the protected networks route and the
 * first-run wizard's POST /wifi/scan. */
static esp_err_t wifi_scan_common(httpd_req_t *req)
{
    kk_wifi_ap_t *aps = calloc(32, sizeof(kk_wifi_ap_t));
    if (!aps) {
        send_error(req, "500 Internal Server Error", "internal", "out of memory");
        return ESP_OK;
    }
    int n = kk_net_scan(aps, 32, 8000);
    cJSON *root = cJSON_CreateObject();
    cJSON *items = cJSON_CreateArray();
    const char *own_ap = kk_net_ap_ssid();
    for (int i = 0; i < n; i++) {
        /* never offer the clock's own setup AP as a home network */
        if (aps[i].ssid[0] && strcmp(aps[i].ssid, own_ap) == 0) {
            continue;
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "ssid", aps[i].ssid);
        cJSON_AddNumberToObject(o, "rssi", aps[i].rssi);
        cJSON_AddBoolToObject(o, "auth", aps[i].auth);
        cJSON_AddNumberToObject(o, "channel", aps[i].channel);
        cJSON_AddItemToArray(items, o);
    }
    cJSON_AddItemToObject(root, "networks", items);
    free(aps);
    send_json(req, root, NULL);
    return ESP_OK;
}

static esp_err_t wifi_networks_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    return wifi_scan_common(req);
}

static esp_err_t wifi_scan_handler(httpd_req_t *req)
{
    if (!authorize(req, true)) { /* first-run wizard only, before setup is done */
        return ESP_OK;
    }
    return wifi_scan_common(req);
}

static esp_err_t wifi_connect_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    if (!require_json_content(req)) {
        send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
        return ESP_OK;
    }
    cJSON *root = read_json(req);
    if (!root) {
        send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
        return ESP_OK;
    }
    cJSON *ssid = cJSON_GetObjectItem(root, "ssid");
    cJSON *pass = cJSON_GetObjectItem(root, "password");
    if (!cJSON_IsString(ssid) || !ssid->valuestring[0]) {
        cJSON_Delete(root);
        send_error(req, "400 Bad Request", "invalid_value", "ssid required");
        return ESP_OK;
    }
    const char *password = cJSON_IsString(pass) ? pass->valuestring : "";
    esp_err_t err = kk_net_connect(ssid->valuestring, password, false);
    cJSON_Delete(root);
    if (err != ESP_OK) {
        send_error(req, "400 Bad Request", "wifi_connect_failed", esp_err_to_name(err));
        return ESP_OK;
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    cJSON_AddStringToObject(out, "state", "connecting");
    send_json(req, out, NULL);
    return ESP_OK;
}

static esp_err_t wifi_disconnect_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    esp_err_t err = kk_net_disconnect();
    if (err != ESP_OK) {
        send_error(req, "500 Internal Server Error", "wifi_disconnect_failed", esp_err_to_name(err));
        return ESP_OK;
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    cJSON_AddStringToObject(out, "state", "ap");
    send_json(req, out, NULL);
    return ESP_OK;
}

/* --- chime --------------------------------------------------------------- */

static esp_err_t chime_test_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    if (!kk_audio_chime_start(KK_CHIME_SIX_PIPS, cfg.chime_volume)) {
        send_error(req, "503 Service Unavailable", "audio_unavailable",
                   "audio is not ready or an alarm is ringing");
        return ESP_OK;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "ok", true);
    cJSON_AddStringToObject(root, "sound", kk_chime_slug(KK_CHIME_SIX_PIPS));
    send_json(req, root, NULL);
    return ESP_OK;
}

/* --- alarms -------------------------------------------------------------- */

static cJSON *alarm_to_json(const kk_alarm_t *a)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", a->id);
    cJSON_AddNumberToObject(o, "hour", a->hour);
    cJSON_AddNumberToObject(o, "minute", a->minute);
    cJSON *days = cJSON_CreateArray();
    for (int d = 0; d < 7; d++) {
        if (a->days & (1u << d)) {
            cJSON_AddItemToArray(days, cJSON_CreateNumber(d));
        }
    }
    cJSON_AddItemToObject(o, "days", days);
    cJSON_AddStringToObject(o, "label", a->label);
    cJSON_AddBoolToObject(o, "enabled", a->enabled);
    cJSON_AddNumberToObject(o, "snooze_min", a->snooze_min);
    cJSON_AddNumberToObject(o, "melody", a->melody);
    cJSON_AddBoolToObject(o, "one_shot", a->days == 0);
    return o;
}

static bool json_to_alarm(cJSON *root, kk_alarm_t *a)
{
    cJSON *hour = cJSON_GetObjectItem(root, "hour");
    cJSON *minute = cJSON_GetObjectItem(root, "minute");
    if (!cJSON_IsNumber(hour) || !cJSON_IsNumber(minute)) {
        return false;
    }
    a->hour = (uint8_t)hour->valueint;
    a->minute = (uint8_t)minute->valueint;

    cJSON *days = cJSON_GetObjectItem(root, "days");
    a->days = 0;
    if (days) {
        if (!cJSON_IsArray(days)) {
            return false;
        }
        cJSON *d = NULL;
        cJSON_ArrayForEach(d, days) {
            if (!cJSON_IsNumber(d) || d->valueint < 0 || d->valueint > 6) {
                return false;
            }
            a->days |= (uint8_t)(1u << d->valueint);
        }
    }

    cJSON *label = cJSON_GetObjectItem(root, "label");
    if (label && cJSON_IsString(label)) {
        strlcpy(a->label, label->valuestring, sizeof(a->label));
    }
    cJSON *enabled = cJSON_GetObjectItem(root, "enabled");
    a->enabled = enabled ? cJSON_IsTrue(enabled) : true;
    cJSON *snooze = cJSON_GetObjectItem(root, "snooze_min");
    a->snooze_min = cJSON_IsNumber(snooze) ? (uint8_t)snooze->valueint : 5;
    cJSON *melody = cJSON_GetObjectItem(root, "melody");
    a->melody = cJSON_IsNumber(melody) ? (uint8_t)melody->valueint : 0;
    return kk_alarm_valid(a);
}

static esp_err_t alarms_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    if (req->method == HTTP_GET) {
        kk_alarm_t items[KK_ALARM_MAX];
        int n = kk_alarm_snapshot(items, KK_ALARM_MAX);
        cJSON *root = cJSON_CreateObject();
        cJSON *arr = cJSON_CreateArray();
        for (int i = 0; i < n; i++) {
            cJSON_AddItemToArray(arr, alarm_to_json(&items[i]));
        }
        cJSON_AddItemToObject(root, "alarms", arr);
        send_json(req, root, NULL);
        return ESP_OK;
    }

    if (!require_json_content(req)) {
        send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
        return ESP_OK;
    }
    cJSON *root = read_json(req);
    if (!root) {
        send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
        return ESP_OK;
    }
    if (kk_alarm_count() >= KK_ALARM_MAX) {
        cJSON_Delete(root);
        send_error(req, "409 Conflict", "alarm_limit", "maximum 16 alarms");
        return ESP_OK;
    }
    kk_alarm_t a = {0};
    if (!json_to_alarm(root, &a)) {
        cJSON_Delete(root);
        send_error(req, "400 Bad Request", "invalid_value", "invalid alarm fields");
        return ESP_OK;
    }
    cJSON_Delete(root);

    uint8_t id = 0;
    esp_err_t err = kk_alarm_add(&a, &id);
    if (err != ESP_OK) {
        send_error(req, "409 Conflict", "alarm_limit", "cannot add alarm");
        return ESP_OK;
    }
    kk_alarm_get(id, &a);
    kk_ui_alarm_changed();
    send_json(req, alarm_to_json(&a), "201 Created");
    return ESP_OK;
}

static int alarm_id_from_uri(const char *uri, const char **suffix)
{
    const char *prefix = "/api/v1/alarms/";
    if (strncmp(uri, prefix, strlen(prefix)) != 0) {
        return -1;
    }
    const char *p = uri + strlen(prefix);
    char *end = NULL;
    long id = strtol(p, &end, 10);
    if (end == p || id <= 0 || id > 255) {
        return -1;
    }
    if (suffix) {
        *suffix = end;
    }
    return (int)id;
}

static esp_err_t alarms_action_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    const char *suffix = NULL;
    int id = alarm_id_from_uri(req->uri, &suffix);
    if (id < 0) {
        send_error(req, "404 Not Found", "not_found", "unknown alarm");
        return ESP_OK;
    }

    if (req->method == HTTP_DELETE) {
        if (*suffix != '\0') {
            send_error(req, "404 Not Found", "not_found", "unknown alarm route");
            return ESP_OK;
        }
        esp_err_t err = kk_alarm_remove((uint8_t)id);
        if (err != ESP_OK) {
            send_error(req, "404 Not Found", "not_found", "unknown alarm");
            return ESP_OK;
        }
        kk_ui_alarm_changed();
        cJSON *out = cJSON_CreateObject();
        cJSON_AddBoolToObject(out, "ok", true);
        send_json(req, out, NULL);
        return ESP_OK;
    }

    if (req->method == HTTP_PATCH) {
        if (*suffix != '\0') {
            send_error(req, "404 Not Found", "not_found", "unknown alarm route");
            return ESP_OK;
        }
        if (!require_json_content(req)) {
            send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
            return ESP_OK;
        }
        kk_alarm_t a;
        if (!kk_alarm_get((uint8_t)id, &a)) {
            send_error(req, "404 Not Found", "not_found", "unknown alarm");
            return ESP_OK;
        }
        cJSON *root = read_json(req);
        if (!root) {
            send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
            return ESP_OK;
        }
        /* shallow merge: patch fields replace existing ones */
        cJSON *v;
        if ((v = cJSON_GetObjectItem(root, "hour")) && cJSON_IsNumber(v)) {
            a.hour = (uint8_t)v->valueint;
        }
        if ((v = cJSON_GetObjectItem(root, "minute")) && cJSON_IsNumber(v)) {
            a.minute = (uint8_t)v->valueint;
        }
        if ((v = cJSON_GetObjectItem(root, "label")) && cJSON_IsString(v)) {
            strlcpy(a.label, v->valuestring, sizeof(a.label));
        }
        if ((v = cJSON_GetObjectItem(root, "enabled")) && cJSON_IsBool(v)) {
            a.enabled = cJSON_IsTrue(v);
        }
        if ((v = cJSON_GetObjectItem(root, "snooze_min")) && cJSON_IsNumber(v)) {
            a.snooze_min = (uint8_t)v->valueint;
        }
        if ((v = cJSON_GetObjectItem(root, "melody")) && cJSON_IsNumber(v)) {
            a.melody = (uint8_t)v->valueint;
        }
        if ((v = cJSON_GetObjectItem(root, "days")) && cJSON_IsArray(v)) {
            a.days = 0;
            cJSON *d = NULL;
            bool bad = false;
            cJSON_ArrayForEach(d, v) {
                if (!cJSON_IsNumber(d) || d->valueint < 0 || d->valueint > 6) {
                    bad = true;
                    break;
                }
                a.days |= (uint8_t)(1u << d->valueint);
            }
            if (bad) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "days 0..6");
                return ESP_OK;
            }
        }
        cJSON_Delete(root);
        if (!kk_alarm_valid(&a)) {
            send_error(req, "400 Bad Request", "invalid_value", "invalid alarm fields");
            return ESP_OK;
        }
        if (kk_alarm_update((uint8_t)id, &a) != ESP_OK) {
            send_error(req, "404 Not Found", "not_found", "unknown alarm");
            return ESP_OK;
        }
        kk_ui_alarm_changed();
        kk_alarm_get((uint8_t)id, &a);
        send_json(req, alarm_to_json(&a), NULL);
        return ESP_OK;
    }

    /* POST .../{id}/test | /snooze | /stop */
    if (req->method == HTTP_POST) {
        if (strcmp(suffix, "/test") == 0) {
            if (kk_alarm_test((uint8_t)id) != ESP_OK) {
                send_error(req, "404 Not Found", "not_found", "unknown alarm");
                return ESP_OK;
            }
        } else if (strcmp(suffix, "/snooze") == 0) {
            int minutes = 5;
            cJSON *root = read_json(req);
            if (root) {
                cJSON *v = cJSON_GetObjectItem(root, "minutes");
                if (cJSON_IsNumber(v)) {
                    minutes = v->valueint;
                }
                cJSON_Delete(root);
            }
            kk_alarm_snooze((uint8_t)id, minutes);
        } else if (strcmp(suffix, "/stop") == 0) {
            kk_alarm_stop();
        } else {
            send_error(req, "404 Not Found", "not_found", "unknown alarm action");
            return ESP_OK;
        }
        cJSON *out = cJSON_CreateObject();
        cJSON_AddBoolToObject(out, "ok", true);
        send_json(req, out, NULL);
        return ESP_OK;
    }

    send_error(req, "405 Method Not Allowed", "not_found", "method not allowed");
    return ESP_OK;
}

static esp_err_t alarms_stop_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    kk_alarm_stop();
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    send_json(req, out, NULL);
    return ESP_OK;
}

/* --- clock / setup / system --------------------------------------------- */

static esp_err_t clock_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    if (!require_json_content(req)) {
        send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
        return ESP_OK;
    }
    cJSON *root = read_json(req);
    if (!root) {
        send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
        return ESP_OK;
    }
    cJSON *epoch = cJSON_GetObjectItem(root, "epoch");
    if (!cJSON_IsNumber(epoch)) {
        cJSON_Delete(root);
        send_error(req, "400 Bad Request", "invalid_value", "epoch required");
        return ESP_OK;
    }
    esp_err_t err = kk_clock_set_epoch((time_t)epoch->valuedouble);
    cJSON_Delete(root);
    if (err != ESP_OK) {
        send_error(req, "400 Bad Request", "invalid_value", "epoch out of range");
        return ESP_OK;
    }
    kk_ui_refresh();
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    send_json(req, out, NULL);
    return ESP_OK;
}

static esp_err_t setup_get_handler(httpd_req_t *req)
{
    /* Wizard metadata is available anonymously only inside the first-run
     * window; the AP password inside it is still credential-gated. */
    bool authed = credentials_match(req);
    if (!authed && !bootstrap_window_open()) {
        send_unauthorized(req);
        return ESP_OK;
    }
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    kk_net_status_t net;
    kk_net_status(&net);
    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "needed", !cfg.setup_done);
    cJSON_AddBoolToObject(root, "completed", cfg.setup_done);
    cJSON_AddStringToObject(root, "ap_ssid", net.ap_ssid);
    if (authed) {
        cJSON_AddStringToObject(root, "ap_password", cfg.ap_pass);
    }
    cJSON_AddStringToObject(root, "ap_ip", net.ap_ip);
    cJSON_AddStringToObject(root, "url", "http://192.168.4.1/setup");
    cJSON *steps = cJSON_CreateArray();
    const char *names[] = {"language", "device", "wifi", "timezone"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        cJSON_AddItemToArray(steps, cJSON_CreateString(names[i]));
    }
    cJSON_AddItemToObject(root, "steps", steps);
    send_json(req, root, NULL);
    return ESP_OK;
}

static esp_err_t setup_complete_handler(httpd_req_t *req)
{
    if (!authorize(req, true)) { /* first-run wizard only */
        return ESP_OK;
    }
    if (!require_json_content(req)) {
        send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
        return ESP_OK;
    }
    cJSON *root = read_json(req);
    if (!root) {
        send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
        return ESP_OK;
    }

    cJSON *lang = cJSON_GetObjectItem(root, "lang");
    cJSON *name = cJSON_GetObjectItem(root, "device_name");
    cJSON *tz = cJSON_GetObjectItem(root, "tz");
    cJSON *wifi = cJSON_GetObjectItem(root, "wifi");
    cJSON *ssid = wifi ? cJSON_GetObjectItem(wifi, "ssid") : NULL;
    cJSON *pass = wifi ? cJSON_GetObjectItem(wifi, "password") : NULL;

    if (lang && cJSON_IsString(lang)) {
        if (kk_i18n_find(lang->valuestring) < 0) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "unknown language");
            return ESP_OK;
        }
        esp_err_t err = kk_settings_set_lang(lang->valuestring);
        if (err != ESP_OK) {
            cJSON_Delete(root);
            send_error(req, "500 Internal Server Error", "language_save_failed", esp_err_to_name(err));
            return ESP_OK;
        }
        kk_i18n_set_lang(lang->valuestring);
    }
    if (name && cJSON_IsString(name) && name->valuestring[0]) {
        if (kk_settings_set_device_name(name->valuestring) != ESP_OK) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "bad device name");
            return ESP_OK;
        }
    }
    if (tz && cJSON_IsString(tz)) {
        if (!kk_clock_tz_find(tz->valuestring)) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "unknown timezone");
            return ESP_OK;
        }
        kk_settings_set_tz(tz->valuestring);
        kk_clock_apply_tz(tz->valuestring);
    }

    bool connecting = cJSON_IsString(ssid) && ssid->valuestring[0];
    if (connecting) {
        const char *password = cJSON_IsString(pass) ? pass->valuestring : "";
        esp_err_t err = kk_net_connect(ssid->valuestring, password, true);
        if (err != ESP_OK) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "wifi_connect_failed", esp_err_to_name(err));
            return ESP_OK;
        }
    } else {
        kk_net_status_t net;
        kk_net_status(&net);
        if (net.join_pending) {
            cJSON_Delete(root);
            send_error(req, "409 Conflict", "wifi_connect_pending", "Wait for the current Wi-Fi attempt");
            return ESP_OK;
        }
        esp_err_t err = kk_settings_set_setup_done(true);
        if (err != ESP_OK) {
            cJSON_Delete(root);
            send_error(req, "500 Internal Server Error", "setup_save_failed", esp_err_to_name(err));
            return ESP_OK;
        }
    }

    cJSON_Delete(root);
    kk_ui_refresh();

    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    cJSON_AddStringToObject(out, "state", connecting ? "connecting" : "ap");
    cJSON_AddNullToObject(out, "ip");
    send_json(req, out, NULL);
    return ESP_OK;
}

static esp_err_t setup_handler(httpd_req_t *req)
{
    if (req->method == HTTP_GET) {
        return setup_get_handler(req);
    }
    return setup_complete_handler(req);
}

/* --- admin password ------------------------------------------------------ */

static bool admin_password_valid(const char *s)
{
    size_t len = strlen(s);
    if (len < 8 || len > KK_ADMIN_PASS_MAX) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c > 0x7e) {
            return false;
        }
    }
    return true;
}

/* POST /api/v1/admin/password {"current":"...","new":"..."}
 * Auth required; the current password is verified against NVS. The new value is
 * never echoed back or logged. */
static esp_err_t admin_password_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    if (!require_json_content(req)) {
        send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
        return ESP_OK;
    }
    cJSON *root = read_json(req);
    if (!root) {
        send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
        return ESP_OK;
    }
    cJSON *current = cJSON_GetObjectItem(root, "current");
    cJSON *next = cJSON_GetObjectItem(root, "new");
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    if (!cJSON_IsString(current) || !secret_equal(current->valuestring, cfg.admin_pass)) {
        cJSON_Delete(root);
        send_error(req, "403 Forbidden", "wrong_password", "current password is wrong");
        return ESP_OK;
    }
    if (!cJSON_IsString(next) || !admin_password_valid(next->valuestring)) {
        cJSON_Delete(root);
        send_error(req, "400 Bad Request", "invalid_value",
                   "new password must be 8..16 printable ASCII characters");
        return ESP_OK;
    }
    char value[KK_ADMIN_PASS_MAX + 1];
    strlcpy(value, next->valuestring, sizeof(value));
    cJSON_Delete(root);
    if (kk_settings_set_admin_pass(value) != ESP_OK) {
        send_error(req, "400 Bad Request", "invalid_value", "cannot save the new password");
        return ESP_OK;
    }
    ESP_LOGI(TAG, "admin password changed");
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    send_json(req, out, NULL);
    return ESP_OK;
}

static esp_err_t health_handler(httpd_req_t *req)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "ok", true);
    send_json(req, root, NULL);
    return ESP_OK;
}

static esp_err_t version_handler(httpd_req_t *req)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "fw", kk_version());
    cJSON_AddStringToObject(root, "build", kk_build_date());
    cJSON_AddStringToObject(root, "idf", "5.5.6");
    cJSON_AddStringToObject(root, "generation", kk_generation());
    send_json(req, root, NULL);
    return ESP_OK;
}

static void reboot_cb(void *arg)
{
    (void)arg;
    esp_restart();
}

static void schedule_reboot(void)
{
    const esp_timer_create_args_t args = {.callback = reboot_cb, .name = "kk_reboot"};
    esp_timer_handle_t timer = NULL;
    if (esp_timer_create(&args, &timer) == ESP_OK) {
        esp_timer_start_once(timer, 300 * 1000);
    }
}

static esp_err_t reboot_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    send_json(req, out, NULL);
    schedule_reboot();
    return ESP_OK;
}

static esp_err_t factory_reset_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    send_json(req, out, NULL);
    kk_settings_factory_reset();
    schedule_reboot();
    return ESP_OK;
}

/* --- screen -------------------------------------------------------------- */

static esp_err_t screen_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    if (!s_screen_buf) {
        s_screen_buf = heap_caps_malloc(KK_LCD_WIDTH * KK_LCD_HEIGHT * sizeof(uint16_t),
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!s_screen_buf) {
        send_error(req, "503 Service Unavailable", "busy", "no framebuffer memory");
        return ESP_OK;
    }
    if (!kk_display_copy_framebuffer(s_screen_buf, KK_LCD_WIDTH * KK_LCD_HEIGHT)) {
        send_error(req, "503 Service Unavailable", "busy", "display is updating");
        return ESP_OK;
    }
    httpd_resp_set_type(req, "application/octet-stream");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Screen-Width", "240");
    httpd_resp_set_hdr(req, "X-Screen-Height", "135");
    httpd_resp_set_hdr(req, "X-Screen-Format", "rgb565le");
    httpd_resp_send(req, (const char *)s_screen_buf, KK_LCD_WIDTH * KK_LCD_HEIGHT * sizeof(uint16_t));
    return ESP_OK;
}



/* --- display calibration -------------------------------------------------- */

static esp_err_t display_get_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    kk_display_tune_t tune;
    kk_display_tune_get(&tune);
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "mode", tune.mode);
    cJSON_AddBoolToObject(root, "invert", tune.invert);
    cJSON_AddBoolToObject(root, "bgr", tune.bgr);
    cJSON_AddBoolToObject(root, "byte_swap", tune.byte_swap);
    cJSON_AddNumberToObject(root, "gap_x", tune.gap_x);
    cJSON_AddNumberToObject(root, "gap_y", tune.gap_y);
    send_json(req, root, NULL);
    return ESP_OK;
}

static esp_err_t display_patch_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    if (!require_json_content(req)) {
        send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
        return ESP_OK;
    }
    cJSON *root = read_json(req);
    if (!root) {
        send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
        return ESP_OK;
    }
    kk_display_tune_t tune;
    kk_display_tune_get(&tune);

    cJSON *v = cJSON_GetObjectItem(root, "mode");
    if (v) {
        if (!cJSON_IsNumber(v) || v->valueint < 0 || v->valueint > 3) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "mode 0..3");
            return ESP_OK;
        }
        tune.mode = (uint8_t)v->valueint;
    }
    if ((v = cJSON_GetObjectItem(root, "invert"))) {
        tune.invert = cJSON_IsTrue(v);
    }
    if ((v = cJSON_GetObjectItem(root, "bgr"))) {
        tune.bgr = cJSON_IsTrue(v);
    }
    if ((v = cJSON_GetObjectItem(root, "byte_swap"))) {
        tune.byte_swap = cJSON_IsTrue(v);
    }
    if ((v = cJSON_GetObjectItem(root, "gap_x"))) {
        if (!cJSON_IsNumber(v) || v->valueint < 0 || v->valueint > 100) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "gap_x 0..100");
            return ESP_OK;
        }
        tune.gap_x = (uint8_t)v->valueint;
    }
    if ((v = cJSON_GetObjectItem(root, "gap_y"))) {
        if (!cJSON_IsNumber(v) || v->valueint < 0 || v->valueint > 100) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "invalid_value", "gap_y 0..100");
            return ESP_OK;
        }
        tune.gap_y = (uint8_t)v->valueint;
    }
    cJSON_Delete(root);

    esp_err_t err = kk_display_tune_apply(&tune, true);
    if (err != ESP_OK) {
        send_error(req, "500 Internal Server Error", "display_update_failed", esp_err_to_name(err));
        return ESP_OK;
    }
    return display_get_handler(req);
}

/* --- content ------------------------------------------------------------- */

static void content_news_json(cJSON *root)
{
    static kk_news_t news[KK_NEWS_MAX];
    int n = kk_content_news(news, KK_NEWS_MAX);
    time_t updated = 0;
    char error[96] = {0};
    kk_content_news_status(&updated, error, sizeof(error));

    cJSON *obj = cJSON_CreateObject();
    cJSON_AddNumberToObject(obj, "updated", (double)updated);
    if (error[0]) {
        cJSON_AddStringToObject(obj, "error", error);
    } else {
        cJSON_AddNullToObject(obj, "error");
    }
    cJSON *items = cJSON_CreateArray();
    for (int i = 0; i < n; i++) {
        cJSON *it = cJSON_CreateObject();
        cJSON_AddStringToObject(it, "title", news[i].title);
        cJSON_AddStringToObject(it, "source", news[i].source);
        cJSON_AddStringToObject(it, "link", news[i].link);
        cJSON_AddNumberToObject(it, "published", 0);
        cJSON_AddItemToArray(items, it);
    }
    cJSON_AddItemToObject(obj, "items", items);
    cJSON_AddItemToObject(root, "news", obj);
}

static void content_weather_json(cJSON *root)
{
    kk_weather_t wx;
    bool valid = kk_content_weather(&wx);
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddBoolToObject(obj, "valid", valid);
    if (!valid) {
        cJSON_AddItemToObject(root, "weather", obj);
        return;
    }
    cJSON_AddStringToObject(obj, "city", wx.city);
    cJSON_AddNumberToObject(obj, "lat", wx.lat);
    cJSON_AddNumberToObject(obj, "lon", wx.lon);
    cJSON_AddStringToObject(obj, "units", "metric");
    cJSON_AddNumberToObject(obj, "temp", wx.temp);
    cJSON_AddNumberToObject(obj, "feels", wx.feels);
    cJSON_AddNumberToObject(obj, "humidity", wx.humidity);
    cJSON_AddNumberToObject(obj, "wind_kmh", wx.wind_kmh);
    cJSON_AddNumberToObject(obj, "code", wx.code);
    cJSON_AddNumberToObject(obj, "updated", (double)wx.updated);
    cJSON *days = cJSON_CreateArray();
    for (int i = 0; i < KK_WX_DAYS; i++) {
        if (wx.days[i].date[0] == '\0') {
            continue;
        }
        cJSON *d = cJSON_CreateObject();
        cJSON_AddStringToObject(d, "date", wx.days[i].date);
        cJSON_AddNumberToObject(d, "code", wx.days[i].code);
        cJSON_AddNumberToObject(d, "tmax", wx.days[i].tmax);
        cJSON_AddNumberToObject(d, "tmin", wx.days[i].tmin);
        cJSON_AddItemToArray(days, d);
    }
    cJSON_AddItemToObject(obj, "daily", days);
    cJSON_AddItemToObject(root, "weather", obj);
}

static void content_fx_json(cJSON *root)
{
    kk_fx_t fx;
    bool valid = kk_content_fx(&fx);
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddBoolToObject(obj, "valid", valid);
    if (!valid) {
        cJSON_AddItemToObject(root, "fx", obj);
        return;
    }
    cJSON_AddStringToObject(obj, "base", fx.base);
    cJSON_AddNumberToObject(obj, "updated", (double)fx.updated);
    cJSON *rates = cJSON_CreateArray();
    for (int i = 0; i < fx.count; i++) {
        cJSON *r = cJSON_CreateObject();
        cJSON_AddStringToObject(r, "pair", fx.rates[i].pair);
        cJSON_AddNumberToObject(r, "rate", fx.rates[i].rate);
        cJSON_AddNumberToObject(r, "change", fx.rates[i].change);
        cJSON_AddItemToArray(rates, r);
    }
    cJSON_AddItemToObject(obj, "rates", rates);
    cJSON_AddItemToObject(root, "fx", obj);
}

static esp_err_t content_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "busy", kk_content_busy());
    cJSON_AddStringToObject(root, "http_error", kk_content_http_error());
    content_news_json(root);
    content_weather_json(root);
    content_fx_json(root);
    send_json(req, root, NULL);
    return ESP_OK;
}

static void content_profiles_fill(cJSON *news)
{
    cJSON *profiles = cJSON_AddArrayToObject(news, "profiles");
    for (int id = 0; id < KK_FEED_PROFILE_COUNT; id++) {
        kk_feed_profile_t profile;
        if (!kk_settings_feed_profile_copy(id, &profile)) {
            continue;
        }
        cJSON *entry = cJSON_CreateObject();
        cJSON_AddStringToObject(entry, "id", kk_feed_profile_code(id));
        cJSON_AddStringToObject(entry, "label", kk_feed_profile_label(id));
        cJSON *feeds = cJSON_AddArrayToObject(entry, "feeds");
        const kk_feed_preset_t *presets = kk_feed_presets(id);
        for (int i = 0; i < KK_FEEDS_MAX; i++) {
            cJSON *feed = cJSON_CreateObject();
            cJSON_AddStringToObject(feed, "url", profile.feeds[i]);
            cJSON_AddBoolToObject(feed, "enabled", profile.enabled[i]);
            if (presets[i].url) {
                cJSON_AddStringToObject(feed, "preset_name", presets[i].name);
                cJSON_AddStringToObject(feed, "preset_url", presets[i].url);
            }
            cJSON_AddItemToArray(feeds, feed);
        }
        cJSON_AddItemToArray(profiles, entry);
    }
}

static void content_config_fill(cJSON *root, const kk_content_cfg_t *cfg)
{
    cJSON *news = cJSON_CreateObject();
    cJSON *feeds = cJSON_CreateArray();
    for (int i = 0; i < cfg->feed_count && i < KK_FEEDS_MAX; i++) {
        if (cfg->feeds[i][0] == '\0') {
            continue;
        }
        cJSON *f = cJSON_CreateObject();
        cJSON_AddStringToObject(f, "url", cfg->feeds[i]);
        cJSON_AddBoolToObject(f, "enabled", cfg->feed_enabled[i]);
        cJSON_AddItemToArray(feeds, f);
    }
    cJSON_AddItemToObject(news, "feeds", feeds);
    cJSON_AddStringToObject(news, "profile", kk_feed_profile_code(cfg->news_profile));
    content_profiles_fill(news);
    cJSON_AddStringToObject(news, "keywords", cfg->keywords);
    cJSON_AddStringToObject(news, "stopwords", cfg->stopwords);
    cJSON_AddNumberToObject(news, "interval_min", cfg->news_interval_min);
    cJSON_AddItemToObject(root, "news", news);

    cJSON *wx = cJSON_CreateObject();
    cJSON_AddStringToObject(wx, "city", cfg->wx_city);
    cJSON_AddNumberToObject(wx, "lat", strtod(cfg->wx_lat, NULL));
    cJSON_AddNumberToObject(wx, "lon", strtod(cfg->wx_lon, NULL));
    cJSON_AddStringToObject(wx, "units", cfg->wx_units ? "imperial" : "metric");
    cJSON_AddNumberToObject(wx, "interval_min", cfg->wx_interval_min);
    cJSON_AddItemToObject(root, "weather", wx);

    cJSON *fx = cJSON_CreateObject();
    cJSON_AddStringToObject(fx, "base", cfg->fx_base);
    cJSON *pairs = cJSON_CreateArray();
    char tmp[64];
    strlcpy(tmp, cfg->fx_pairs, sizeof(tmp));
    char *save = NULL;
    for (char *p = strtok_r(tmp, ",", &save); p; p = strtok_r(NULL, ",", &save)) {
        while (*p == ' ') {
            p++;
        }
        if (*p) {
            cJSON_AddItemToArray(pairs, cJSON_CreateString(p));
        }
    }
    cJSON_AddItemToObject(fx, "pairs", pairs);
    cJSON_AddNumberToObject(fx, "interval_min", cfg->fx_interval_min);
    cJSON_AddItemToObject(root, "fx", fx);

    cJSON *ticker = cJSON_CreateObject();
    cJSON_AddBoolToObject(ticker, "enabled", cfg->ticker_enabled);
    cJSON_AddNumberToObject(ticker, "speed", cfg->ticker_speed);
    cJSON_AddNumberToObject(ticker, "first_speed", cfg->ticker_first_speed);
    cJSON_AddNumberToObject(ticker, "passes", cfg->ticker_passes);
    cJSON_AddNumberToObject(ticker, "gap_s", cfg->ticker_gap_s);
    cJSON_AddItemToObject(root, "ticker", ticker);
}

static esp_err_t content_config_get_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    kk_content_cfg_t cfg;
    kk_settings_content_copy(&cfg);
    cJSON *root = cJSON_CreateObject();
    content_config_fill(root, &cfg);
    send_json(req, root, NULL);
    return ESP_OK;
}

static bool valid_currency_code(const char *s)
{
    if (!s || strlen(s) != 3) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        if (s[i] < 'A' || s[i] > 'Z') {
            return false;
        }
    }
    return true;
}

static esp_err_t content_config_patch_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    if (!require_json_content(req)) {
        send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
        return ESP_OK;
    }
    cJSON *root = read_json(req);
    if (!root) {
        send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
        return ESP_OK;
    }

    kk_content_cfg_t cfg;
    kk_settings_content_copy(&cfg);

    const kk_content_cfg_t old = cfg;
    cJSON *news = cJSON_GetObjectItem(root, "news");
    if (news) {
        cJSON *selected = cJSON_GetObjectItem(news, "profile");
        if (selected) {
            int id = cJSON_IsString(selected) ? kk_feed_profile_find(selected->valuestring) : -1;
            kk_feed_profile_t profile;
            if (!kk_settings_feed_profile_copy(id, &profile)) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "unknown news profile");
                return ESP_OK;
            }
            cfg.news_profile = id;
            cfg.feed_count = profile.count;
            memcpy(cfg.feeds, profile.feeds, sizeof(cfg.feeds));
            memcpy(cfg.feed_enabled, profile.enabled, sizeof(cfg.feed_enabled));
        }
        cJSON *feeds = cJSON_GetObjectItem(news, "feeds");
        if (feeds) {
            if (!cJSON_IsArray(feeds) || cJSON_GetArraySize(feeds) > KK_FEEDS_MAX) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "maximum 5 feeds");
                return ESP_OK;
            }
            memset(cfg.feeds, 0, sizeof(cfg.feeds));
            memset(cfg.feed_enabled, 0, sizeof(cfg.feed_enabled));
            cfg.feed_count = 0;
            cJSON *f = NULL;
            cJSON_ArrayForEach(f, feeds) {
                cJSON *url = cJSON_GetObjectItem(f, "url");
                const char *value = cJSON_IsString(url) ? url->valuestring : NULL;
                size_t prefix = value && strncmp(value, "https://", 8) == 0 ? 8 :
                                value && strncmp(value, "http://", 7) == 0 ? 7 : 0;
                if (!value || (*value && (!prefix || !value[prefix] || value[prefix] == '/' ||
                    strpbrk(value, " \t\r\n") || strlen(value) > KK_FEED_URL_MAX))) {
                    cJSON_Delete(root);
                    send_error(req, "400 Bad Request", "invalid_value", "invalid feed URL");
                    return ESP_OK;
                }
                int i = cfg.feed_count++;
                strlcpy(cfg.feeds[i], value, sizeof(cfg.feeds[i]));
                cJSON *enabled = cJSON_GetObjectItem(f, "enabled");
                cfg.feed_enabled[i] = *value && (!enabled || cJSON_IsTrue(enabled));
            }
        }
        cJSON *v = cJSON_GetObjectItem(news, "keywords");
        if (v) {
            if (!cJSON_IsString(v) || strlen(v->valuestring) > 96) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "keywords too long");
                return ESP_OK;
            }
            strlcpy(cfg.keywords, v->valuestring, sizeof(cfg.keywords));
        }
        v = cJSON_GetObjectItem(news, "stopwords");
        if (v) {
            if (!cJSON_IsString(v) || strlen(v->valuestring) > 96) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "stopwords too long");
                return ESP_OK;
            }
            strlcpy(cfg.stopwords, v->valuestring, sizeof(cfg.stopwords));
        }
        v = cJSON_GetObjectItem(news, "interval_min");
        if (v) {
            if (!cJSON_IsNumber(v) || v->valueint < 5 || v->valueint > 1440) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "news interval 5..1440");
                return ESP_OK;
            }
            cfg.news_interval_min = (uint16_t)v->valueint;
        }
    }

    cJSON *wx = cJSON_GetObjectItem(root, "weather");
    if (wx) {
        cJSON *v = cJSON_GetObjectItem(wx, "city");
        if (v) {
            if (!cJSON_IsString(v) || strlen(v->valuestring) > 32) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "city too long");
                return ESP_OK;
            }
            strlcpy(cfg.wx_city, v->valuestring, sizeof(cfg.wx_city));
        }
        v = cJSON_GetObjectItem(wx, "lat");
        cJSON *lon = cJSON_GetObjectItem(wx, "lon");
        if (v) {
            if (!cJSON_IsNumber(v) || v->valuedouble < -90 || v->valuedouble > 90) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "lat -90..90");
                return ESP_OK;
            }
            snprintf(cfg.wx_lat, sizeof(cfg.wx_lat), "%.4f", v->valuedouble);
        }
        if (lon) {
            if (!cJSON_IsNumber(lon) || lon->valuedouble < -180 || lon->valuedouble > 180) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "lon -180..180");
                return ESP_OK;
            }
            snprintf(cfg.wx_lon, sizeof(cfg.wx_lon), "%.4f", lon->valuedouble);
        }
        v = cJSON_GetObjectItem(wx, "units");
        if (v) {
            if (!cJSON_IsString(v) || (strcmp(v->valuestring, "metric") != 0 &&
                                      strcmp(v->valuestring, "imperial") != 0)) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "units metric|imperial");
                return ESP_OK;
            }
            cfg.wx_units = strcmp(v->valuestring, "imperial") == 0 ? 1 : 0;
        }
        v = cJSON_GetObjectItem(wx, "interval_min");
        if (v) {
            if (!cJSON_IsNumber(v) || v->valueint < 5 || v->valueint > 1440) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "weather interval 5..1440");
                return ESP_OK;
            }
            cfg.wx_interval_min = (uint16_t)v->valueint;
        }
    }

    cJSON *fx = cJSON_GetObjectItem(root, "fx");
    if (fx) {
        cJSON *v = cJSON_GetObjectItem(fx, "base");
        if (v) {
            if (!cJSON_IsString(v) || !valid_currency_code(v->valuestring)) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "base must be 3 uppercase letters");
                return ESP_OK;
            }
            strlcpy(cfg.fx_base, v->valuestring, sizeof(cfg.fx_base));
        }
        v = cJSON_GetObjectItem(fx, "pairs");
        if (v) {
            if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) > KK_FX_PAIRS_MAX) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "maximum 6 pairs");
                return ESP_OK;
            }
            cfg.fx_pairs[0] = '\0';
            cJSON *pair = NULL;
            cJSON_ArrayForEach(pair, v) {
                if (!cJSON_IsString(pair) || !valid_currency_code(pair->valuestring)) {
                    cJSON_Delete(root);
                    send_error(req, "400 Bad Request", "invalid_value", "pairs must be 3 letters");
                    return ESP_OK;
                }
                if (cfg.fx_pairs[0]) {
                    strlcat(cfg.fx_pairs, ",", sizeof(cfg.fx_pairs));
                }
                strlcat(cfg.fx_pairs, pair->valuestring, sizeof(cfg.fx_pairs));
            }
        }
        v = cJSON_GetObjectItem(fx, "interval_min");
        if (v) {
            if (!cJSON_IsNumber(v) || v->valueint < 5 || v->valueint > 1440) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", "fx interval 5..1440");
                return ESP_OK;
            }
            cfg.fx_interval_min = (uint16_t)v->valueint;
        }
    }

    cJSON *ticker = cJSON_GetObjectItem(root, "ticker");
    if (ticker) {
        cJSON *enabled = cJSON_GetObjectItem(ticker, "enabled");
        if (enabled) {
            cfg.ticker_enabled = cJSON_IsTrue(enabled);
        }
        const struct {
            const char *name;
            int min, max;
            uint8_t *target;
        } controls[] = {
            {"speed", 10, 120, &cfg.ticker_speed},
            {"first_speed", 10, 240, &cfg.ticker_first_speed},
            {"passes", 1, 5, &cfg.ticker_passes},
            {"gap_s", 0, 60, &cfg.ticker_gap_s},
        };
        for (size_t i = 0; i < sizeof(controls) / sizeof(controls[0]); i++) {
            cJSON *value = cJSON_GetObjectItem(ticker, controls[i].name);
            if (!value) {
                continue;
            }
            if (!cJSON_IsNumber(value) || value->valuedouble != value->valueint ||
                value->valueint < controls[i].min || value->valueint > controls[i].max) {
                cJSON_Delete(root);
                send_error(req, "400 Bad Request", "invalid_value", controls[i].name);
                return ESP_OK;
            }
            *controls[i].target = value->valueint;
        }
    }

    cJSON_Delete(root);
    esp_err_t err = kk_settings_content_save(&cfg);
    if (err != ESP_OK) {
        send_error(req, "400 Bad Request", "invalid_value", "cannot save content config");
        return ESP_OK;
    }
    kk_settings_content_copy(&cfg);
    kk_content_config_changed(&old, &cfg);
    kk_ui_content_changed();

    cJSON *out = cJSON_CreateObject();
    content_config_fill(out, &cfg);
    send_json(req, out, NULL);
    return ESP_OK;
}

static esp_err_t content_refresh_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    char what[16] = "all";
    cJSON *root = read_json(req);
    if (root) {
        cJSON *v = cJSON_GetObjectItem(root, "what");
        if (cJSON_IsString(v)) {
            strlcpy(what, v->valuestring, sizeof(what));
        }
        cJSON_Delete(root);
    }
    if (strcmp(what, "all") != 0 && strcmp(what, "news") != 0 && strcmp(what, "weather") != 0 &&
        strcmp(what, "fx") != 0) {
        send_error(req, "400 Bad Request", "invalid_value", "what all|news|weather|fx");
        return ESP_OK;
    }
    kk_content_refresh(what);
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    send_json(req, out, NULL);
    return ESP_OK;
}

/* --- registration -------------------------------------------------------- */

static esp_err_t register_uri(httpd_handle_t server, const char *uri, httpd_method_t method,
                              esp_err_t (*handler)(httpd_req_t *))
{
    httpd_uri_t h = {
        .uri = uri,
        .method = method,
        .handler = handler,
        .user_ctx = NULL,
    };
    return httpd_register_uri_handler(server, &h);
}


/* --- telegram ------------------------------------------------------------ */

static cJSON *telegram_json(void)
{
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    kk_telegram_status_t st;
    memset(&st, 0, sizeof(st));
    kk_telegram_status(&st);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "enabled", cfg.tg_enabled);
    cJSON_AddBoolToObject(root, "token_set", cfg.tg_token[0] != '\0');
    char hint[12] = "";
    size_t len = strlen(cfg.tg_token);
    if (len > 4) {
        snprintf(hint, sizeof(hint), "…%s", cfg.tg_token + len - 4);
    }
    cJSON_AddStringToObject(root, "token_hint", hint);
    cJSON_AddStringToObject(root, "allow", cfg.tg_allow);
    char bg[8], fg[8];
    snprintf(bg, sizeof(bg), "#%06X", (unsigned)(cfg.tg_bg & 0xFFFFFF));
    snprintf(fg, sizeof(fg), "#%06X", (unsigned)(cfg.tg_fg & 0xFFFFFF));
    cJSON_AddStringToObject(root, "bg", bg);
    cJSON_AddStringToObject(root, "fg", fg);
    cJSON_AddBoolToObject(root, "sound", cfg.tg_sound);
    cJSON_AddNumberToObject(root, "melody", cfg.tg_melody);
    cJSON_AddNumberToObject(root, "volume", cfg.tg_volume);
    cJSON_AddNumberToObject(root, "passes", cfg.tg_passes);
    cJSON_AddNumberToObject(root, "speed_pct", cfg.tg_speed_pct);
    cJSON_AddNumberToObject(root, "text_px", cfg.tg_text_px);
    cJSON_AddNumberToObject(root, "quiet_start", cfg.tg_quiet_start);
    cJSON_AddNumberToObject(root, "quiet_end", cfg.tg_quiet_end);
    cJSON_AddBoolToObject(root, "running", st.enabled);
    cJSON_AddBoolToObject(root, "connected", st.connected);
    cJSON_AddStringToObject(root, "bot", st.bot_username);
    cJSON_AddStringToObject(root, "error", st.last_error);
    cJSON_AddNumberToObject(root, "unread", kk_ui_telegram_unread());

    cJSON *last = cJSON_CreateObject();
    cJSON_AddStringToObject(last, "sender", st.last_sender);
    cJSON_AddStringToObject(last, "text", st.last_text);
    cJSON_AddNumberToObject(last, "epoch", (double)st.last_message_epoch);
    cJSON_AddNumberToObject(last, "chat", (double)st.last_chat);
    cJSON_AddItemToObject(root, "last", last);

    cJSON *ignored = cJSON_CreateObject();
    cJSON_AddStringToObject(ignored, "sender", st.ignored_sender);
    cJSON_AddNumberToObject(ignored, "chat", (double)st.ignored_chat);
    cJSON_AddItemToObject(root, "ignored", ignored);
    return root;
}

static esp_err_t telegram_get_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    cJSON *out = telegram_json();
    send_json(req, out, NULL);
    return ESP_OK;
}

/* Trims surrounding whitespace in place; BotFather pastes often carry some. */
static void trim_in_place(char *text)
{
    char *start = text;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') {
        start++;
    }
    if (start != text) {
        memmove(text, start, strlen(start) + 1);
    }
    size_t len = strlen(text);
    while (len > 0) {
        char c = text[len - 1];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
            break;
        }
        text[--len] = '\0';
    }
}

static bool parse_hex_color(cJSON *value, uint32_t *out)
{
    if (!cJSON_IsString(value) || !value->valuestring[0]) {
        return false;
    }
    const char *text = value->valuestring;
    if (*text == '#') {
        text++;
    }
    if (strlen(text) != 6) {
        return false;
    }
    char *end = NULL;
    unsigned long parsed = strtoul(text, &end, 16);
    if (!end || *end != '\0') {
        return false;
    }
    *out = (uint32_t)parsed & 0xFFFFFF;
    return true;
}

static bool token_looks_valid(const char *token)
{
    size_t len = strlen(token);
    if (len < 20 || len > KK_TG_TOKEN_MAX) {
        return false;
    }
    const char *colon = strchr(token, ':');
    if (!colon || colon == token) {
        return false;
    }
    for (const char *p = token; *p; p++) {
        if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '/') {
            return false;
        }
    }
    return true;
}

static esp_err_t telegram_patch_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    if (!require_json_content(req)) {
        send_error(req, "415 Unsupported Media Type", "bad_content_type", "application/json required");
        return ESP_OK;
    }
    cJSON *root = read_json(req);
    if (!root) {
        send_error(req, "400 Bad Request", "bad_json", "invalid JSON body");
        return ESP_OK;
    }

    cJSON *passes = cJSON_GetObjectItem(root, "passes");
    cJSON *speed_pct = cJSON_GetObjectItem(root, "speed_pct");
    if ((passes && (!cJSON_IsNumber(passes) || passes->valuedouble != passes->valueint ||
                    passes->valueint < KK_TG_PASSES_MIN || passes->valueint > KK_TG_PASSES_MAX)) ||
        (speed_pct && (!cJSON_IsNumber(speed_pct) || speed_pct->valuedouble != speed_pct->valueint ||
                       speed_pct->valueint < KK_TG_SPEED_MIN || speed_pct->valueint > KK_TG_SPEED_MAX))) {
        cJSON_Delete(root);
        send_error(req, "400 Bad Request", "invalid_value", "passes must be 1–5 and speed_pct 50–200");
        return ESP_OK;
    }

    cJSON *text_px = cJSON_GetObjectItem(root, "text_px");
    if (text_px && (!cJSON_IsNumber(text_px) || text_px->valuedouble != text_px->valueint ||
                    !kk_settings_telegram_text_size_valid(text_px->valueint))) {
        cJSON_Delete(root);
        send_error(req, "400 Bad Request", "invalid_value", "text_px must be 23, 36, 48 or 64");
        return ESP_OK;
    }

    if (cJSON_IsTrue(cJSON_GetObjectItem(root, "clear_token"))) {
        kk_settings_set_telegram_token("");
    }
    cJSON *token = cJSON_GetObjectItem(root, "token");
    if (cJSON_IsString(token)) {
        char value[KK_TG_TOKEN_MAX + 1];
        strlcpy(value, token->valuestring, sizeof(value));
        trim_in_place(value);
        if (value[0] != '\0' && !token_looks_valid(value)) {
            cJSON_Delete(root);
            send_error(req, "400 Bad Request", "bad_token",
                       "token must look like 123456789:AA... from @BotFather");
            return ESP_OK;
        }
        kk_settings_set_telegram_token(value);
    }
    cJSON *allow = cJSON_GetObjectItem(root, "allow");
    if (cJSON_IsString(allow)) {
        kk_settings_set_telegram_allow(allow->valuestring);
    }
    cJSON *enabled = cJSON_GetObjectItem(root, "enabled");
    if (cJSON_IsBool(enabled)) {
        kk_settings_set_telegram_enabled(cJSON_IsTrue(enabled));
    }

    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    if (passes || speed_pct) {
        uint8_t new_passes = passes ? (uint8_t)passes->valueint : cfg.tg_passes;
        uint8_t new_speed = speed_pct ? (uint8_t)speed_pct->valueint : cfg.tg_speed_pct;
        if (kk_settings_set_telegram_playback(new_passes, new_speed) != ESP_OK) {
            cJSON_Delete(root);
            send_error(req, "500 Internal Server Error", "save_failed", "could not save message playback");
            return ESP_OK;
        }
    }
    if (text_px && kk_settings_set_telegram_text_size((uint8_t)text_px->valueint) != ESP_OK) {
        cJSON_Delete(root);
        send_error(req, "500 Internal Server Error", "save_failed", "could not save message text size");
        return ESP_OK;
    }
    uint32_t bg = cfg.tg_bg;
    uint32_t fg = cfg.tg_fg;
    bool style = false;
    if (parse_hex_color(cJSON_GetObjectItem(root, "bg"), &bg)) {
        style = true;
    }
    if (parse_hex_color(cJSON_GetObjectItem(root, "fg"), &fg)) {
        style = true;
    }
    if (style) {
        kk_settings_set_telegram_style(bg, fg);
    }

    bool sound = cfg.tg_sound;
    uint8_t melody = cfg.tg_melody;
    uint8_t volume = cfg.tg_volume;
    bool snd = false;
    cJSON *j = cJSON_GetObjectItem(root, "sound");
    if (cJSON_IsBool(j)) {
        sound = cJSON_IsTrue(j);
        snd = true;
    }
    j = cJSON_GetObjectItem(root, "melody");
    if (cJSON_IsNumber(j) && j->valueint >= 0 && j->valueint <= 2) {
        melody = (uint8_t)j->valueint;
        snd = true;
    }
    j = cJSON_GetObjectItem(root, "volume");
    if (cJSON_IsNumber(j) && j->valueint >= 0 && j->valueint <= 100) {
        volume = (uint8_t)j->valueint;
        snd = true;
    }
    if (snd) {
        kk_settings_set_telegram_sound(sound, melody, volume);
    }

    uint8_t quiet_start = cfg.tg_quiet_start;
    uint8_t quiet_end = cfg.tg_quiet_end;
    bool quiet = false;
    j = cJSON_GetObjectItem(root, "quiet_start");
    if (cJSON_IsNumber(j) && j->valueint >= 0 && j->valueint <= 23) {
        quiet_start = (uint8_t)j->valueint;
        quiet = true;
    }
    j = cJSON_GetObjectItem(root, "quiet_end");
    if (cJSON_IsNumber(j) && j->valueint >= 0 && j->valueint <= 23) {
        quiet_end = (uint8_t)j->valueint;
        quiet = true;
    }
    if (quiet) {
        kk_settings_set_telegram_quiet(quiet_start, quiet_end);
    }
    cJSON_Delete(root);

    kk_telegram_config_changed();
    cJSON *out = telegram_json();
    send_json(req, out, NULL);
    return ESP_OK;
}

static esp_err_t telegram_test_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    kk_telegram_config_changed();
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    send_json(req, out, NULL);
    return ESP_OK;
}

/* Shows a message on the clock right now; the web page uses it to preview the
 * full-screen layout without waiting for a real Telegram message. */
static esp_err_t telegram_sound_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    kk_telegram_sound_test();
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    send_json(req, out, NULL);
    return ESP_OK;
}

static esp_err_t telegram_message_handler(httpd_req_t *req)
{
    if (!authenticated(req)) {
        return ESP_OK;
    }
    char sender[32] = "Telegram";
    char text[256] = "This is a test message from the clock web page.";
    if (require_json_content(req)) {
        cJSON *root = read_json(req);
        if (root) {
            cJSON *s = cJSON_GetObjectItem(root, "sender");
            cJSON *t = cJSON_GetObjectItem(root, "text");
            if (cJSON_IsString(s) && s->valuestring[0]) {
                strlcpy(sender, s->valuestring, sizeof(sender));
            }
            if (cJSON_IsString(t) && t->valuestring[0]) {
                strlcpy(text, t->valuestring, sizeof(text));
            }
            cJSON_Delete(root);
        }
    }
    if (!kk_ui_telegram_test(sender, text)) {
        send_error(req, "409 Conflict", "preview_unavailable", "The clock could not show the test message");
        return ESP_OK;
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    send_json(req, out, NULL);
    return ESP_OK;
}

esp_err_t kk_web_init(void)
{
    /* Security by default: a fresh device must never start an open API. A
     * random 8-char admin password is generated and persisted before the HTTP
     * server starts; the device screen (parallel task) shows it to the user.
     * The value itself is never logged. */
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    if (cfg.admin_pass[0] == '\0') {
        esp_err_t secret_err = kk_settings_ensure_admin_secret();
        if (secret_err != ESP_OK) {
            ESP_LOGE(TAG, "cannot generate an admin password (%s); the API stays closed",
                     esp_err_to_name(secret_err));
        } else {
            ESP_LOGI(TAG, "generated a random admin password; it is shown on the device screen");
        }
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 48;
    config.uri_match_fn = httpd_uri_match_wildcard;
    /* 8 KB: cJSON documents live on the heap, the 4 KB request body is heap
     * allocated too; an authenticated handler keeps one ~600 B kk_settings_t
     * copy plus helpers on the stack. 12 KB was oversized for an IDF httpd
     * worker; 8 KB keeps a 2x margin over measured use. */
    config.stack_size = 8192;
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 10;
    config.send_wait_timeout = 10;

    esp_err_t err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start: %s", esp_err_to_name(err));
        return err;
    }

    register_uri(s_server, "/", HTTP_GET, asset_handler);
    register_uri(s_server, "/setup", HTTP_GET, asset_handler);
    register_uri(s_server, "/app.js", HTTP_GET, asset_handler);
    register_uri(s_server, "/locale.js", HTTP_GET, asset_handler);
    register_uri(s_server, "/style.css", HTTP_GET, asset_handler);
    register_uri(s_server, "/clock_fonts.css", HTTP_GET, asset_handler);
    register_uri(s_server, "/favicon.ico", HTTP_GET, asset_handler);
    register_uri(s_server, "/display", HTTP_GET, asset_handler);

    register_uri(s_server, "/api/v1/status", HTTP_GET, status_handler);
    register_uri(s_server, "/api/v1/config", HTTP_GET, config_get_handler);
    register_uri(s_server, "/api/v1/config", HTTP_PATCH, config_patch_handler);
    register_uri(s_server, "/api/v1/chime/test", HTTP_POST, chime_test_handler);
    register_uri(s_server, "/api/v1/display", HTTP_GET, display_get_handler);
    register_uri(s_server, "/api/v1/display", HTTP_PATCH, display_patch_handler);
    register_uri(s_server, "/api/v1/content", HTTP_GET, content_handler);
    register_uri(s_server, "/api/v1/content/config", HTTP_GET, content_config_get_handler);
    register_uri(s_server, "/api/v1/content/config", HTTP_PATCH, content_config_patch_handler);
    register_uri(s_server, "/api/v1/content/refresh", HTTP_POST, content_refresh_handler);
    register_uri(s_server, "/api/v1/languages", HTTP_GET, languages_handler);
    register_uri(s_server, "/api/v1/timezones", HTTP_GET, timezones_handler);
    register_uri(s_server, "/api/v1/wifi/networks", HTTP_GET, wifi_networks_handler);
    register_uri(s_server, "/api/v1/wifi/scan", HTTP_POST, wifi_scan_handler);
    register_uri(s_server, "/api/v1/wifi/connect", HTTP_POST, wifi_connect_handler);
    register_uri(s_server, "/api/v1/wifi/disconnect", HTTP_POST, wifi_disconnect_handler);
    register_uri(s_server, "/api/v1/alarms", HTTP_GET, alarms_handler);
    register_uri(s_server, "/api/v1/alarms", HTTP_POST, alarms_handler);
    register_uri(s_server, "/api/v1/alarms/stop", HTTP_POST, alarms_stop_handler);
    register_uri(s_server, "/api/v1/alarms/*", HTTP_DELETE, alarms_action_handler);
    register_uri(s_server, "/api/v1/alarms/*", HTTP_PATCH, alarms_action_handler);
    register_uri(s_server, "/api/v1/alarms/*", HTTP_POST, alarms_action_handler);
    register_uri(s_server, "/api/v1/clock", HTTP_POST, clock_handler);
    register_uri(s_server, "/api/v1/screen", HTTP_GET, screen_handler);
    register_uri(s_server, "/api/v1/setup", HTTP_GET, setup_handler);
    register_uri(s_server, "/api/v1/setup", HTTP_POST, setup_handler);
    register_uri(s_server, "/api/v1/setup/complete", HTTP_POST, setup_complete_handler);
    register_uri(s_server, "/api/v1/health", HTTP_GET, health_handler);
    register_uri(s_server, "/api/v1/version", HTTP_GET, version_handler);
    register_uri(s_server, "/api/v1/telegram", HTTP_GET, telegram_get_handler);
    register_uri(s_server, "/api/v1/telegram", HTTP_PATCH, telegram_patch_handler);
    register_uri(s_server, "/api/v1/telegram/test", HTTP_POST, telegram_test_handler);
    register_uri(s_server, "/api/v1/telegram/message", HTTP_POST, telegram_message_handler);
    register_uri(s_server, "/api/v1/telegram/sound", HTTP_POST, telegram_sound_handler);
    register_uri(s_server, "/api/v1/reboot", HTTP_POST, reboot_handler);
    register_uri(s_server, "/api/v1/factory_reset", HTTP_POST, factory_reset_handler);
    register_uri(s_server, "/api/v1/admin/password", HTTP_POST, admin_password_handler);

    httpd_uri_t catch_all = {
        .uri = "/*",
        .method = HTTP_GET,
        .handler = captive_handler,
        .user_ctx = NULL,
    };
    httpd_register_uri_handler(s_server, &catch_all);

    ESP_LOGI(TAG, "web server on :80 (http://kukushka.local)");
    return ESP_OK;
}
