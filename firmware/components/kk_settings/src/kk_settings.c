#include "kk_settings.h"

#include <stddef.h>
#include <string.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "kk_clock.h"
#include "kk_i18n.h"

static const char *TAG = "kk_settings";
static const char *NVS_NS = "kk_cfg";
/* Disposable content cache, owned by kk_content. The name is duplicated here on
 * purpose: kk_settings must be able to free that space even before kk_content
 * starts, and depending on kk_content would be a circular component dependency. */
static const char *CACHE_NS = "kk_cache";

#define CONTENT_MAGIC 0x4B4B434Eu /* "KKCN" */
#define CONTENT_VERSION 2

/* On-flash layout from firmware 2.0.11 and earlier. */
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    char feeds[4][KK_FEED_URL_MAX + 1];
    bool feed_enabled[4];
    uint8_t feed_count;
    char keywords[97], stopwords[97];
    uint16_t news_interval_min;
    char wx_city[33], wx_lat[16], wx_lon[16];
    uint8_t wx_units;
    uint16_t wx_interval_min;
    char fx_base[4], fx_pairs[64];
    uint16_t fx_interval_min;
    bool ticker_enabled;
    uint8_t ticker_speed;
} content_v1_t;

typedef struct {
    uint8_t id;
    kk_feed_profile_t sources;
} profile_record_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t profile_count;
    kk_content_cfg_t cfg;
    /* Presets are in flash. Only edited profiles and the imported list go in NVS. */
    profile_record_t profiles[];
} content_blob_t;

static nvs_handle_t s_nvs;
static kk_settings_t s_cfg;
static kk_content_cfg_t s_content;
static kk_feed_profile_t s_profiles[KK_FEED_PROFILE_COUNT];
static bool s_have_existing;
static SemaphoreHandle_t s_mtx;
static bool s_ready;

static const char *THEME_NAMES[KK_THEME_COUNT] = {"crimson", "amber", "matrix", "ice", "red-led", "mono"};

static void load_profile(kk_content_cfg_t *cfg, const kk_feed_profile_t *profile)
{
    memcpy(cfg->feeds, profile->feeds, sizeof(cfg->feeds));
    memcpy(cfg->feed_enabled, profile->enabled, sizeof(cfg->feed_enabled));
    cfg->feed_count = profile->count;
}

static kk_feed_profile_t profile_from_config(const kk_content_cfg_t *cfg)
{
    kk_feed_profile_t profile = {.count = cfg->feed_count};
    for (int i = 0; i < profile.count; i++) {
        strlcpy(profile.feeds[i], cfg->feeds[i], sizeof(profile.feeds[i]));
        profile.enabled[i] = cfg->feed_enabled[i] && profile.feeds[i][0];
    }
    return profile;
}

static kk_feed_profile_t default_profile(int profile)
{
    kk_feed_profile_t defaults = {0};
    const kk_feed_preset_t *presets = kk_feed_presets(profile);
    for (int i = 0; i < KK_FEEDS_MAX && presets[i].url; i++) {
        strlcpy(defaults.feeds[i], presets[i].url, sizeof(defaults.feeds[i]));
        defaults.enabled[i] = true;
        defaults.count++;
    }
    return defaults;
}

void kk_settings_content_defaults(kk_content_cfg_t *c)
{
    memset(c, 0, sizeof(*c));
    kk_feed_profile_t english = default_profile(KK_FEEDS_EN);
    load_profile(c, &english);
    c->news_interval_min = 48;

    strlcpy(c->wx_city, "Tbilisi", sizeof(c->wx_city));
    strlcpy(c->wx_lat, "41.6934", sizeof(c->wx_lat));
    strlcpy(c->wx_lon, "44.8015", sizeof(c->wx_lon));
    c->wx_units = 0;
    c->wx_interval_min = 30;

    strlcpy(c->fx_base, "USD", sizeof(c->fx_base));
    strlcpy(c->fx_pairs, "EUR,CNY,GEL", sizeof(c->fx_pairs));
    c->fx_interval_min = 60;

    c->ticker_enabled = false;
    c->ticker_speed = 65;
    c->ticker_first_speed = 130;
    c->ticker_passes = 2;
}

static uint16_t clamp_interval(uint16_t value, uint16_t def)
{
    if (value < 5 || value > 1440) {
        return def;
    }
    return value;
}

static void sanitize_content(kk_content_cfg_t *c)
{
    if (c->feed_count > KK_FEEDS_MAX) {
        c->feed_count = KK_FEEDS_MAX;
    }
    for (int i = 0; i < KK_FEEDS_MAX; i++) {
        c->feeds[i][KK_FEED_URL_MAX] = '\0';
    }
    c->keywords[sizeof(c->keywords) - 1] = '\0';
    c->stopwords[sizeof(c->stopwords) - 1] = '\0';
    c->news_interval_min = clamp_interval(c->news_interval_min, 48);
    c->wx_interval_min = clamp_interval(c->wx_interval_min, 30);
    c->fx_interval_min = clamp_interval(c->fx_interval_min, 60);

    if (c->wx_units > 1) {
        c->wx_units = 0;
    }
    if (c->wx_city[0] == '\0') {
        strlcpy(c->wx_city, "Tbilisi", sizeof(c->wx_city));
    }
    if (c->wx_lat[0] == '\0') {
        strlcpy(c->wx_lat, "41.6934", sizeof(c->wx_lat));
    }
    if (c->wx_lon[0] == '\0') {
        strlcpy(c->wx_lon, "44.8015", sizeof(c->wx_lon));
    }

    /* normalise the base code and pair list to upper case */
    for (char *p = c->fx_base; *p; p++) {
        if (*p >= 'a' && *p <= 'z') {
            *p = (char)(*p - 'a' + 'A');
        }
    }
    if (strlen(c->fx_base) != 3) {
        strlcpy(c->fx_base, "USD", sizeof(c->fx_base));
    }
    for (char *p = c->fx_pairs; *p; p++) {
        if (*p >= 'a' && *p <= 'z') {
            *p = (char)(*p - 'a' + 'A');
        }
    }
    if (c->fx_pairs[0] == '\0') {
        strlcpy(c->fx_pairs, "EUR", sizeof(c->fx_pairs));
    }
    if (c->ticker_first_speed < 10 || c->ticker_first_speed > 240) {
        c->ticker_first_speed = 130;
    }
    if (c->ticker_passes < 1 || c->ticker_passes > 5) {
        c->ticker_passes = 2;
    }
    if (c->ticker_gap_s > 60) {
        c->ticker_gap_s = 60;
    }
    if (c->ticker_speed < 10) {
        c->ticker_speed = 10;
    }
    if (c->ticker_speed > 120) {
        c->ticker_speed = 120;
    }
}

/* --- NVS space safety ---------------------------------------------------- */

/* Erase the disposable content cache ("kk_cache"). Only cache blobs are
 * dropped: settings ("kk_cfg"), alarms, the clock snapshot and display
 * calibration live in other namespaces and are never touched here.
 * Callers hold s_mtx; this function takes no kk_* lock, so the lock order stays
 * settings mutex -> NVS internal lock and cannot deadlock against kk_content. */
static esp_err_t cache_erase(void)
{
    nvs_handle_t cache;
    esp_err_t err = nvs_open(CACHE_NS, NVS_READONLY, &cache);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK; /* nothing cached yet */
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cache erase: nvs_open: %s", esp_err_to_name(err));
        return err;
    }
    nvs_close(cache);

    err = nvs_open(CACHE_NS, NVS_READWRITE, &cache);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cache erase: nvs_open rw: %s", esp_err_to_name(err));
        return err;
    }
    size_t used = 0;
    err = nvs_get_used_entry_count(cache, &used);
    if (err == ESP_OK && used == 0) {
        nvs_close(cache);
        return ESP_OK;
    }
    err = nvs_erase_all(cache);
    if (err == ESP_OK) {
        err = nvs_commit(cache);
    }
    nvs_close(cache);
    if (err == ESP_OK) {
        ESP_LOGW(TAG, "content cache erased to keep NVS space for settings");
    } else {
        ESP_LOGE(TAG, "cache erase failed: %s", esp_err_to_name(err));
    }
    return err;
}

/* nvs_commit with one recovery attempt: a full partition must never lose a
 * settings change, so the cache is dropped and the commit is retried once. */
static esp_err_t commit_guarded(void)
{
    esp_err_t err = nvs_commit(s_nvs);
    if (err == ESP_OK) {
        return ESP_OK;
    }
    if (err != ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        ESP_LOGE(TAG, "nvs_commit: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGW(TAG, "NVS full on settings commit, erasing content cache");
    cache_erase();
    err = nvs_commit(s_nvs);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_commit retry: %s", esp_err_to_name(err));
    }
    return err;
}

/* Cheap preflight for user-facing settings writes: when the partition runs low,
 * drop the disposable cache before risking a settings write. Called by every
 * guarded writer; the failure path above is the belt-and-braces fallback. */
static void settings_reserve_space(void)
{
    nvs_stats_t stats;
    esp_err_t err = nvs_get_stats(NULL, &stats);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_get_stats: %s", esp_err_to_name(err));
        return;
    }
    if (stats.available_entries >= KK_SETTINGS_NVS_RESERVE_ENTRIES) {
        return;
    }
    ESP_LOGW(TAG, "NVS low (%u entries available, reserve %u), erasing content cache",
             (unsigned)stats.available_entries, (unsigned)KK_SETTINGS_NVS_RESERVE_ENTRIES);
    cache_erase();
}

/* Guarded writers. The old code ignored nvs_set_* results and committed
 * "successfully", so a change could be lost silently when the partition was
 * full. These helpers capture the error, recover from
 * ESP_ERR_NVS_NOT_ENOUGH_SPACE once by dropping the content cache and retrying,
 * log it and return it to the caller. They never abort. */
static esp_err_t put_str_guarded(const char *key, const char *value)
{
    settings_reserve_space();
    esp_err_t err = nvs_set_str(s_nvs, key, value);
    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        ESP_LOGW(TAG, "NVS full writing '%s', erasing content cache", key);
        cache_erase();
        err = nvs_set_str(s_nvs, key, value);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_set_str '%s': %s", key, esp_err_to_name(err));
    }
    return err;
}

static esp_err_t put_u8_guarded(const char *key, uint8_t value)
{
    settings_reserve_space();
    esp_err_t err = nvs_set_u8(s_nvs, key, value);
    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        ESP_LOGW(TAG, "NVS full writing '%s', erasing content cache", key);
        cache_erase();
        err = nvs_set_u8(s_nvs, key, value);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_set_u8 '%s': %s", key, esp_err_to_name(err));
    }
    return err;
}

static esp_err_t put_u32_guarded(const char *key, uint32_t value)
{
    settings_reserve_space();
    esp_err_t err = nvs_set_u32(s_nvs, key, value);
    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        ESP_LOGW(TAG, "NVS full writing '%s', erasing content cache", key);
        cache_erase();
        err = nvs_set_u32(s_nvs, key, value);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_set_u32 '%s': %s", key, esp_err_to_name(err));
    }
    return err;
}

static esp_err_t put_blob_guarded(const char *key, const void *data, size_t size)
{
    settings_reserve_space();
    esp_err_t err = nvs_set_blob(s_nvs, key, data, size);
    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        ESP_LOGW(TAG, "NVS full writing '%s', erasing content cache", key);
        cache_erase();
        err = nvs_set_blob(s_nvs, key, data, size);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_set_blob '%s': %s", key, esp_err_to_name(err));
    }
    return err;
}

static esp_err_t erase_key_guarded(const char *key)
{
    settings_reserve_space();
    esp_err_t err = nvs_erase_key(s_nvs, key);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_erase_key '%s': %s", key, esp_err_to_name(err));
    }
    return err;
}

void kk_settings_content_copy(kk_content_cfg_t *out)
{
    if (!out) {
        return;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    *out = s_content;
    xSemaphoreGiveRecursive(s_mtx);
}

bool kk_settings_feed_profile_copy(int profile, kk_feed_profile_t *out)
{
    if (profile < 0 || profile >= KK_FEED_PROFILE_COUNT || !out) {
        return false;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    bool found = profile != KK_FEEDS_EXISTING || s_have_existing;
    if (found) {
        *out = s_profiles[profile];
    }
    xSemaphoreGiveRecursive(s_mtx);
    return found;
}

static bool profile_is_default(int id, const kk_feed_profile_t *profile)
{
    if (id == KK_FEEDS_EXISTING || profile->count != KK_FEEDS_MAX) {
        return false;
    }
    const kk_feed_preset_t *presets = kk_feed_presets(id);
    for (int i = 0; i < KK_FEEDS_MAX; i++) {
        if (!profile->enabled[i] || strcmp(profile->feeds[i], presets[i].url) != 0) {
            return false;
        }
    }
    return true;
}

esp_err_t kk_settings_content_save(const kk_content_cfg_t *cfg)
{
    if (!cfg || cfg->feed_count > KK_FEEDS_MAX || cfg->news_profile >= KK_FEED_PROFILE_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    content_blob_t *blob = malloc(sizeof(*blob) + sizeof(profile_record_t) * KK_FEED_PROFILE_COUNT);
    if (!blob) {
        return ESP_ERR_NO_MEM;
    }
    *blob = (content_blob_t){.magic = CONTENT_MAGIC, .version = CONTENT_VERSION, .cfg = *cfg};
    sanitize_content(&blob->cfg);
    kk_feed_profile_t active = profile_from_config(&blob->cfg);
    load_profile(&blob->cfg, &active);

    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    for (int id = 0; id < KK_FEED_PROFILE_COUNT; id++) {
        const kk_feed_profile_t *profile = id == cfg->news_profile ? &active : &s_profiles[id];
        if ((id == KK_FEEDS_EXISTING && !s_have_existing && id != cfg->news_profile) ||
            profile_is_default(id, profile)) {
            continue;
        }
        blob->profiles[blob->profile_count++] = (profile_record_t){.id = id, .sources = *profile};
    }
    size_t size = sizeof(*blob) + sizeof(profile_record_t) * blob->profile_count;
    esp_err_t err = put_blob_guarded("content", blob, size);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    if (err == ESP_OK) {
        s_content = blob->cfg;
        s_profiles[cfg->news_profile] = active;
        s_have_existing |= cfg->news_profile == KK_FEEDS_EXISTING;
    }
    xSemaphoreGiveRecursive(s_mtx);
    free(blob);
    return err;
}

static void migrate_content(const content_v1_t *old)
{
    if (old->magic != CONTENT_MAGIC || old->version != 1) {
        return;
    }
    const size_t preferences_size = offsetof(content_v1_t, ticker_speed) -
                                    offsetof(content_v1_t, keywords) + 1;
    _Static_assert(offsetof(content_v1_t, ticker_speed) - offsetof(content_v1_t, keywords) ==
                   offsetof(kk_content_cfg_t, ticker_speed) - offsetof(kk_content_cfg_t, keywords),
                   "content preference layout changed");
    memcpy((unsigned char *)&s_content + offsetof(kk_content_cfg_t, keywords),
           (const unsigned char *)old + offsetof(content_v1_t, keywords), preferences_size);
    sanitize_content(&s_content);
    s_content.ticker_first_speed = s_content.ticker_speed * 2;

    /* Preserve a saved list as its own profile, including disabled sources. */
    kk_feed_profile_t *profile = &s_profiles[KK_FEEDS_EXISTING];
    profile->count = old->feed_count > 4 ? 4 : old->feed_count;
    for (int i = 0; i < profile->count; i++) {
        memcpy(profile->feeds[i], old->feeds[i], sizeof(profile->feeds[i]));
        profile->feeds[i][KK_FEED_URL_MAX] = '\0';
        profile->enabled[i] = old->feed_enabled[i];
    }
    s_have_existing = true;
    s_content.news_profile = KK_FEEDS_EXISTING;
    load_profile(&s_content, profile);
}

static void load_content(void)
{
    kk_settings_content_defaults(&s_content);
    for (int i = 0; i < KK_FEED_PROFILE_COUNT; i++) {
        s_profiles[i] = default_profile(i);
    }
    int lang = kk_feed_profile_find(s_cfg.lang);
    if (lang < 0 || lang >= KK_FEEDS_EXISTING) {
        lang = KK_FEEDS_EN;
    }
    s_content.news_profile = lang;
    load_profile(&s_content, &s_profiles[lang]);

    size_t size = 0;
    if (nvs_get_blob(s_nvs, "content", NULL, &size) != ESP_OK || size < sizeof(content_v1_t) ||
        size > sizeof(content_blob_t) + sizeof(profile_record_t) * KK_FEED_PROFILE_COUNT) {
        return;
    }
    void *data = malloc(size);
    if (!data) {
        return;
    }
    if (nvs_get_blob(s_nvs, "content", data, &size) == ESP_OK) {
        if (size == sizeof(content_v1_t)) {
            migrate_content(data);
        } else if (size >= sizeof(content_blob_t)) {
            const content_blob_t *blob = data;
            if (blob->magic == CONTENT_MAGIC && blob->version == CONTENT_VERSION &&
                blob->profile_count <= KK_FEED_PROFILE_COUNT &&
                size == sizeof(*blob) + sizeof(profile_record_t) * blob->profile_count &&
                blob->cfg.news_profile < KK_FEED_PROFILE_COUNT) {
                s_content = blob->cfg;
                sanitize_content(&s_content);
                for (int i = 0; i < blob->profile_count; i++) {
                    const profile_record_t *record = &blob->profiles[i];
                    if (record->id < KK_FEED_PROFILE_COUNT && record->sources.count <= KK_FEEDS_MAX) {
                        s_profiles[record->id] = record->sources;
                        for (int j = 0; j < KK_FEEDS_MAX; j++) {
                            s_profiles[record->id].feeds[j][KK_FEED_URL_MAX] = '\0';
                        }
                        s_have_existing |= record->id == KK_FEEDS_EXISTING;
                    }
                }
                load_profile(&s_content, &s_profiles[s_content.news_profile]);
            }
        }
    }
    free(data);
}

static void set_defaults(kk_settings_t *c)
{
    memset(c, 0, sizeof(*c));
    strlcpy(c->device_name, "Kukushka", sizeof(c->device_name));
    strlcpy(c->lang, "en", sizeof(c->lang));
    strlcpy(c->tz, "UTC", sizeof(c->tz));
    c->brightness = 40;
    c->theme = KK_THEME_CRIMSON;
    c->clock_format = 24;
    c->clock_font = 3;
    c->show_seconds = false;
    c->show_date = true;
    c->chime_enabled = true;
    c->chime_volume = 45;
    /* A running setup AP keeps the radio awake (no modem sleep in APSTA
     * mode). It closes 2 minutes after the clock joins home Wi-Fi and comes
     * back on its own whenever that link is lost. */
    c->ap_always = false;
    c->setup_done = false;
    c->tg_bg = 0x1E9BD7;
    c->tg_fg = 0xFFFFFF;
    c->tg_sound = true;
    c->tg_melody = 0;
    c->tg_volume = 60;
    c->tg_passes = 1;
    c->tg_speed_pct = 100;
    c->tg_text_px = KK_TG_TEXT_LARGE;
    c->tg_quiet_start = 0;
    c->tg_quiet_end = 0;
}

static void make_ap_password(char *out, size_t len)
{
    static const char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    if (len < 9) {
        if (len > 0) {
            out[0] = '\0';
        }
        return;
    }
    for (size_t i = 0; i < 8; i++) {
        out[i] = alphabet[esp_random() % (sizeof(alphabet) - 1)];
    }
    out[8] = '\0';
}

static esp_err_t get_str(const char *key, char *buf, size_t size, const char *def)
{
    size_t need = size;
    esp_err_t err = nvs_get_str(s_nvs, key, buf, &need);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        strlcpy(buf, def, size);
        return ESP_OK;
    }
    if (err != ESP_OK) {
        strlcpy(buf, def, size);
    }
    return ESP_OK;
}

static esp_err_t get_u8(const char *key, uint8_t *value, uint8_t def)
{
    esp_err_t err = nvs_get_u8(s_nvs, key, value);
    if (err != ESP_OK) {
        *value = def;
    }
    return ESP_OK;
}

static esp_err_t get_u32(const char *key, uint32_t *value, uint32_t def)
{
    esp_err_t err = nvs_get_u32(s_nvs, key, value);
    if (err != ESP_OK) {
        *value = def;
    }
    return ESP_OK;
}

esp_err_t kk_settings_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }
    s_mtx = xSemaphoreCreateRecursiveMutex();
    if (!s_mtx) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        /* Last-resort recovery only: the NVS storage cannot start without a free
         * page and no namespace can be erased before init. Cache writes are
         * guarded now, so this path is only for devices that already filled the
         * old 16 KB partition. Never ESP_ERROR_CHECK(): a failed erase has to
         * return an error instead of aborting the firmware. */
        ESP_LOGE(TAG, "NVS needs a full erase (%s), stored settings will be reset",
                 esp_err_to_name(err));
        esp_err_t erase_err = nvs_flash_erase();
        if (erase_err != ESP_OK) {
            ESP_LOGE(TAG, "nvs_flash_erase: %s", esp_err_to_name(erase_err));
            return erase_err;
        }
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        return err;
    }

    err = nvs_open(NVS_NS, NVS_READWRITE, &s_nvs);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open: %s", esp_err_to_name(err));
        return err;
    }

    set_defaults(&s_cfg);
    get_str("dev_name", s_cfg.device_name, sizeof(s_cfg.device_name), s_cfg.device_name);
    get_str("lang", s_cfg.lang, sizeof(s_cfg.lang), s_cfg.lang);
    get_str("tz", s_cfg.tz, sizeof(s_cfg.tz), s_cfg.tz);
    get_u8("bright", &s_cfg.brightness, s_cfg.brightness);
    get_u8("theme", &s_cfg.theme, s_cfg.theme);
    get_u8("clk_fmt", &s_cfg.clock_format, s_cfg.clock_format);
    get_u8("clk_font", &s_cfg.clock_font, s_cfg.clock_font);
    uint8_t b = s_cfg.show_seconds;
    get_u8("show_sec", &b, b);
    s_cfg.show_seconds = b != 0;
    b = s_cfg.show_date;
    get_u8("show_date", &b, b);
    s_cfg.show_date = b != 0;
    b = s_cfg.chime_enabled;
    get_u8("chime_on", &b, b);
    s_cfg.chime_enabled = b != 0;
    get_u8("chime_vol", &s_cfg.chime_volume, s_cfg.chime_volume);
    b = s_cfg.ap_always;
    get_u8("ap_always", &b, b);
    s_cfg.ap_always = b != 0;
    b = s_cfg.setup_done;
    get_u8("setup_done", &b, b);
    s_cfg.setup_done = b != 0;

    get_str("admin_pass", s_cfg.admin_pass, sizeof(s_cfg.admin_pass), "");
    get_str("wifi_ssid", s_cfg.wifi_ssid, sizeof(s_cfg.wifi_ssid), "");
    get_str("wifi_pass", s_cfg.wifi_pass, sizeof(s_cfg.wifi_pass), "");
    get_str("ap_pass", s_cfg.ap_pass, sizeof(s_cfg.ap_pass), "");
    get_str("tg_token", s_cfg.tg_token, sizeof(s_cfg.tg_token), "");
    get_str("tg_allow", s_cfg.tg_allow, sizeof(s_cfg.tg_allow), "");
    b = s_cfg.tg_enabled;
    get_u8("tg_on", &b, b);
    s_cfg.tg_enabled = b != 0;
    get_u32("tg_bg", &s_cfg.tg_bg, s_cfg.tg_bg);
    get_u32("tg_fg", &s_cfg.tg_fg, s_cfg.tg_fg);
    b = s_cfg.tg_sound;
    get_u8("tg_snd", &b, b);
    s_cfg.tg_sound = b != 0;
    get_u8("tg_mel", &s_cfg.tg_melody, s_cfg.tg_melody);
    get_u8("tg_vol", &s_cfg.tg_volume, s_cfg.tg_volume);
    uint32_t playback = ((uint32_t)s_cfg.tg_speed_pct << 8) | s_cfg.tg_passes;
    get_u32("tg_play", &playback, playback);
    uint8_t passes = playback & 0xff;
    uint32_t speed_pct = playback >> 8;
    if (passes >= KK_TG_PASSES_MIN && passes <= KK_TG_PASSES_MAX &&
        speed_pct >= KK_TG_SPEED_MIN && speed_pct <= KK_TG_SPEED_MAX) {
        s_cfg.tg_passes = passes;
        s_cfg.tg_speed_pct = (uint8_t)speed_pct;
    }
    get_u8("tg_text_px", &s_cfg.tg_text_px, s_cfg.tg_text_px);
    if (!kk_settings_telegram_text_size_valid(s_cfg.tg_text_px)) {
        s_cfg.tg_text_px = KK_TG_TEXT_LARGE;
    }
    get_u8("tg_qs", &s_cfg.tg_quiet_start, s_cfg.tg_quiet_start);
    get_u8("tg_qe", &s_cfg.tg_quiet_end, s_cfg.tg_quiet_end);

    if (strlen(s_cfg.ap_pass) < 8) {
        make_ap_password(s_cfg.ap_pass, sizeof(s_cfg.ap_pass));
        esp_err_t ap_err = put_str_guarded("ap_pass", s_cfg.ap_pass);
        if (ap_err == ESP_OK) {
            ap_err = commit_guarded();
        }
        if (ap_err == ESP_OK) {
            ESP_LOGI(TAG, "generated AP password");
        } else {
            ESP_LOGE(TAG, "AP password not persisted: %s", esp_err_to_name(ap_err));
        }
    }

    if (s_cfg.brightness > 100) {
        s_cfg.brightness = 100;
    }
    if (s_cfg.theme >= KK_THEME_COUNT) {
        s_cfg.theme = KK_THEME_CRIMSON;
    }
    if (s_cfg.chime_volume > 100) {
        s_cfg.chime_volume = 100;
    }
    if (s_cfg.clock_format != 12) {
        s_cfg.clock_format = 24;
    }
    if (s_cfg.clock_font > 3) {
        s_cfg.clock_font = 0;
    }
    load_content();
    ESP_LOGI(TAG, "news profile: %s, %u source slots", kk_feed_profile_code(s_content.news_profile),
             (unsigned)s_content.feed_count);

    if (kk_i18n_find(s_cfg.lang) < 0) {
        strlcpy(s_cfg.lang, "en", sizeof(s_cfg.lang));
    }
    if (!kk_clock_tz_find(s_cfg.tz)) {
        strlcpy(s_cfg.tz, "UTC", sizeof(s_cfg.tz));
    }

    /* First boot: no admin password yet -> generate and persist the secret the
     * web/Telegram auth layer needs. Failure is not fatal for the device. */
    if (kk_settings_ensure_admin_secret() != ESP_OK) {
        ESP_LOGW(TAG, "admin secret is not persisted yet");
    }

    s_ready = true;
    ESP_LOGI(TAG, "loaded: name='%s' lang=%s tz=%s bright=%u theme=%s",
             s_cfg.device_name, s_cfg.lang, s_cfg.tz, s_cfg.brightness,
             THEME_NAMES[s_cfg.theme]);
    return ESP_OK;
}

const kk_settings_t *kk_settings_get(void)
{
    return &s_cfg;
}

void kk_settings_copy(kk_settings_t *out)
{
    if (!out) {
        return;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    *out = s_cfg;
    xSemaphoreGiveRecursive(s_mtx);
}

esp_err_t kk_settings_set_lang(const char *code)
{
    if (!code || kk_i18n_find(code) < 0) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    esp_err_t err = put_str_guarded("lang", code);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    if (err == ESP_OK) {
        strlcpy(s_cfg.lang, code, sizeof(s_cfg.lang));
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_device_name(const char *name)
{
    if (!name) {
        return ESP_ERR_INVALID_ARG;
    }
    size_t len = strlen(name);
    if (len == 0 || len > KK_DEVICE_NAME_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    strlcpy(s_cfg.device_name, name, sizeof(s_cfg.device_name));
    esp_err_t err = put_str_guarded("dev_name", s_cfg.device_name);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_tz(const char *tz)
{
    if (!tz || !kk_clock_tz_find(tz)) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    strlcpy(s_cfg.tz, tz, sizeof(s_cfg.tz));
    esp_err_t err = put_str_guarded("tz", s_cfg.tz);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_brightness(uint8_t pct)
{
    if (pct > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.brightness = pct;
    esp_err_t err = put_u8_guarded("bright", pct);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_theme(uint8_t theme)
{
    if (theme >= KK_THEME_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    esp_err_t err = put_u8_guarded("theme", theme);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    if (err == ESP_OK) {
        s_cfg.theme = theme;
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_theme_name(const char *name)
{
    int theme = kk_settings_theme_from_name(name);
    if (theme < 0) {
        return ESP_ERR_INVALID_ARG;
    }
    return kk_settings_set_theme((uint8_t)theme);
}

esp_err_t kk_settings_set_clock_format(uint8_t fmt)
{
    if (fmt != 12 && fmt != 24) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.clock_format = fmt;
    esp_err_t err = put_u8_guarded("clk_fmt", fmt);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_clock_font(uint8_t font)
{
    if (font > 3) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.clock_font = font;
    esp_err_t err = put_u8_guarded("clk_font", font);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_show_seconds(bool on)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.show_seconds = on;
    esp_err_t err = put_u8_guarded("show_sec", on ? 1 : 0);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_show_date(bool on)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.show_date = on;
    esp_err_t err = put_u8_guarded("show_date", on ? 1 : 0);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_chime_enabled(bool on)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.chime_enabled = on;
    esp_err_t err = put_u8_guarded("chime_on", on ? 1 : 0);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_chime_volume(uint8_t pct)
{
    if (pct > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.chime_volume = pct;
    esp_err_t err = put_u8_guarded("chime_vol", pct);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_ap_always(bool on)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.ap_always = on;
    esp_err_t err = put_u8_guarded("ap_always", on ? 1 : 0);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

bool kk_settings_wifi_configured(void)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    bool configured = s_cfg.wifi_ssid[0] != '\0';
    xSemaphoreGiveRecursive(s_mtx);
    return configured;
}

bool kk_settings_ap_always(void)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    bool always = s_cfg.ap_always;
    xSemaphoreGiveRecursive(s_mtx);
    return always;
}

esp_err_t kk_settings_set_telegram_token(const char *token)
{
    if (!token) {
        return ESP_ERR_INVALID_ARG;
    }
    size_t len = strlen(token);
    if (len > KK_TG_TOKEN_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    strlcpy(s_cfg.tg_token, token, sizeof(s_cfg.tg_token));
    esp_err_t err = put_str_guarded("tg_token", s_cfg.tg_token);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_telegram_allow(const char *allow)
{
    if (!allow || strlen(allow) > KK_TG_ALLOW_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    strlcpy(s_cfg.tg_allow, allow, sizeof(s_cfg.tg_allow));
    esp_err_t err = put_str_guarded("tg_allow", s_cfg.tg_allow);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_telegram_enabled(bool on)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.tg_enabled = on;
    esp_err_t err = put_u8_guarded("tg_on", on ? 1 : 0);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_telegram_style(uint32_t bg, uint32_t fg)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.tg_bg = bg & 0xFFFFFF;
    s_cfg.tg_fg = fg & 0xFFFFFF;
    esp_err_t err = put_u32_guarded("tg_bg", s_cfg.tg_bg);
    esp_err_t fg_err = put_u32_guarded("tg_fg", s_cfg.tg_fg);
    if (err == ESP_OK) {
        err = fg_err;
    }
    /* Flush what did fit even on a partial failure, like the old code did. */
    esp_err_t commit_err = commit_guarded();
    if (err == ESP_OK) {
        err = commit_err;
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_telegram_sound(bool on, uint8_t melody, uint8_t volume)
{
    if (melody > 2 || volume > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.tg_sound = on;
    s_cfg.tg_melody = melody;
    s_cfg.tg_volume = volume;
    esp_err_t err = put_u8_guarded("tg_snd", on ? 1 : 0);
    esp_err_t mel_err = put_u8_guarded("tg_mel", melody);
    esp_err_t vol_err = put_u8_guarded("tg_vol", volume);
    if (err == ESP_OK) {
        err = mel_err;
    }
    if (err == ESP_OK) {
        err = vol_err;
    }
    /* Flush what did fit even on a partial failure, like the old code did. */
    esp_err_t commit_err = commit_guarded();
    if (err == ESP_OK) {
        err = commit_err;
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

bool kk_settings_telegram_text_size_valid(int text_px)
{
    return text_px == KK_TG_TEXT_SMALL || text_px == KK_TG_TEXT_MEDIUM ||
           text_px == KK_TG_TEXT_LARGE || text_px == KK_TG_TEXT_XL;
}

esp_err_t kk_settings_set_telegram_text_size(uint8_t text_px)
{
    if (!kk_settings_telegram_text_size_valid(text_px)) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    esp_err_t err = ESP_OK;
    if (s_cfg.tg_text_px != text_px) {
        err = put_u8_guarded("tg_text_px", text_px);
        if (err == ESP_OK) {
            err = commit_guarded();
        }
        if (err == ESP_OK) {
            s_cfg.tg_text_px = text_px;
        }
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_telegram_playback(uint8_t passes, uint8_t speed_pct)
{
    if (passes < KK_TG_PASSES_MIN || passes > KK_TG_PASSES_MAX ||
        speed_pct < KK_TG_SPEED_MIN || speed_pct > KK_TG_SPEED_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    esp_err_t err = ESP_OK;
    if (s_cfg.tg_passes != passes || s_cfg.tg_speed_pct != speed_pct) {
        /* Keep the two playback fields in a single NVS value. */
        err = put_u32_guarded("tg_play", ((uint32_t)speed_pct << 8) | passes);
        if (err == ESP_OK) {
            err = commit_guarded();
        }
        if (err == ESP_OK) {
            s_cfg.tg_passes = passes;
            s_cfg.tg_speed_pct = speed_pct;
        }
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_telegram_quiet(uint8_t start_hour, uint8_t end_hour)
{
    if (start_hour > 23 || end_hour > 23) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.tg_quiet_start = start_hour;
    s_cfg.tg_quiet_end = end_hour;
    esp_err_t err = put_u8_guarded("tg_qs", start_hour);
    esp_err_t end_err = put_u8_guarded("tg_qe", end_hour);
    if (err == ESP_OK) {
        err = end_err;
    }
    /* Flush what did fit even on a partial failure, like the old code did. */
    esp_err_t commit_err = commit_guarded();
    if (err == ESP_OK) {
        err = commit_err;
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_setup_done(bool on)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    esp_err_t err = put_u8_guarded("setup_done", on ? 1 : 0);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    if (err == ESP_OK) {
        s_cfg.setup_done = on;
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_wifi(const char *ssid, const char *password)
{
    if (!ssid) {
        return ESP_ERR_INVALID_ARG;
    }
    if (strlen(ssid) == 0 || strlen(ssid) > KK_SSID_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    if (password && strlen(password) > KK_PASS_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    strlcpy(s_cfg.wifi_ssid, ssid, sizeof(s_cfg.wifi_ssid));
    strlcpy(s_cfg.wifi_pass, password ? password : "", sizeof(s_cfg.wifi_pass));
    esp_err_t err = put_str_guarded("wifi_ssid", s_cfg.wifi_ssid);
    esp_err_t pass_err = put_str_guarded("wifi_pass", s_cfg.wifi_pass);
    if (err == ESP_OK) {
        err = pass_err;
    }
    /* Flush what did fit even on a partial failure, like the old code did. */
    esp_err_t commit_err = commit_guarded();
    if (err == ESP_OK) {
        err = commit_err;
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_clear_wifi(void)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    s_cfg.wifi_ssid[0] = '\0';
    s_cfg.wifi_pass[0] = '\0';
    esp_err_t err = erase_key_guarded("wifi_ssid");
    esp_err_t pass_err = erase_key_guarded("wifi_pass");
    if (err == ESP_OK) {
        err = pass_err;
    }
    /* Flush what did fit even on a partial failure, like the old code did. */
    esp_err_t commit_err = commit_guarded();
    if (err == ESP_OK) {
        err = commit_err;
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_set_admin_pass(const char *password)
{
    if (!password || strlen(password) > KK_ADMIN_PASS_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    strlcpy(s_cfg.admin_pass, password, sizeof(s_cfg.admin_pass));
    esp_err_t err = put_str_guarded("admin_pass", s_cfg.admin_pass);
    if (err == ESP_OK) {
        err = commit_guarded();
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

esp_err_t kk_settings_ensure_admin_secret(void)
{
    if (!s_mtx) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    esp_err_t err = ESP_OK;
    if (s_cfg.admin_pass[0] == '\0') {
        make_ap_password(s_cfg.admin_pass, sizeof(s_cfg.admin_pass));
        err = put_str_guarded("admin_pass", s_cfg.admin_pass);
        if (err == ESP_OK) {
            err = commit_guarded();
        }
        if (err == ESP_OK) {
            /* Never log the secret itself. */
            ESP_LOGI(TAG, "generated admin password");
        } else {
            /* Keep the in-RAM value (visible through kk_settings_copy) so the
             * web/Telegram layer can still show it; it is regenerated on the
             * next boot if it never reaches NVS. */
            ESP_LOGE(TAG, "admin password not persisted: %s", esp_err_to_name(err));
        }
    }
    xSemaphoreGiveRecursive(s_mtx);
    return err;
}

const char *kk_settings_theme_name(int theme)
{
    if (theme < 0 || theme >= KK_THEME_COUNT) {
        return THEME_NAMES[0];
    }
    return THEME_NAMES[theme];
}

int kk_settings_theme_from_name(const char *name)
{
    if (!name) {
        return -1;
    }
    for (int i = 0; i < KK_THEME_COUNT; i++) {
        if (strcmp(name, THEME_NAMES[i]) == 0) {
            return i;
        }
    }
    return -1;
}

esp_err_t kk_settings_factory_reset(void)
{
    if (s_mtx) {
        xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    }
    esp_err_t err = nvs_flash_erase();
    if (s_mtx) {
        xSemaphoreGiveRecursive(s_mtx);
    }
    return err;
}
