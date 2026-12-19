#include "kk_content.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

#include "kk_cache_policy.h"
#include "kk_content_backoff.h"
#include "kk_clock.h"
#include "kk_net.h"
#include "kk_settings.h"
#include "kk_weather_code.h"

static const char *TAG = "kk_content";
static const char *NVS_NS = "kk_cache";

#define NEWS_CACHE_MAGIC 0x4B4E4557u /* "KNEW" */
#define WX_CACHE_MAGIC 0x4B575842u   /* "KWXB" */
#define FX_CACHE_MAGIC 0x4B465842u   /* "KFXB" */
#define CACHE_VERSION 1
#define HTTP_MAX_BYTES (256 * 1024)

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t count;
    int64_t updated;
    kk_news_t items[KK_NEWS_CACHE_MAX];
} news_cache_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    kk_weather_t wx;
} wx_cache_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    kk_fx_t fx;
} fx_cache_t;

static SemaphoreHandle_t s_mtx;
static TaskHandle_t s_task;
static void (*s_event_cb)(void);

static kk_news_t s_news[KK_NEWS_MAX];
/* Keep recent headline identities and the last 30 delivery times across resets. */
#define NEWS_PER_DAY 30
#define NEWS_HISTORY 128
#define NEWS_WINDOW_S 86400
#define NEWS_HISTORY_NS "kk_news"
typedef struct {
    uint32_t seen[NEWS_HISTORY];
    int64_t shown_at[NEWS_PER_DAY];
    uint16_t next_seen;
    uint16_t next_time;
} news_history_t;
static news_history_t s_history;
static nvs_handle_t s_history_nvs;
static bool s_history_ready;
static bool s_news_fetched;
static uint32_t s_news_revision;

static int s_news_count;
static time_t s_news_updated;
static char s_news_error[96];
static char s_http_error[160];

static kk_weather_t s_weather;
static kk_fx_t s_fx;

/* Wake-up bound for the content task while it has no fetch to do. This is a
 * status re-check interval (Wi-Fi state / wall clock), NOT a retry clock: the
 * task only starts an HTTPS request when a source is due according to its
 * epoch schedule below, so waking up early never causes network traffic.
 * An explicit kk_content_refresh() also calls xTaskNotifyGive() and cuts the
 * wait short, so config changes do not wait for this bound. */
#define CONTENT_WAKE_MAX_MS 15000u

/* Per-source fetch schedule (epoch based). Only content_task reads or writes
 * these fields; it is the component's single network task. */
static kk_fetch_schedule_t s_news_sched;
static kk_fetch_schedule_t s_wx_sched;
static kk_fetch_schedule_t s_fx_sched;

/* Single-flight invariant: at most one TLS request may be in flight from this
 * component. content_task calls http_get() sequentially for one source at a
 * time; the atomic flag makes an accidental second caller fail loudly instead
 * of opening a second TLS session (and corrupting the shared HTTP buffer). */
static atomic_uint s_tls_in_flight;

enum { REFRESH_NEWS = 1, REFRESH_WEATHER = 2, REFRESH_FX = 4 };
static atomic_uint s_refresh_mask;
static bool s_busy;

static nvs_handle_t s_nvs;
static bool s_nvs_ok;
static char *s_http_buf;

/* --- helpers ------------------------------------------------------------- */

static bool list_contains_ci(const char *list, const char *text)
{
    const char *p = list;
    while (p && *p) {
        while (*p == ',' || isspace((unsigned char)*p)) {
            p++;
        }
        const char *start = p;
        while (*p && *p != ',') {
            p++;
        }
        const char *end = p;
        while (end > start && isspace((unsigned char)end[-1])) {
            end--;
        }
        if (end > start && kk_rss_contains_casefold(text, start, (size_t)(end - start))) {
            return true;
        }
    }
    return false;
}

static bool news_accept(const char *title, const kk_content_cfg_t *cfg)
{
    if (cfg->stopwords[0] && list_contains_ci(cfg->stopwords, title)) {
        return false;
    }
    if (cfg->keywords[0] && !list_contains_ci(cfg->keywords, title)) {
        return false;
    }
    return true;
}

static void host_from_url(const char *url, char *out, size_t out_size)
{
    const char *p = strstr(url, "://");
    p = p ? p + 3 : url;
    const char *end = p;
    while (*end && *end != '/' && *end != ':' && *end != '?') {
        end++;
    }
    size_t len = (size_t)(end - p);
    if (len >= out_size) {
        len = out_size - 1;
    }
    memcpy(out, p, len);
    out[len] = '\0';
    if (strncmp(out, "www.", 4) == 0) {
        memmove(out, out + 4, strlen(out + 4) + 1);
    } else if (strncmp(out, "feeds.", 6) == 0) {
        memmove(out, out + 6, strlen(out + 6) + 1);
    }
}

static int split_codes(const char *csv, char codes[KK_FX_PAIRS_MAX][4])
{
    int n = 0;
    const char *p = csv;
    while (p && *p && n < KK_FX_PAIRS_MAX) {
        while (*p == ',' || isspace((unsigned char)*p)) {
            p++;
        }
        char code[4] = {0};
        int i = 0;
        while (*p && *p != ',' && i < 3) {
            code[i++] = (char)toupper((unsigned char)*p++);
        }
        while (*p && *p != ',') {
            p++;
        }
        if (i == 3) {
            memcpy(codes[n], code, 4);
            n++;
        }
    }
    return n;
}

static double json_number(cJSON *obj, const char *name, double def)
{
    cJSON *v = cJSON_GetObjectItem(obj, name);
    return cJSON_IsNumber(v) ? v->valuedouble : def;
}

/* --- HTTP ---------------------------------------------------------------- */

typedef struct {
    size_t len;
    size_t cap;
    bool overflow;
} http_ctx_t;

static esp_err_t http_event(esp_http_client_event_t *evt)
{
    if (evt->event_id != HTTP_EVENT_ON_DATA || !evt->data || evt->data_len <= 0) {
        return ESP_OK;
    }
    http_ctx_t *ctx = (http_ctx_t *)evt->user_data;
    if (!ctx || !s_http_buf) {
        return ESP_OK;
    }
    size_t need = ctx->len + (size_t)evt->data_len;
    if (need + 1 > ctx->cap) {
        ctx->overflow = true;
        return ESP_OK;
    }
    memcpy(s_http_buf + ctx->len, evt->data, (size_t)evt->data_len);
    ctx->len = need;
    s_http_buf[ctx->len] = '\0';
    return ESP_OK;
}

/* One HTTP GET into the shared PSRAM buffer. Returns false on any error.
 *
 * The client handle is created per request and released right after it. All
 * content URLs point at different hosts (user feed URLs, Open-Meteo, ER-API,
 * CoinGecko), so a keep-alive connection could never be reused across the
 * sources; requests are minutes apart, so the TLS handshake is not on a hot
 * path. Do not add a handle pool here without host-aware handle reuse. */
static bool http_get_once(const char *url, char **body, size_t *body_len)
{
    if (!s_http_buf) {
        return false;
    }
    s_http_buf[0] = '\0';
    http_ctx_t ctx = {.len = 0, .cap = HTTP_MAX_BYTES, .overflow = false};

    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 20000,
        .buffer_size = 4096,
        .buffer_size_tx = 1024,
        .user_agent = "Kukushka/2.0 (+https://kukushka.local)",
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = http_event,
        .user_data = &ctx,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        return false;
    }
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        snprintf(s_http_error, sizeof(s_http_error), "perform: %s (%s)", esp_err_to_name(err), url);
        ESP_LOGE(TAG, "GET %s: %s", url, esp_err_to_name(err));
        return false;
    }
    if (status != 200) {
        snprintf(s_http_error, sizeof(s_http_error), "HTTP %d (%s)", status, url);
        ESP_LOGE(TAG, "GET %s: HTTP %d", url, status);
        return false;
    }
    if (ctx.overflow) {
        snprintf(s_http_error, sizeof(s_http_error), "body too large (%s)", url);
        ESP_LOGE(TAG, "GET %s: body exceeds %d bytes", url, HTTP_MAX_BYTES);
        return false;
    }
    if (ctx.len == 0) {
        snprintf(s_http_error, sizeof(s_http_error), "empty body (%s)", url);
        return false;
    }
    s_http_error[0] = '\0';
    *body = s_http_buf;
    *body_len = ctx.len;
    return true;
}

/* Single-flight entry point (see the s_tls_in_flight comment). A second
 * concurrent request fails immediately instead of opening a second TLS
 * session; content_task never triggers this. */
static bool http_get(const char *url, char **body, size_t *body_len)
{
    if (atomic_exchange(&s_tls_in_flight, 1u) != 0u) {
        snprintf(s_http_error, sizeof(s_http_error), "concurrent request rejected (%s)", url);
        ESP_LOGE(TAG, "GET %s: another TLS request is already in flight", url);
        return false;
    }
    bool ok = http_get_once(url, body, body_len);
    atomic_store(&s_tls_in_flight, 0u);
    return ok;
}

/* --- parsers ------------------------------------------------------------- */

static bool parse_weather(const char *json, const kk_content_cfg_t *cfg, kk_weather_t *out)
{
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        return false;
    }
    cJSON *cur = cJSON_GetObjectItem(root, "current");
    cJSON *daily = cJSON_GetObjectItem(root, "daily");
    if (!cur || !daily) {
        cJSON_Delete(root);
        return false;
    }

    kk_weather_t w = {0};
    w.valid = true;
    strlcpy(w.city, cfg->wx_city, sizeof(w.city));
    w.lat = strtod(cfg->wx_lat, NULL);
    w.lon = strtod(cfg->wx_lon, NULL);
    w.temp = (float)json_number(cur, "temperature_2m", 0);
    w.feels = (float)json_number(cur, "apparent_temperature", 0);
    w.humidity = (int)json_number(cur, "relative_humidity_2m", 0);
    w.wind_kmh = (float)json_number(cur, "wind_speed_10m", 0);
    w.code = (int)json_number(cur, "weather_code", 0);
    w.updated = time(NULL);

    cJSON *times = cJSON_GetObjectItem(daily, "time");
    cJSON *codes = cJSON_GetObjectItem(daily, "weather_code");
    cJSON *tmax = cJSON_GetObjectItem(daily, "temperature_2m_max");
    cJSON *tmin = cJSON_GetObjectItem(daily, "temperature_2m_min");
    if (!cJSON_IsArray(times) || !cJSON_IsArray(codes) || !cJSON_IsArray(tmax) || !cJSON_IsArray(tmin)) {
        cJSON_Delete(root);
        return false;
    }
    int n = cJSON_GetArraySize(times);
    if (n > KK_WX_DAYS) {
        n = KK_WX_DAYS;
    }
    for (int i = 0; i < n; i++) {
        cJSON *t = cJSON_GetArrayItem(times, i);
        cJSON *c = cJSON_GetArrayItem(codes, i);
        cJSON *hi = cJSON_GetArrayItem(tmax, i);
        cJSON *lo = cJSON_GetArrayItem(tmin, i);
        if (cJSON_IsString(t)) {
            strlcpy(w.days[i].date, t->valuestring, sizeof(w.days[i].date));
        }
        w.days[i].code = cJSON_IsNumber(c) ? c->valueint : 0;
        w.days[i].tmax = cJSON_IsNumber(hi) ? (float)hi->valuedouble : 0;
        w.days[i].tmin = cJSON_IsNumber(lo) ? (float)lo->valuedouble : 0;
    }

    *out = w;
    cJSON_Delete(root);
    return true;
}

/* CoinGecko identifies tokens by ID, not their potentially ambiguous ticker. */
static const char *crypto_id(const char *code)
{
    static const struct { char code[4]; const char *id; } coins[] = {
        {"ADA", "cardano"}, {"BNB", "binancecoin"},
        {"BTC", "bitcoin"}, {"DOT", "polkadot"}, {"ETH", "ethereum"},
        {"LTC", "litecoin"}, {"SOL", "solana"}, {"TON", "the-open-network"}, {"TRX", "tron"},
        {"XDC", "xdce-crowd-sale"}, {"XLM", "stellar"}, {"XRP", "ripple"},
    };
    for (size_t i = 0; i < sizeof(coins) / sizeof(coins[0]); i++) {
        if (strcmp(code, coins[i].code) == 0) {
            return coins[i].id;
        }
    }
    return NULL;
}

/* --- cache --------------------------------------------------------------- */

/* The cache is a best-effort offline snapshot: losing it costs one refresh, so
 * it must never compete with settings for the small NVS partition. Three guards
 * apply to every cache write:
 *   1. write only when the data actually changed (fingerprint comparison),
 *   2. at most one persisted write per blob per KK_CACHE_MIN_WRITE_INTERVAL_S,
 *   3. nvs_get_stats() preflight: never consume the entries reserved for
 *      settings (KK_SETTINGS_NVS_RESERVE_ENTRIES in kk_settings.h).
 * A write blocked by the space guard drops the stale blob instead, and
 * kk_settings erases the whole cache namespace if a settings write ever hits
 * ESP_ERR_NVS_NOT_ENOUGH_SPACE. */
#define CACHE_WARN_INTERVAL_S (60 * 60)

typedef struct {
    uint32_t fingerprint; /* content state of the last persisted write */
    time_t saved_at;      /* time of the last persisted write, 0 = unknown */
    bool valid;           /* fingerprint describes what is currently in NVS */
} cache_state_t;

static cache_state_t s_news_cache_state;
static cache_state_t s_wx_cache_state;
static cache_state_t s_fx_cache_state;
static time_t s_cache_warn_at;

/* The fingerprints deliberately skip the "updated" timestamps: a refresh that
 * returns the same content must not produce an NVS write. */
static int news_cache_count(void)
{
    return s_news_count > KK_NEWS_CACHE_MAX ? KK_NEWS_CACHE_MAX : s_news_count;
}

static uint32_t news_cache_fingerprint(void)
{
    int count = news_cache_count();
    uint32_t hash = kk_cache_hash(KK_CACHE_FNV_SEED, &count, sizeof(count));
    for (int i = 0; i < count; i++) {
        const kk_news_t *item = &s_news[i];
        hash = kk_cache_hash(hash, item->title, strlen(item->title));
        hash = kk_cache_hash(hash, item->source, strlen(item->source));
        hash = kk_cache_hash(hash, item->link, strlen(item->link));
        hash = kk_cache_hash(hash, &item->hash, sizeof(item->hash));
    }
    return hash;
}

static uint32_t weather_cache_fingerprint(void)
{
    const kk_weather_t *wx = &s_weather;
    uint32_t hash = kk_cache_hash(KK_CACHE_FNV_SEED, &wx->valid, sizeof(wx->valid));
    hash = kk_cache_hash(hash, wx->city, strlen(wx->city));
    hash = kk_cache_hash(hash, &wx->lat, sizeof(wx->lat));
    hash = kk_cache_hash(hash, &wx->lon, sizeof(wx->lon));
    hash = kk_cache_hash(hash, &wx->temp, sizeof(wx->temp));
    hash = kk_cache_hash(hash, &wx->feels, sizeof(wx->feels));
    hash = kk_cache_hash(hash, &wx->humidity, sizeof(wx->humidity));
    hash = kk_cache_hash(hash, &wx->wind_kmh, sizeof(wx->wind_kmh));
    hash = kk_cache_hash(hash, &wx->code, sizeof(wx->code));
    for (int i = 0; i < KK_WX_DAYS; i++) {
        hash = kk_cache_hash(hash, wx->days[i].date, strlen(wx->days[i].date));
        hash = kk_cache_hash(hash, &wx->days[i].code, sizeof(wx->days[i].code));
        hash = kk_cache_hash(hash, &wx->days[i].tmax, sizeof(wx->days[i].tmax));
        hash = kk_cache_hash(hash, &wx->days[i].tmin, sizeof(wx->days[i].tmin));
    }
    return hash;
}

static uint32_t fx_cache_fingerprint(void)
{
    const kk_fx_t *fx = &s_fx;
    uint32_t hash = kk_cache_hash(KK_CACHE_FNV_SEED, &fx->valid, sizeof(fx->valid));
    hash = kk_cache_hash(hash, fx->base, strlen(fx->base));
    hash = kk_cache_hash(hash, &fx->count, sizeof(fx->count));
    for (int i = 0; i < fx->count && i < KK_FX_PAIRS_MAX; i++) {
        hash = kk_cache_hash(hash, fx->rates[i].pair, strlen(fx->rates[i].pair));
        hash = kk_cache_hash(hash, &fx->rates[i].rate, sizeof(fx->rates[i].rate));
        hash = kk_cache_hash(hash, &fx->rates[i].change, sizeof(fx->rates[i].change));
    }
    return hash;
}

/* Rate-limited warning: the content task retries every interval, so one line
 * per hour is enough to notice a persistent problem. */
static void cache_warn(const char *fmt, ...)
{
    time_t now = time(NULL);
    if (s_cache_warn_at != 0 && now >= s_cache_warn_at && now - s_cache_warn_at < CACHE_WARN_INTERVAL_S) {
        return;
    }
    s_cache_warn_at = now;
    char msg[160];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);
    ESP_LOGW(TAG, "%s", msg);
}

/* Preflight for one cache write: nvs_get_stats() must show room for the blob
 * without eating into the settings reserve. */
static bool cache_has_room(size_t blob_size)
{
    nvs_stats_t stats;
    esp_err_t err = nvs_get_stats(NULL, &stats);
    if (err != ESP_OK) {
        /* Cannot prove there is room: the cache is optional, settings are not. */
        cache_warn("nvs_get_stats failed (%s), cache write skipped", esp_err_to_name(err));
        return false;
    }
    size_t needed = kk_cache_blob_entries(blob_size);
    if (!kk_cache_has_room(stats.available_entries, needed, KK_SETTINGS_NVS_RESERVE_ENTRIES)) {
        cache_warn("NVS low (%u available, %u needed for cache + %u reserve), write skipped",
                   (unsigned)stats.available_entries, (unsigned)needed,
                   (unsigned)KK_SETTINGS_NVS_RESERVE_ENTRIES);
        return false;
    }
    return true;
}

/* Open the cache namespace lazily: kk_content_init may run while the partition
 * is still full (a settings-space recovery frees it later), so a failed open at
 * init is retried by the first cache write instead of disabling the cache until
 * the next reboot. Only the content task calls this. */
static bool cache_nvs_ready(void)
{
    if (s_nvs_ok) {
        return true;
    }
    if (nvs_open(NVS_NS, NVS_READWRITE, &s_nvs) == ESP_OK) {
        s_nvs_ok = true;
    }
    return s_nvs_ok;
}

/* kk_settings erases the whole cache namespace when a settings write runs out of
 * space. Treat a missing blob as "not persisted" so a later refresh recreates
 * it instead of trusting the stale in-RAM fingerprint. */
static bool cache_blob_present(const char *key)
{
    size_t size = 0;
    return nvs_get_blob(s_nvs, key, NULL, &size) == ESP_OK;
}

/* Low on space: erase the stale blob so its entries go back to the NVS garbage
 * collector instead of taking the last free page settings need. */
static void cache_drop(const char *key, const char *why)
{
    esp_err_t err = nvs_erase_key(s_nvs, key);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return;
    }
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    if (err == ESP_OK) {
        ESP_LOGW(TAG, "dropped %s cache (%s) to keep NVS space for settings", key, why);
    } else {
        ESP_LOGE(TAG, "cannot drop %s cache: %s", key, esp_err_to_name(err));
    }
}

/* Decide and perform one cache write. Unchanged or rate-limited data is not
 * written; a write that hits a full partition drops the stale blob. Cache
 * failures never propagate to the content task. */
static void cache_persist(cache_state_t *state, uint32_t fingerprint, const char *key,
                          const void *blob, size_t size)
{
    if (!cache_nvs_ready()) {
        return;
    }
    time_t now = time(NULL);
    if (state->valid && state->fingerprint == fingerprint) {
        if (cache_blob_present(key)) {
            return; /* nothing changed since the last persisted snapshot */
        }
        /* Purged by a settings-space recovery: recreate it on this refresh. */
        state->valid = false;
        state->saved_at = 0;
    }
    if (!kk_cache_write_due(state->valid, state->fingerprint, fingerprint, state->saved_at, now)) {
        return; /* changed, but the hourly write cap has not elapsed yet */
    }
    if (!cache_has_room(size)) {
        cache_drop(key, "no space");
        state->valid = false;
        return;
    }
    esp_err_t err = nvs_set_blob(s_nvs, key, blob, size);
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    if (err == ESP_OK) {
        state->fingerprint = fingerprint;
        state->saved_at = now;
        state->valid = true;
        return;
    }
    ESP_LOGE(TAG, "%s cache write: %s", key, esp_err_to_name(err));
    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        cache_drop(key, "write rejected");
        state->valid = false;
    }
}

static void load_cache(void)
{
    if (!s_nvs_ok) {
        return;
    }
    static news_cache_t nc;
    size_t size = sizeof(nc);
    if (nvs_get_blob(s_nvs, "news", &nc, &size) == ESP_OK && size == sizeof(nc) &&
        nc.magic == NEWS_CACHE_MAGIC && nc.version == CACHE_VERSION && nc.count <= KK_NEWS_CACHE_MAX) {
        memcpy(s_news, nc.items, sizeof(kk_news_t) * nc.count);
        s_news_count = nc.count;
        s_news_updated = (time_t)nc.updated;
        /* Treat the loaded snapshot as the persisted state so an unchanged feed
         * does not rewrite it after every reboot. */
        s_news_cache_state.fingerprint = news_cache_fingerprint();
        s_news_cache_state.valid = true;
        ESP_LOGI(TAG, "news cache: %d item(s)", s_news_count);
    }
    static wx_cache_t wc;
    size = sizeof(wc);
    if (nvs_get_blob(s_nvs, "wx", &wc, &size) == ESP_OK && size == sizeof(wc) &&
        wc.magic == WX_CACHE_MAGIC && wc.version == CACHE_VERSION) {
        s_weather = wc.wx;
        s_wx_cache_state.fingerprint = weather_cache_fingerprint();
        s_wx_cache_state.valid = true;
    }
    static fx_cache_t fc;
    size = sizeof(fc);
    if (nvs_get_blob(s_nvs, "fx", &fc, &size) == ESP_OK && size == sizeof(fc) &&
        fc.magic == FX_CACHE_MAGIC && fc.version == CACHE_VERSION) {
        s_fx = fc.fx;
        s_fx_cache_state.fingerprint = fx_cache_fingerprint();
        s_fx_cache_state.valid = true;
    }
}

static void save_news_cache(void)
{
    int count = news_cache_count();
    news_cache_t nc = {
        .magic = NEWS_CACHE_MAGIC,
        .version = CACHE_VERSION,
        .count = (uint16_t)count,
        .updated = s_news_updated,
    };
    memcpy(nc.items, s_news, sizeof(kk_news_t) * count);
    cache_persist(&s_news_cache_state, news_cache_fingerprint(), "news", &nc, sizeof(nc));
}

static void save_weather_cache(void)
{
    wx_cache_t wc = {.magic = WX_CACHE_MAGIC, .version = CACHE_VERSION, .wx = s_weather};
    cache_persist(&s_wx_cache_state, weather_cache_fingerprint(), "wx", &wc, sizeof(wc));
}

static void save_fx_cache(void)
{
    fx_cache_t fc = {.magic = FX_CACHE_MAGIC, .version = CACHE_VERSION, .fx = s_fx};
    cache_persist(&s_fx_cache_state, fx_cache_fingerprint(), "fx", &fc, sizeof(fc));
}

/* --- refresh ------------------------------------------------------------- */

uint32_t kk_content_news_revision(const kk_content_cfg_t *cfg)
{
    uint32_t hash = kk_rss_hash(cfg->keywords) ^ (kk_rss_hash(cfg->stopwords) * 31u);
    for (int i = 0; i < cfg->feed_count; i++) {
        if (cfg->feed_enabled[i]) {
            hash = kk_cache_hash(hash, cfg->feeds[i], strlen(cfg->feeds[i]) + 1);
        }
    }
    return kk_cache_hash(hash, &cfg->news_profile, sizeof(cfg->news_profile));
}

static bool refresh_news(const kk_content_cfg_t *cfg)
{
    static kk_rss_item_t fetched[KK_NEWS_MAX];
    int fetched_count = 0;
    char last_error[96] = {0};
    int ok_feeds = 0;
    int enabled_feeds = 0;

    for (int i = 0; i < cfg->feed_count && i < KK_FEEDS_MAX; i++) {
        if (!cfg->feed_enabled[i] || cfg->feeds[i][0] == '\0') {
            continue;
        }
        enabled_feeds++;
        char *body = NULL;
        size_t len = 0;
        if (!http_get(cfg->feeds[i], &body, &len)) {
            snprintf(last_error, sizeof(last_error), "feed %d failed", i + 1);
            continue;
        }
        char source[KK_RSS_SOURCE_MAX + 1] = {0};
        host_from_url(cfg->feeds[i], source, sizeof(source));
        static kk_rss_item_t items[8];
        int n = kk_rss_parse(body, len, items, 8, source);
        if (n < 0) {
            snprintf(last_error, sizeof(last_error), "feed %d returned invalid RSS/Atom", i + 1);
            continue;
        }
        ok_feeds++;
        int accepted = 0;
        for (int j = 0; j < n && accepted < 3 && fetched_count < KK_NEWS_MAX; j++) {
            if (!news_accept(items[j].title, cfg)) {
                continue;
            }
            bool dup = false;
            for (int k = 0; k < fetched_count; k++) {
                if (fetched[k].hash == items[j].hash) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                fetched[fetched_count++] = items[j];
                accepted++;
            }
        }
    }

    if (enabled_feeds && ok_feeds == 0) {
        xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
        strlcpy(s_news_error, last_error[0] ? last_error : "no feeds configured", sizeof(s_news_error));
        xSemaphoreGiveRecursive(s_mtx);
        return false;
    }

    static kk_news_t merged[KK_NEWS_MAX];
    int merged_count = 0;
    for (int i = 0; i < fetched_count; i++) {
        kk_news_t *dst = &merged[merged_count++];
        strlcpy(dst->title, fetched[i].title, sizeof(dst->title));
        strlcpy(dst->source, fetched[i].source, sizeof(dst->source));
        strlcpy(dst->link, fetched[i].link, sizeof(dst->link));
        dst->hash = fetched[i].hash;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    memcpy(s_news, merged, sizeof(kk_news_t) * merged_count);
    s_news_count = merged_count;
    s_news_fetched = true;
    s_news_revision = kk_content_news_revision(cfg);
    s_news_updated = time(NULL);
    strlcpy(s_news_error, last_error, sizeof(s_news_error));
    xSemaphoreGiveRecursive(s_mtx);
    save_news_cache();
    ESP_LOGI(TAG, "news refreshed: %d item(s)", merged_count);
    return true;
}

static bool refresh_weather(const kk_content_cfg_t *cfg)
{
    char url[384];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
             "&current=temperature_2m,apparent_temperature,relative_humidity_2m,"
             "wind_speed_10m,weather_code&daily=weather_code,temperature_2m_max,"
             "temperature_2m_min&timezone=auto&forecast_days=3",
             cfg->wx_lat, cfg->wx_lon);
    char *body = NULL;
    size_t len = 0;
    if (!http_get(url, &body, &len)) {
        return false;
    }
    kk_weather_t w;
    if (!parse_weather(body, cfg, &w)) {
        return false;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_weather = w;
    xSemaphoreGiveRecursive(s_mtx);
    save_weather_cache();
    ESP_LOGI(TAG, "weather refreshed: %s %.1f C", w.city, w.temp);
    return true;
}

static bool refresh_fx(const kk_content_cfg_t *cfg)
{
    char codes[KK_FX_PAIRS_MAX + 1][4] = {0};
    strlcpy(codes[0], cfg->fx_base, sizeof(codes[0]));
    int count = 1 + split_codes(cfg->fx_pairs, codes + 1);
    double per_usd[KK_FX_PAIRS_MAX + 1] = {0};
    char ids[192] = "";
    bool needs_fiat = false;
    for (int i = 0; i < count; i++) {
        const char *id = crypto_id(codes[i]);
        if (id) {
            if (ids[0]) {
                strlcat(ids, ",", sizeof(ids));
            }
            strlcat(ids, id, sizeof(ids));
        } else if (strcmp(codes[i], "USD") == 0) {
            per_usd[i] = 1;
        } else {
            needs_fiat = true;
        }
    }

    char *body;
    size_t len;
    if (needs_fiat && http_get("https://open.er-api.com/v6/latest/USD", &body, &len)) {
        cJSON *root = cJSON_Parse(body);
        cJSON *rates = cJSON_GetObjectItemCaseSensitive(root, "rates");
        for (int i = 0; i < count; i++) {
            if (!crypto_id(codes[i]) && per_usd[i] == 0) {
                per_usd[i] = json_number(rates, codes[i], 0);
            }
        }
        cJSON_Delete(root);
    }
    if (ids[0]) {
        char url[288];
        snprintf(url, sizeof(url), "https://api.coingecko.com/api/v3/simple/price?ids=%s&vs_currencies=usd", ids);
        if (http_get(url, &body, &len)) {
            cJSON *root = cJSON_Parse(body);
            for (int i = 0; i < count; i++) {
                const char *id = crypto_id(codes[i]);
                if (id) {
                    double usd = json_number(cJSON_GetObjectItemCaseSensitive(root, id), "usd", 0);
                    if (isfinite(usd) && usd > 0) {
                        per_usd[i] = 1.0 / usd;
                    }
                }
            }
            cJSON_Delete(root);
        }
    }
    /* Coinbase lists fiat and coins against USD in one keyless call. It
     * fills whatever the two sources above could not deliver (CoinGecko
     * answers 429 to busy shared addresses). Values arrive as strings. */
    bool missing = false;
    for (int i = 0; i < count; i++) {
        if (!(per_usd[i] > 0) || !isfinite(per_usd[i])) {
            missing = true;
        }
    }
    if (missing && http_get("https://api.coinbase.com/v2/exchange-rates?currency=USD", &body, &len)) {
        cJSON *root = cJSON_Parse(body);
        cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
        cJSON *rates = cJSON_GetObjectItemCaseSensitive(data, "rates");
        for (int i = 0; i < count; i++) {
            if (per_usd[i] > 0 && isfinite(per_usd[i])) {
                continue;
            }
            cJSON *v = cJSON_GetObjectItemCaseSensitive(rates, codes[i]);
            double value = cJSON_IsString(v) ? strtod(v->valuestring, NULL) : cJSON_IsNumber(v) ? v->valuedouble : 0;
            if (isfinite(value) && value > 0) {
                per_usd[i] = value;
            }
        }
        cJSON_Delete(root);
    }
    for (int i = 0; i < count; i++) {
        if (!(per_usd[i] > 0)) {
            ESP_LOGW(TAG, "fx: no rate for %s", codes[i]);
        }
    }
    if (per_usd[0] <= 0 || !isfinite(per_usd[0])) {
        return false;
    }

    kk_fx_t fx = {.valid = true, .updated = time(NULL)};
    strlcpy(fx.base, cfg->fx_base, sizeof(fx.base));
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    for (int i = 1; i < count; i++) {
        /* Fiat reads as "1 base = x quote" (USD/RUB 78.4). A coin reads the
         * other way round, as its price in the base (BTC/USD 94 071): the
         * inverse, 0.0000106, means nothing to anyone. */
        bool coin = crypto_id(codes[i]) != NULL && crypto_id(codes[0]) == NULL;
        double value = coin ? per_usd[0] / per_usd[i] : per_usd[i] / per_usd[0];
        if (!isfinite(value) || value <= 0) {
            continue;
        }
        kk_fx_rate_t *rate = &fx.rates[fx.count++];
        if (coin) {
            snprintf(rate->pair, sizeof(rate->pair), "%.3s/%.3s", codes[i], fx.base);
        } else {
            snprintf(rate->pair, sizeof(rate->pair), "%.3s/%.3s", fx.base, codes[i]);
        }
        rate->rate = value;
        for (int j = 0; j < s_fx.count; j++) {
            if (strcmp(s_fx.rates[j].pair, rate->pair) == 0) {
                rate->change = value - s_fx.rates[j].rate;
                break;
            }
        }
    }
    if (fx.count > 0) {
        s_fx = fx;
    }
    xSemaphoreGiveRecursive(s_mtx);
    if (fx.count == 0) {
        return false;
    }
    save_fx_cache();
    ESP_LOGI(TAG, "fx refreshed: %d pair(s)", fx.count);
    for (int i = 0; i < fx.count; i++) {
        ESP_LOGI(TAG, "fx %s = %.6g", fx.rates[i].pair, fx.rates[i].rate);
    }
    return true;
}

/* Configured interval in seconds. Settings clamp the value to 5..1440 min;
 * kk_schedule_* additionally defends against anything unexpected so a bad
 * interval can never turn the schedule into a tight loop. */
static uint32_t interval_seconds(uint16_t minutes)
{
    return (uint32_t)minutes * 60u;
}

/* Failed fetch: apply the bounded exponential backoff and log the next attempt
 * time (useful when diagnosing a flaky feed from the serial console). */
static void schedule_failure_logged(const char *what, kk_fetch_schedule_t *sched, time_t now,
                                    uint32_t interval_sec)
{
    kk_schedule_failure(sched, now, interval_sec);
    long wait_s = (long)(sched->next_retry_epoch > now ? sched->next_retry_epoch - now : 0);
    ESP_LOGW(TAG, "%s failed (%u in a row), retry in %ld s", what, (unsigned)sched->failure_count, wait_s);
}

static void content_task(void *arg)
{
    (void)arg;
    const kk_fetch_schedule_t *const sources[] = {&s_news_sched, &s_wx_sched, &s_fx_sched};
    const size_t source_count = sizeof(sources) / sizeof(sources[0]);

    for (;;) {
        kk_net_status_t net;
        kk_net_status(&net);
        time_t now = time(NULL);

        /* Offline (or the wall clock is not set yet): never touch the network.
         * The last cached content stays visible; this bounded wait only
         * re-checks the connection/clock state. An explicit refresh still
         * notifies us and is handled once the link is back. */
        if (net.state != KK_WIFI_CONNECTED || now < 1700000000) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(CONTENT_WAKE_MAX_MS));
            continue;
        }

        kk_content_cfg_t cfg;
        kk_settings_content_copy(&cfg);
        unsigned requested = atomic_exchange(&s_refresh_mask, 0);

        /* Explicit refresh (web UI button / content config save) is a one-shot
         * user action: it drops the failure backoff for the requested sources
         * so the attempt happens now. It cannot become a retry loop - the mask
         * is consumed here and every automatic retry below goes through the
         * exponential schedule. */
        if (requested & REFRESH_NEWS) {
            kk_schedule_force(&s_news_sched);
        }
        if (requested & REFRESH_WEATHER) {
            kk_schedule_force(&s_wx_sched);
        }
        if (requested & REFRESH_FX) {
            kk_schedule_force(&s_fx_sched);
        }

        /* Sleep is derived from the epoch schedule: the nearest due or retry
         * deadline, clamped only by the status re-check bound. The old fixed
         * 5 s notification timeout is gone, so an early wake-up caused by a
         * Wi-Fi re-check can never trigger a failed HTTPS request again. */
        uint32_t wait_ms = kk_schedule_wait_ms(sources, source_count, now, CONTENT_WAKE_MAX_MS);
        if (wait_ms != 0) {
            /* Task notifications are sticky: an xTaskNotifyGive() that arrives
             * between the check above and the wait wakes us immediately. */
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms));
            continue;
        }

        xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
        s_busy = true;
        xSemaphoreGiveRecursive(s_mtx);

        /* Sources are fetched one after another: http_get() is never called
         * concurrently, so at most one TLS request is in flight from this
         * component. A failure only advances that source's own schedule; it
         * never poisons the other sources. */
        bool changed = false;
        if (kk_schedule_due(&s_news_sched, time(NULL))) {
            uint32_t interval = interval_seconds(cfg.news_interval_min);
            bool ok = refresh_news(&cfg);
            time_t done = time(NULL);
            if (ok) {
                kk_schedule_success(&s_news_sched, done, interval);
                changed = true;
            } else {
                schedule_failure_logged("news", &s_news_sched, done, interval);
            }
        }
        if (kk_schedule_due(&s_wx_sched, time(NULL))) {
            uint32_t interval = interval_seconds(cfg.wx_interval_min);
            bool ok = refresh_weather(&cfg);
            time_t done = time(NULL);
            if (ok) {
                kk_schedule_success(&s_wx_sched, done, interval);
                changed = true;
            } else {
                schedule_failure_logged("weather", &s_wx_sched, done, interval);
            }
        }
        if (kk_schedule_due(&s_fx_sched, time(NULL))) {
            uint32_t interval = interval_seconds(cfg.fx_interval_min);
            bool ok = refresh_fx(&cfg);
            time_t done = time(NULL);
            if (ok) {
                kk_schedule_success(&s_fx_sched, done, interval);
                changed = true;
            } else {
                schedule_failure_logged("fx", &s_fx_sched, done, interval);
            }
        }

        xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
        s_busy = false;
        xSemaphoreGiveRecursive(s_mtx);

        if (changed && s_event_cb) {
            s_event_cb();
        }
    }
}

/* --- public API ---------------------------------------------------------- */

esp_err_t kk_content_init(void)
{
    s_mtx = xSemaphoreCreateRecursiveMutex();
    if (!s_mtx) {
        return ESP_ERR_NO_MEM;
    }
    s_http_buf = heap_caps_malloc(HTTP_MAX_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_http_buf) {
        ESP_LOGW(TAG, "no PSRAM for HTTP buffer, content disabled");
        return ESP_ERR_NO_MEM;
    }
    s_http_buf[0] = '\0';

    if (nvs_open(NVS_NS, NVS_READWRITE, &s_nvs) == ESP_OK) {
        s_nvs_ok = true;
    }
    memset(s_news, 0, sizeof(s_news));
    memset(&s_weather, 0, sizeof(s_weather));
    memset(&s_fx, 0, sizeof(s_fx));
    load_cache();
    if (nvs_open(NEWS_HISTORY_NS, NVS_READWRITE, &s_history_nvs) == ESP_OK) {
        size_t size = sizeof(s_history);
        esp_err_t err = nvs_get_blob(s_history_nvs, "history", &s_history, &size);
        s_history_ready = err == ESP_ERR_NVS_NOT_FOUND ||
                          (err == ESP_OK && size == sizeof(s_history) &&
                           s_history.next_seen < NEWS_HISTORY && s_history.next_time < NEWS_PER_DAY);
    }
    return ESP_OK;
}

void kk_content_start(void)
{
    if (!s_task && s_mtx) {
        xTaskCreate(content_task, "kk_content", 12288, NULL, 3, &s_task);
    }
}

void kk_content_refresh(const char *what)
{
    unsigned requested = 0;
    if (!what || strcmp(what, "all") == 0) {
        requested = REFRESH_NEWS | REFRESH_WEATHER | REFRESH_FX;
    } else if (strcmp(what, "news") == 0) {
        requested = REFRESH_NEWS;
    } else if (strcmp(what, "weather") == 0) {
        requested = REFRESH_WEATHER;
    } else if (strcmp(what, "fx") == 0) {
        requested = REFRESH_FX;
    }
    atomic_fetch_or(&s_refresh_mask, requested);
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

void kk_content_config_changed(const kk_content_cfg_t *old, const kk_content_cfg_t *cfg)
{
    if (kk_content_news_revision(old) != kk_content_news_revision(cfg) ||
        old->news_interval_min != cfg->news_interval_min) {
        kk_content_refresh("news");
    }
    if (strcmp(old->wx_city, cfg->wx_city) || strcmp(old->wx_lat, cfg->wx_lat) ||
        strcmp(old->wx_lon, cfg->wx_lon) || old->wx_interval_min != cfg->wx_interval_min) {
        kk_content_refresh("weather");
    }
    if (strcmp(old->fx_base, cfg->fx_base) || strcmp(old->fx_pairs, cfg->fx_pairs) ||
        old->fx_interval_min != cfg->fx_interval_min) {
        kk_content_refresh("fx");
    }
}

void kk_content_set_event_cb(void (*cb)(void))
{
    s_event_cb = cb;
}

const char *kk_content_http_error(void)
{
    return s_http_error;
}

bool kk_content_busy(void)
{
    if (!s_mtx) {
        return false;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    bool busy = s_busy;
    xSemaphoreGiveRecursive(s_mtx);
    return busy;
}

int kk_content_news(kk_news_t *out, int max)
{
    if (!out || max <= 0 || !s_mtx) {
        return 0;
    }
    kk_content_cfg_t cfg;
    kk_settings_content_copy(&cfg);
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    int n = 0;
    bool enabled = false;
    for (int i = 0; i < cfg.feed_count; i++) {
        enabled |= cfg.feed_enabled[i];
    }
    int count = (!enabled || (s_news_fetched &&
                s_news_revision != kk_content_news_revision(&cfg))) ? 0 : s_news_count;
    for (int i = 0; i < count && n < max; i++) {
        if (news_accept(s_news[i].title, &cfg)) {
            out[n++] = s_news[i];
        }
    }
    xSemaphoreGiveRecursive(s_mtx);
    return n;
}

/* Rotation through the cached headlines once every one has been shown. */
static int s_rotate;

bool kk_content_next_headline(const kk_content_cfg_t *cfg, kk_news_t *out)
{
    if (!s_history_ready || !kk_clock_is_set()) {
        return false;
    }

    bool found = false;
    int64_t now = time(NULL);
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    if (s_news_fetched && s_news_count > 0 && s_news_revision == kk_content_news_revision(cfg)) {
        /* New headlines first, oldest of them first (feeds list the newest
         * item on top). Their hashes are remembered in NVS so a reboot does
         * not replay them as new. */
        for (int i = s_news_count - 1; i >= 0 && !found; i--) {
            uint32_t hash = kk_rss_hash(s_news[i].title);
            bool seen = false;
            for (int j = 0; j < NEWS_HISTORY; j++) {
                if (s_history.seen[j] == hash) {
                    seen = true;
                    break;
                }
            }
            if (seen) {
                continue;
            }
            news_history_t next = s_history;
            next.seen[next.next_seen] = hash;
            next.shown_at[next.next_time] = now;
            next.next_seen = (next.next_seen + 1) % NEWS_HISTORY;
            next.next_time = (next.next_time + 1) % NEWS_PER_DAY;
            s_history = next;
            if (nvs_set_blob(s_history_nvs, "history", &next, sizeof(next)) == ESP_OK) {
                nvs_commit(s_history_nvs);
            }
            *out = s_news[i];
            found = true;
        }
        /* Everything has been shown: keep the line alive by cycling through
         * the current headlines. This writes nothing to flash. */
        if (!found) {
            s_rotate = (s_rotate + 1) % s_news_count;
            *out = s_news[s_news_count - 1 - s_rotate];
            found = true;
        }
    }
    xSemaphoreGiveRecursive(s_mtx);
    return found;
}

void kk_content_news_status(time_t *updated, char *error, size_t error_len)
{
    if (!s_mtx) {
        if (updated) {
            *updated = 0;
        }
        if (error && error_len) {
            error[0] = '\0';
        }
        return;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    if (updated) {
        *updated = s_news_updated;
    }
    if (error && error_len) {
        strlcpy(error, s_news_error, error_len);
    }
    xSemaphoreGiveRecursive(s_mtx);
}

bool kk_content_weather(kk_weather_t *out)
{
    if (!out || !s_mtx) {
        return false;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    *out = s_weather;
    xSemaphoreGiveRecursive(s_mtx);
    kk_content_cfg_t cfg;
    kk_settings_content_copy(&cfg);
    return out->valid && strcmp(out->city, cfg.wx_city) == 0
        && fabs(out->lat - strtod(cfg.wx_lat, NULL)) < 0.00005
        && fabs(out->lon - strtod(cfg.wx_lon, NULL)) < 0.00005;
}

bool kk_content_fx(kk_fx_t *out)
{
    if (!out || !s_mtx) {
        return false;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    *out = s_fx;
    xSemaphoreGiveRecursive(s_mtx);
    kk_content_cfg_t cfg;
    kk_settings_content_copy(&cfg);
    if (!out->valid || strcmp(out->base, cfg.fx_base) != 0) {
        return false;
    }
    char codes[KK_FX_PAIRS_MAX][4] = {0};
    int wanted = split_codes(cfg.fx_pairs, codes);
    int kept = 0;
    for (int i = 0; i < out->count; i++) {
        for (int j = 0; j < wanted; j++) {
            const char *pair = out->rates[i].pair;
            /* "BASE/CODE" for fiat, "CODE/BASE" for a coin. */
            bool fiat = strncmp(pair, out->base, 3) == 0 && strcmp(pair + 4, codes[j]) == 0;
            bool coin = strncmp(pair, codes[j], 3) == 0 && strcmp(pair + 4, out->base) == 0;
            if (fiat || coin) {
                out->rates[kept++] = out->rates[i];
                break;
            }
        }
    }
    out->count = kept;
    return kept > 0;
}
