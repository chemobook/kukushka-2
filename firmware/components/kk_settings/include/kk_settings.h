/* Kukushka 2.0 - persistent settings (NVS) */
#ifndef KK_SETTINGS_H
#define KK_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KK_DEVICE_NAME_MAX 32
#define KK_LANG_MAX 12
#define KK_TZ_MAX 40
#define KK_SSID_MAX 32
#define KK_PASS_MAX 64
#define KK_AP_PASS_MAX 16
#define KK_ADMIN_PASS_MAX 16
#define KK_TG_TOKEN_MAX 64
#define KK_TG_ALLOW_MAX 256
#define KK_TG_PASSES_MIN 1
#define KK_TG_PASSES_MAX 5
#define KK_TG_SPEED_MIN 50
#define KK_TG_SPEED_MAX 200
#define KK_TG_TEXT_SMALL 23
#define KK_TG_TEXT_MEDIUM 36
#define KK_TG_TEXT_LARGE 48
#define KK_TG_TEXT_XL 64

/* NVS entries reserved for settings writes. The content cache (namespace
 * "kk_cache") is best-effort, reconstructible data and must never take the tiny
 * NVS partition down to the point where a settings commit fails. kk_content
 * checks this reserve with nvs_get_stats() before every cache write, and
 * kk_settings drops the cache when a settings write still reports
 * ESP_ERR_NVS_NOT_ENOUGH_SPACE. 64 entries = 2 KB; the largest settings write
 * (the content config blob) occupies 37 entries, so 64 keeps a safety margin
 * and still lets the cache run on the existing 16 KB partition. */
#define KK_SETTINGS_NVS_RESERVE_ENTRIES 64u

typedef enum {
    KK_THEME_CRIMSON = 0,
    KK_THEME_AMBER,
    KK_THEME_MATRIX,
    KK_THEME_ICE,
    KK_THEME_RED_LED,
    KK_THEME_MONO,
    KK_THEME_COUNT
} kk_theme_t;

typedef struct {
    char device_name[KK_DEVICE_NAME_MAX + 1];
    char lang[KK_LANG_MAX + 1];
    char tz[KK_TZ_MAX + 1];

    uint8_t brightness;   /* 0..100 */
    uint8_t theme;        /* kk_theme_t */
    uint8_t clock_format; /* 12 or 24 */
    uint8_t clock_font;   /* 0 PT Sans Narrow, 1 PT Sans, 2 Roboto Condensed */

    bool show_seconds;
    bool show_date;
    bool chime_enabled;
    uint8_t chime_volume; /* 0..100, sample gain for the hourly signal */
    bool ap_always;
    bool setup_done;

    char admin_pass[KK_ADMIN_PASS_MAX + 1];
    /* Telegram bot: token from BotFather, optional allowlist of @usernames or
     * numeric chat ids. An empty allowlist ignores every message. */
    char tg_token[KK_TG_TOKEN_MAX + 1];
    char tg_allow[KK_TG_ALLOW_MAX + 1];
    bool tg_enabled;
    /* Telegram message playback style and notification sound. */
    uint32_t tg_bg;     /* 0xRRGGBB */
    uint32_t tg_fg;     /* 0xRRGGBB */
    bool tg_sound;
    uint8_t tg_melody;  /* 0 telegram, 1 gentle, 2 ping */
    uint8_t tg_volume;  /* 0..100 */
    uint8_t tg_passes;  /* total passes per message */
    uint8_t tg_speed_pct; /* relative to the standard fast scroll */
    uint8_t tg_text_px;
    uint8_t tg_quiet_start; /* hour 0..23, equal to end = disabled */
    uint8_t tg_quiet_end;
    char wifi_ssid[KK_SSID_MAX + 1];
    char wifi_pass[KK_PASS_MAX + 1];
    char ap_pass[KK_AP_PASS_MAX + 1];
} kk_settings_t;

#define KK_FEEDS_MAX 5
#define KK_FEED_URL_MAX 190

typedef enum {
    KK_FEEDS_EN,
    KK_FEEDS_RU,
    KK_FEEDS_ZH,
    KK_FEEDS_DE,
    KK_FEEDS_FIL,
    KK_FEEDS_EXISTING,
    KK_FEED_PROFILE_COUNT
} kk_feed_profile_id_t;

typedef struct {
    char feeds[KK_FEEDS_MAX][KK_FEED_URL_MAX + 1];
    bool enabled[KK_FEEDS_MAX];
    uint8_t count;
} kk_feed_profile_t;

typedef struct {
    const char *name;
    const char *url;
} kk_feed_preset_t;

const char *kk_feed_profile_code(int profile);
const char *kk_feed_profile_label(int profile);
int kk_feed_profile_find(const char *code);
const kk_feed_preset_t *kk_feed_presets(int profile);
bool kk_settings_feed_profile_copy(int profile, kk_feed_profile_t *out);

/* Content services configuration (news, weather, currencies, ticker).
 * Stored as one NVS blob so it can be read atomically by the content task. */
typedef struct {
    char feeds[KK_FEEDS_MAX][KK_FEED_URL_MAX + 1];
    bool feed_enabled[KK_FEEDS_MAX];
    uint8_t feed_count;
    char keywords[97];
    char stopwords[97];
    uint16_t news_interval_min;

    char wx_city[33];
    char wx_lat[16];
    char wx_lon[16];
    uint8_t wx_units; /* 0 = metric, 1 = imperial (display only) */
    uint16_t wx_interval_min;

    char fx_base[4];
    char fx_pairs[64]; /* comma separated quote codes, e.g. "EUR,CNY,GEL" */
    uint16_t fx_interval_min;

    bool ticker_enabled;
    uint8_t ticker_speed;       /* subsequent passes, 10..120 px/s */
    uint8_t ticker_first_speed; /* first pass, 10..240 px/s */
    uint8_t ticker_passes;      /* total passes, 1..5 */
    uint8_t ticker_gap_s;       /* between headlines, 0..60 s */
    uint8_t news_profile;
} kk_content_cfg_t;

esp_err_t kk_settings_init(void);

/* Unsafe for concurrent mutation: prefer kk_settings_copy() from other tasks. */
const kk_settings_t *kk_settings_get(void);
void kk_settings_copy(kk_settings_t *out);

esp_err_t kk_settings_set_lang(const char *code);
esp_err_t kk_settings_set_device_name(const char *name);
esp_err_t kk_settings_set_tz(const char *tz);
esp_err_t kk_settings_set_brightness(uint8_t pct);
esp_err_t kk_settings_set_theme(uint8_t theme);
esp_err_t kk_settings_set_theme_name(const char *name);
esp_err_t kk_settings_set_clock_format(uint8_t fmt);
esp_err_t kk_settings_set_clock_font(uint8_t font);
esp_err_t kk_settings_set_show_seconds(bool on);
esp_err_t kk_settings_set_show_date(bool on);
esp_err_t kk_settings_set_chime_enabled(bool on);
esp_err_t kk_settings_set_chime_volume(uint8_t pct);
esp_err_t kk_settings_set_ap_always(bool on);
esp_err_t kk_settings_set_setup_done(bool on);
esp_err_t kk_settings_set_wifi(const char *ssid, const char *password);
esp_err_t kk_settings_clear_wifi(void);
esp_err_t kk_settings_set_admin_pass(const char *password);

/* First-boot admin secret: when the stored admin password is empty, generates a
 * random 8-character password (same alphabet as the AP password), persists it
 * under "admin_pass" in "kk_cfg" and exposes it through
 * kk_settings_copy()/kk_settings_get()->admin_pass. Idempotent (a second call
 * keeps the existing password) and safe to call from any task. Returns ESP_OK
 * when a secret is present. */
esp_err_t kk_settings_ensure_admin_secret(void);

/* Small, lock-protected reads for hot paths (event handlers) that must not
 * put a full kk_settings_t on a tiny stack. */
bool kk_settings_wifi_configured(void);
bool kk_settings_ap_always(void);
esp_err_t kk_settings_set_telegram_token(const char *token);
esp_err_t kk_settings_set_telegram_allow(const char *allow);
esp_err_t kk_settings_set_telegram_enabled(bool on);
esp_err_t kk_settings_set_telegram_style(uint32_t bg, uint32_t fg);
esp_err_t kk_settings_set_telegram_sound(bool on, uint8_t melody, uint8_t volume);
bool kk_settings_telegram_text_size_valid(int text_px);
esp_err_t kk_settings_set_telegram_text_size(uint8_t text_px);
esp_err_t kk_settings_set_telegram_playback(uint8_t passes, uint8_t speed_pct);
esp_err_t kk_settings_set_telegram_quiet(uint8_t start_hour, uint8_t end_hour);

const char *kk_settings_theme_name(int theme);
int kk_settings_theme_from_name(const char *name);

/* Content configuration: copy, defaults and atomic save. */
void kk_settings_content_defaults(kk_content_cfg_t *out);
void kk_settings_content_copy(kk_content_cfg_t *out);
esp_err_t kk_settings_content_save(const kk_content_cfg_t *cfg);

/* Wipes NVS. Caller must reboot. */
esp_err_t kk_settings_factory_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* KK_SETTINGS_H */
