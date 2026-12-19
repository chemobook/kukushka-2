/* Kukushka 2.0 - screen manager: boot, clock+ticker, alarms, weather,
 * currencies, setup and the ring overlay. */
#include "kk_ui.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "lvgl.h"

#include "kk_alarm.h"
#include "kk_alarm_logic.h"
#include "kk_board.h"
#include "kk_clock.h"
#include "kk_content.h"
#include "kk_display.h"
#include "kk_fonts.h"
#include "kk_i18n.h"
#include "kk_net.h"
#include "kk_settings.h"
#include "kk_version.h"
#include "kk_tg_icon.h"
#include "kk_weather_code.h"

static const char *TAG = "kk_ui";

#define W 240
#define H 135
#define INSET 12
#define STATUS_H 23
#define TICKER_H 30
#define TG_BAND_H (H - STATUS_H - TICKER_H)
#define TG_BAND_INSET 1
#define TICKER_SIDE_MARGIN 8
#define TICKER_VERTICAL_MARGIN 2
#define TICKER_VIEW_W (W - 2 * TICKER_SIDE_MARGIN)
#define TICKER_VIEW_H (TICKER_H - 2 * TICKER_VERTICAL_MARGIN)
#define TICKER_FRAME_MS 30
#define TICKER_TEXT_MAX (KK_RSS_TITLE_MAX + 1)
/* Longest frame gap that still advances the text. Busy rendering (web preview,
 * content refresh) can push a frame past 40 ms; clamping that low made the
 * marquee run visibly slower than the configured speed. Only a real stall
 * (screen rebuild, LVGL pause) is allowed to drop time. */
#define TICKER_MAX_ELAPSED_US 250000
/* One pixel of ink may be trimmed off a descender tail before the line drops
 * to the 23 px face: Cyrillic 'б' (29 px ascent) plus a 8 px descender needs
 * 37 px and appears in almost every Russian headline. */
#define TICKER_INK_SLACK 1
#define TG_BLUE 0x1E9BD7
#define TG_ICON_BLUE 0x2AABEE
#define TG_TEXT 0xFFE45C
#define TG_MANUAL_MS 30000
#define MENU_IDLE_MS 60000u
/* Battery saver: on battery power the screen goes dark after this long without
 * a button press. Any button, an alarm, a Telegram message, a settings save
 * or plugging in USB wakes it. On USB power the screen stays on. */
#define SCREEN_OFF_MS 60000u
#define POWER_SAMPLE_MS 5000u
#define TG_STORE 10
#define TG_SENDER_MAX 33
#define TG_TEXT_MAX 256
#define ALARM_ROWS 2
#define FX_DIVIDER_X 74
#define FX_VALUE_X 82
#define FX_VALUE_W (W - FX_VALUE_X - INSET)

typedef struct {
    lv_color_t accent;
    lv_color_t bg;
    lv_color_t text;
    lv_color_t digits;
    lv_color_t muted;
    lv_color_t line;
    lv_color_t panel;
} palette_t;

static palette_t s_pal;
static bool s_light_theme;
static atomic_bool s_refresh_pending;
static bool s_dark;
static bool s_on_battery;
static uint32_t s_last_input;
static uint32_t s_power_sample;
static bool s_power_sampled;
/* A long press that woke the screen must not go on to fire its 3 s action. */
static bool s_swallow_hold[KK_BTN_COUNT];
static kk_ui_screen_t s_screen = KK_UI_CLOCK;
static uint32_t s_menu_activity;

/* boot */
static lv_obj_t *s_scr_boot, *s_boot_brand, *s_boot_gen, *s_boot_line, *s_boot_version, *s_boot_build;

/* clock */
static lv_obj_t *s_scr_clock, *s_clock_brand, *s_clock_net, *s_clock_bell, *s_clock_time, *s_clock_ampm,
    *s_clock_date;
static lv_obj_t *s_clock_battery, *s_clock_battery_tip, *s_clock_battery_text;
static lv_obj_t *s_clock_tg, *s_clock_rule;
static uint32_t s_battery_sample;
static bool s_battery_sampled;
static bool s_battery_charging;
static lv_obj_t *s_ticker, *s_ticker_label, *s_ticker_line;
static char s_ticker_text[TICKER_TEXT_MAX];
static lv_timer_t *s_marquee_timer;
static int s_ticker_x;
static int s_ticker_width;
static int s_ticker_acc;
static uint8_t s_ticker_speed, s_ticker_first_speed, s_ticker_passes, s_ticker_gap_s;
static uint8_t s_ticker_completed;
static int64_t s_ticker_next_us;
static int64_t s_ticker_last_frame_us;
static uint32_t s_ticker_revision;

static bool s_ticker_on;
static bool s_tg_connected;

/* alarms */
static lv_obj_t *s_scr_alarms, *s_alarm_title, *s_alarm_hint, *s_alarm_empty;
static lv_obj_t *s_alarm_rule;
static lv_obj_t *s_alarm_rows[ALARM_ROWS], *s_alarm_time[ALARM_ROWS], *s_alarm_sub[ALARM_ROWS], *s_alarm_bar[ALARM_ROWS];

/* weather */
static lv_obj_t *s_scr_weather, *s_wx_title, *s_wx_city, *s_wx_temp, *s_wx_cond, *s_wx_unit, *s_wx_empty, *s_wx_icon, *s_wx_drop;
static lv_obj_t *s_wx_rule, *s_wx_forecast_rule;
static int s_wx_kind;
static lv_obj_t *s_wx_stats[2], *s_wx_day_name[3], *s_wx_day_temp[3];

/* currencies */
static lv_obj_t *s_scr_fx, *s_fx_base, *s_fx_quote, *s_fx_rate, *s_fx_change;
static lv_obj_t *s_fx_updated, *s_fx_page, *s_fx_empty;
static lv_obj_t *s_fx_rule, *s_fx_divider;
static unsigned s_fx_index;

/* setup */
static lv_obj_t *s_scr_setup, *s_setup_title, *s_setup_counter, *s_setup_next, *s_setup_rule;
static lv_obj_t *s_setup_heading, *s_setup_primary, *s_setup_secondary_cap, *s_setup_secondary;
static lv_obj_t *s_setup_ap_ip;
static lv_obj_t *s_setup_qr_tile, *s_setup_qr, *s_setup_code_card, *s_setup_code;
static unsigned s_setup_page;
static char s_setup_qr_payload[122];

/* ring */
static lv_obj_t *s_ring, *s_ring_title, *s_ring_time, *s_ring_label, *s_ring_hint;

/* telegram messages: newest first, played inside the clock screen */
typedef struct {
    char sender[TG_SENDER_MAX];
    char text[TG_TEXT_MAX];
    int64_t epoch;
    bool pending;
} tg_msg_t;

static tg_msg_t *s_tg_msgs;
static volatile int s_tg_count;
static lv_obj_t *s_tg_band, *s_tg_scroll, *s_tg_from, *s_tg_time, *s_tg_edge[2];
static lv_obj_t *s_ticker_view;
static bool s_tg_active;
static bool s_tg_manual;
static uint8_t s_tg_passes, s_tg_completed;
static int s_tg_x, s_tg_width, s_tg_acc, s_tg_speed;
static uint32_t s_tg_until;
static bool s_tg_blink_on;
static void tg_tick(int64_t elapsed_us);
static void tg_stop(void);
static void tg_play_pending(void);
static void update_clock_screen(void);
static void ui_text_sanitize(char *dst, size_t dst_len, const char *src, const lv_font_t *font);

static int s_alarm_sel;
static int s_alarm_scroll;
static bool s_booted;
/* Set only after every screen is built: kk_web/kk_telegram may call the public
 * kk_ui_* API when the display (and therefore LVGL) failed to init. */
static bool s_ui_ready;

typedef struct {
    kk_button_id_t id;
    kk_button_event_t event;
} button_event_t;

static QueueHandle_t s_buttons;
static void handle_button(kk_button_id_t id, kk_button_event_t event);
static void screen_wake(void);

/* --- helpers ------------------------------------------------------------- */

static lv_color_t hex(uint32_t rgb)
{
    return lv_color_hex(rgb);
}

static void theme_load(void)
{
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    static const struct {
        uint32_t bg, panel, digits, text, muted, accent, line;
    } themes[KK_THEME_COUNT] = {
        /* Every theme sits on true black with neutral greys for text, rules
         * and panels; only the digits and the accent carry the theme colour.
         * Tinted backgrounds looked muddy on the IPS panel. */
        [KK_THEME_CRIMSON] = {0x000000, 0x141414, 0xFF6B5B, 0xF2F2F2, 0x8E8E93, 0xFF6B5B, 0x2A2A2A},
        [KK_THEME_AMBER]   = {0x000000, 0x141414, 0xFFB340, 0xF2F2F2, 0x8E8E93, 0xFFB340, 0x2A2A2A},
        [KK_THEME_MATRIX]  = {0x000000, 0x141414, 0x5EE6A0, 0xF2F2F2, 0x8E8E93, 0x5EE6A0, 0x2A2A2A},
        [KK_THEME_ICE]     = {0x000000, 0x141414, 0x7CC8FF, 0xF2F2F2, 0x8E8E93, 0x7CC8FF, 0x2A2A2A},
        [KK_THEME_RED_LED] = {0x000000, 0x141414, 0xFF3B30, 0xF2F2F2, 0x8E8E93, 0xFF3B30, 0x2A2A2A},
        [KK_THEME_MONO]    = {0x000000, 0x141414, 0xF5F5F5, 0xF2F2F2, 0x8E8E93, 0xBDBDBD, 0x2A2A2A},
    };
    unsigned theme = cfg.theme < KK_THEME_COUNT ? cfg.theme : KK_THEME_CRIMSON;
    s_light_theme = false; /* all themes are dark */
    s_pal = (palette_t){
        .bg = hex(themes[theme].bg),
        .panel = hex(themes[theme].panel),
        .digits = hex(themes[theme].digits),
        .text = hex(themes[theme].text),
        .muted = hex(themes[theme].muted),
        .accent = hex(themes[theme].accent),
        .line = hex(themes[theme].line),
    };
}

static lv_obj_t *screen_new(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, s_pal.bg, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(scr, 0, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_radius(scr, 0, 0);
    return scr;
}

static lv_obj_t *label_new(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_text_letter_space(l, 0, 0);
    lv_obj_set_style_pad_all(l, 0, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_label_set_text(l, text ? text : "");
    return l;
}

static lv_obj_t *line_new(lv_obj_t *parent, int x, int y, int w, int h, lv_color_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, color, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_radius(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static lv_obj_t *screen_title(lv_obj_t *screen, kk_str_t key, lv_obj_t **rule)
{
    *rule = line_new(screen, INSET, STATUS_H, W - 2 * INSET, 1, s_pal.line);
    lv_obj_t *title = label_new(screen, kk_fonts_ui12(), s_pal.accent, kk_i18n_get(key));
    lv_obj_set_pos(title, INSET, 6);
    return title;
}

/* Replaces tokens like {time} in a catalog pattern. */
static void fmt_replace(char *out, size_t n, const char *pattern, const char *const *tokens,
                        const char *const *values, int count)
{
    size_t used = 0;
    const char *p = pattern;
    out[0] = '\0';
    while (*p && used + 1 < n) {
        bool matched = false;
        for (int i = 0; i < count; i++) {
            size_t tl = tokens[i] ? strlen(tokens[i]) : 0;
            if (tl && strncmp(p, tokens[i], tl) == 0) {
                used += strlcpy(out + used, values[i] ? values[i] : "", n - used);
                p += tl;
                matched = true;
                break;
            }
        }
        if (!matched) {
            out[used++] = *p++;
            out[used] = '\0';
        }
    }
}

static void fmt1(char *out, size_t n, const char *pattern, const char *token, const char *value)
{
    const char *tokens[] = {token};
    const char *values[] = {value};
    fmt_replace(out, n, pattern, tokens, values, 1);
}

static void format_clock(char *buf, size_t n, int hour, int minute, int fmt, bool seconds, int sec)
{
    struct tm tm = {.tm_hour = hour, .tm_min = minute, .tm_sec = sec};
    kk_clock_format_hm(buf, n, &tm, fmt == 24, seconds);
}

static void format_updated(char *buf, size_t n, time_t updated)
{
    if (updated <= 0) {
        buf[0] = '\0';
        return;
    }
    struct tm tm;
    localtime_r(&updated, &tm);
    snprintf(buf, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

static bool imperial_units(void)
{
    kk_content_cfg_t cfg;
    kk_settings_content_copy(&cfg);
    return cfg.wx_units == 1;
}

static int temp_value(float celsius, bool imperial)
{
    float v = imperial ? celsius * 9.0f / 5.0f + 32.0f : celsius;
    return (int)lroundf(v);
}

static const char *temp_unit(bool imperial)
{
    return kk_i18n_get(imperial ? KK_STR_UNITS_F : KK_STR_UNITS_C);
}

static const char *wind_unit(bool imperial)
{
    return kk_i18n_get(imperial ? KK_STR_UNITS_MPH : KK_STR_UNITS_KMH);
}

static kk_str_t condition_key(int code)
{
    static const kk_str_t keys[8] = {
        KK_STR_WEATHER_CLEAR, KK_STR_WEATHER_PARTLY, KK_STR_WEATHER_CLOUDY, KK_STR_WEATHER_FOG,
        KK_STR_WEATHER_DRIZZLE, KK_STR_WEATHER_RAIN, KK_STR_WEATHER_SNOW, KK_STR_WEATHER_THUNDER,
    };
    return keys[kk_weather_condition(code)];
}

static void alarm_days_text(uint8_t mask, char *buf, size_t n)
{
    if (mask == 0) {
        strlcpy(buf, kk_i18n_get(KK_STR_ALARM_DAYS_ONE_SHOT), n);
        return;
    }
    if ((mask & KK_ALARM_DAYS_ALL) == KK_ALARM_DAYS_ALL) {
        strlcpy(buf, kk_i18n_get(KK_STR_ALARM_DAYS_EVERYDAY), n);
        return;
    }
    if (mask == 0x3E) {
        strlcpy(buf, kk_i18n_get(KK_STR_ALARM_DAYS_WEEKDAYS), n);
        return;
    }
    if (mask == 0x41) {
        strlcpy(buf, kk_i18n_get(KK_STR_ALARM_DAYS_WEEKEND), n);
        return;
    }
    size_t used = 0;
    buf[0] = '\0';
    for (int d = 0; d < 7 && used + 4 < n; d++) {
        if (mask & (1u << d)) {
            if (used) {
                buf[used++] = ' ';
                buf[used] = '\0';
            }
            const char *day = kk_i18n_weekday(d);
            size_t length = strlen(day);
            if (length >= n - used) {
                break;
            }
            memcpy(buf + used, day, length + 1);
            used += length;
        }
    }
}

/* --- boot ---------------------------------------------------------------- */

static void boot_finish_cb(lv_timer_t *timer)
{
    lv_timer_del(timer);
    s_booted = true;
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    kk_ui_show_screen(cfg.setup_done ? KK_UI_CLOCK : KK_UI_SETUP);
}

static void boot_build(void)
{
    s_scr_boot = screen_new();
    const lv_font_t *brand_font = kk_fonts_brand33();
    const char *brand = kk_i18n_get(KK_STR_BOOT_BRAND);

    lv_coord_t w1 = lv_txt_get_width(brand, (uint32_t)strlen(brand), brand_font, 0, LV_TEXT_FLAG_NONE);
    lv_coord_t w2 = lv_txt_get_width(" 2.0", 4, brand_font, 0, LV_TEXT_FLAG_NONE);
    lv_coord_t x = (W - (w1 + w2)) / 2;

    s_boot_brand = label_new(s_scr_boot, brand_font, s_pal.text, brand);
    lv_obj_set_pos(s_boot_brand, x, 26);
    s_boot_gen = label_new(s_scr_boot, brand_font, s_pal.accent, " 2.0");
    lv_obj_set_pos(s_boot_gen, x + w1, 26);

    s_boot_line = lv_obj_create(s_scr_boot);
    lv_obj_set_pos(s_boot_line, x, 66);
    lv_obj_set_size(s_boot_line, w1 + w2, 2);
    lv_obj_set_style_bg_color(s_boot_line, s_pal.accent, 0);
    lv_obj_set_style_bg_opa(s_boot_line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_boot_line, 0, 0);
    lv_obj_set_style_pad_all(s_boot_line, 0, 0);
    lv_obj_set_style_radius(s_boot_line, 0, 0);

    char buf[64];
    fmt1(buf, sizeof(buf), kk_i18n_get(KK_STR_BOOT_FIRMWARE), "{version}", kk_version());
    s_boot_version = label_new(s_scr_boot, kk_fonts_ui12(), s_pal.muted, buf);
    lv_obj_set_width(s_boot_version, W);
    lv_obj_set_style_text_align(s_boot_version, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s_boot_version, 0, 79);

    fmt1(buf, sizeof(buf), kk_i18n_get(KK_STR_BOOT_BUILD), "{date}", kk_build_date());
    s_boot_build = label_new(s_scr_boot, kk_fonts_ui10(), s_pal.muted, buf);
    lv_obj_set_width(s_boot_build, W);
    lv_obj_set_style_text_align(s_boot_build, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s_boot_build, 0, 96);
}

/* --- ticker -------------------------------------------------------------- */

/* Center the ink, not LVGL's line box. A headline with tall accents and
 * deep descenders can exceed one line even when the nominal font size fits. */
static void ticker_ink_bounds(const char *text, const lv_font_t *font, int *ascent, int *descent)
{
    uint32_t offset = 0;
    *ascent = *descent = 0;
    while (text[offset]) {
        uint32_t codepoint = _lv_txt_encoded_next(text, &offset);
        lv_font_glyph_dsc_t glyph;
        if (!lv_font_get_glyph_dsc(font, &glyph, codepoint, 0) || glyph.box_h == 0) {
            continue;
        }
        int top = glyph.box_h + glyph.ofs_y;
        int bottom = -glyph.ofs_y;
        if (top > *ascent) {
            *ascent = top;
        }
        if (bottom > *descent) {
            *descent = bottom;
        }
    }
}

static void ticker_apply(const lv_font_t *font)
{
    int ascent, descent;
    ticker_ink_bounds(s_ticker_text, font, &ascent, &descent);
    /* Cyrillic 'б' (29 px) plus a descender (8 px) already needs 37 px, so
     * trim the descender tail instead of shrinking almost every Russian
     * headline to the 23 px face. */
    if (font == kk_fonts_ticker36() && ascent + descent > TICKER_VIEW_H + TICKER_INK_SLACK) {
        font = kk_fonts_ui23();
        ticker_ink_bounds(s_ticker_text, font, &ascent, &descent);
    }
    int y = (TICKER_VIEW_H + ascent - descent) / 2 - (font->line_height - font->base_line);
    /* Rounding may start the ink one pixel above the view. Shift the line
     * down so accents stay complete and the descender takes the trim. */
    int top = y + (font->line_height - font->base_line) - ascent;
    if (top < 0) {
        y -= top;
    }
    lv_obj_set_style_text_font(s_ticker_label, font, 0);
    lv_obj_set_y(s_ticker_label, y);
    lv_label_set_text(s_ticker_label, s_ticker_text);
    s_ticker_width = lv_txt_get_width(s_ticker_text, (uint32_t)strlen(s_ticker_text),
                                     font, 0, LV_TEXT_FLAG_NONE);
    s_ticker_x = TICKER_VIEW_W;
    s_ticker_acc = 0;
    lv_obj_set_x(s_ticker_label, s_ticker_x);
}

static void marquee_sync(void)
{
    bool visible = s_booted && s_screen == KK_UI_CLOCK && !s_dark;
    bool animate = visible && (s_tg_active ? s_tg_completed < s_tg_passes : s_ticker_on);
    if (animate && s_marquee_timer->paused) {
        s_ticker_last_frame_us = esp_timer_get_time();
        lv_timer_reset(s_marquee_timer);
        lv_timer_resume(s_marquee_timer);
    } else if (!animate) {
        lv_timer_pause(s_marquee_timer);
    }
}

static void ticker_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    int64_t now = esp_timer_get_time();
    int64_t elapsed = now - s_ticker_last_frame_us;
    s_ticker_last_frame_us = now;
    if (kk_alarm_is_ringing(NULL, NULL, 0, NULL)) {
        return;
    }
    if (elapsed > TICKER_MAX_ELAPSED_US) {
        elapsed = TICKER_MAX_ELAPSED_US;
    }
    if (s_tg_active) {
        tg_tick(elapsed);
        return;
    }

    int speed = s_ticker_completed ? s_ticker_speed : s_ticker_first_speed;
    s_ticker_acc += speed * (int)elapsed;
    int step = s_ticker_acc / 1000000;
    s_ticker_acc %= 1000000;
    if (step <= 0) {
        return;
    }
    s_ticker_x -= step;
    if (s_ticker_x + s_ticker_width <= 0) {
        if (++s_ticker_completed >= s_ticker_passes) {
            s_ticker_on = false;
            s_ticker_next_us = now + (int64_t)s_ticker_gap_s * 1000000;
            update_clock_screen();
            return;
        }
        s_ticker_x = TICKER_VIEW_W;
        s_ticker_acc = 0;
    }
    lv_obj_set_x(s_ticker_label, s_ticker_x);
}

static void ticker_update(void)
{
    kk_content_cfg_t cfg;
    kk_settings_content_copy(&cfg);
    uint32_t revision = kk_content_news_revision(&cfg);
    if (!cfg.ticker_enabled || revision != s_ticker_revision) {
        s_ticker_on = false;
        s_ticker_next_us = 0;
    }
    s_ticker_revision = revision;
    s_ticker_speed = cfg.ticker_speed;
    s_ticker_first_speed = cfg.ticker_first_speed;
    s_ticker_passes = cfg.ticker_passes;
    s_ticker_gap_s = cfg.ticker_gap_s;
    if (!s_ticker_on && cfg.ticker_enabled && esp_timer_get_time() >= s_ticker_next_us && s_booted && s_screen == KK_UI_CLOCK &&
        !s_tg_active && !kk_alarm_is_ringing(NULL, NULL, 0, NULL)) {
        kk_news_t item;
        if (kk_content_next_headline(&cfg, &item)) {
            const lv_font_t *font = kk_fonts_ui23();
            uint32_t offset = 0;
            while (item.title[offset]) {
                uint32_t codepoint = _lv_txt_encoded_next(item.title, &offset);
                if ((codepoint >= 0x3000 && codepoint <= 0x9fff) ||
                    (codepoint >= 0xff00 && codepoint <= 0xffef)) {
                    font = kk_fonts_news_cjk();
                    break;
                }
            }
            ui_text_sanitize(s_ticker_text, sizeof(s_ticker_text), item.title, font);
            for (char *p = s_ticker_text; *p; p++) {
                if (*p == '\n' || *p == '\t') {
                    *p = ' ';
                }
            }
            if (s_ticker_text[0]) {
                s_ticker_completed = 0;
                s_ticker_on = true;
                ticker_apply(font);
            }
        }
    }
    if (s_ticker_on || s_tg_active) {
        lv_obj_clear_flag(s_ticker, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_ticker, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_marquee_timer) {
        marquee_sync();
    }
}

/* --- clock --------------------------------------------------------------- */

static void update_battery(void)
{
    if (!s_battery_sampled || lv_tick_elaps(s_battery_sample) >= 15000) {
        int percent;
        char text[8] = "--";
        s_battery_sample = lv_tick_get();
        s_battery_sampled = true;
        s_battery_charging = false;
        if (kk_board_battery(&percent, &s_battery_charging)) {
            snprintf(text, sizeof(text), "%u", (unsigned)(percent < 0 ? 0 : percent > 100 ? 100 : percent));
        }
        if (strcmp(lv_label_get_text(s_clock_battery_text), text) != 0) {
            lv_label_set_text(s_clock_battery_text, text);
        }
    }
    lv_color_t outline = s_battery_charging ? s_pal.accent : s_pal.muted;
    if (lv_obj_get_style_border_color(s_clock_battery, 0).full != outline.full) {
        lv_obj_set_style_border_color(s_clock_battery, outline, 0);
        lv_obj_set_style_bg_color(s_clock_battery_tip, outline, 0);
    }
}

static void update_status_bar(void)
{
    if (s_tg_active) {
        return; /* the message header owns the whole top line */
    }
    kk_net_status_t net;
    kk_net_status(&net);
    /* Quiet grey while all is well; the theme colour flags a lost link. */
    lv_color_t wifi_color = s_pal.muted;
    if (net.state == KK_WIFI_AP || net.state == KK_WIFI_OFFLINE) {
        wifi_color = s_pal.accent;
    } else if (net.state == KK_WIFI_CONNECTING) {
        wifi_color = s_pal.text;
    }
    if (lv_obj_get_style_text_color(s_clock_net, 0).full != wifi_color.full) {
        lv_obj_set_style_text_color(s_clock_net, wifi_color, 0);
    }
    update_battery();
    if (kk_alarm_count() > 0) {
        lv_obj_clear_flag(s_clock_bell, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_clock_bell, LV_OBJ_FLAG_HIDDEN);
    }

    /* The Telegram marker is owned by tg_blink_cb: solid when linked, blinking
     * while unread messages wait. */
}

static void update_clock_screen(void)
{
    kk_settings_t cfg;
    kk_settings_copy(&cfg);

    struct tm now;
    kk_clock_now_tm(&now);
    char buf[96];

    if (s_tg_active) {
        return;
    }
    ticker_update();
    bool has_time = kk_clock_is_set();
    /* The date lives in the status line, so the face below it only holds
     * the time and, while headlines run, the ticker. */
    bool show_date = cfg.show_date || !has_time;
    const lv_font_t *clock_font = cfg.show_seconds ? kk_fonts_clock64_variant(cfg.clock_font)
                                                   : kk_fonts_clock88_variant(cfg.clock_font);
    int top = STATUS_H;
    int bottom = s_ticker_on ? H - TICKER_H : H;
    int face_y = top + (bottom - top - clock_font->line_height) / 2;

    if (has_time) {
        format_clock(buf, sizeof(buf), now.tm_hour, now.tm_min, cfg.clock_format, cfg.show_seconds, now.tm_sec);
    } else {
        strlcpy(buf, cfg.show_seconds ? "--:--:--" : "--:--", sizeof(buf));
    }
    if (lv_obj_get_style_text_font(s_clock_time, 0) != clock_font) {
        lv_obj_set_style_text_font(s_clock_time, clock_font, 0);
    }
    int spacing = cfg.show_seconds ? -2 : -1;
    if (lv_obj_get_style_text_letter_space(s_clock_time, 0) != spacing) {
        lv_obj_set_style_text_letter_space(s_clock_time, spacing, 0);
    }
    if (strcmp(lv_label_get_text(s_clock_time), buf) != 0) {
        lv_label_set_text(s_clock_time, buf);
    }
    lv_obj_align(s_clock_time, LV_ALIGN_TOP_MID, 0, face_y);

    if (has_time && cfg.clock_format == 12) {
        const char *ampm = kk_clock_ampm(&now);
        if (strcmp(lv_label_get_text(s_clock_ampm), ampm) != 0) {
            lv_label_set_text(s_clock_ampm, ampm);
        }
        lv_obj_clear_flag(s_clock_ampm, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_clock_ampm, LV_OBJ_FLAG_HIDDEN);
    }

    if (show_date) {
        if (has_time) {
            kk_clock_format_date(buf, sizeof(buf), &now);
        } else {
            strlcpy(buf, kk_i18n_get(KK_STR_CLOCK_SYNCING), sizeof(buf));
        }
        if (strcmp(lv_label_get_text(s_clock_date), buf) != 0) {
            lv_label_set_text(s_clock_date, buf);
        }
        lv_obj_clear_flag(s_clock_date, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_clock_date, LV_OBJ_FLAG_HIDDEN);
    }

    update_status_bar();
}

static void clock_build(void)
{
    s_scr_clock = screen_new();

    s_clock_brand = label_new(s_scr_clock, kk_fonts_ui16(), s_pal.muted, "");
    lv_label_set_text_fmt(s_clock_brand, "%s 2.0", kk_i18n_get(KK_STR_BOOT_BRAND));
    lv_obj_set_pos(s_clock_brand, INSET, 3);

    /* The clock face shows the date where the product name used to be. */
    lv_obj_add_flag(s_clock_brand, LV_OBJ_FLAG_HIDDEN);
    s_clock_date = label_new(s_scr_clock, kk_fonts_ui16(), s_pal.muted, "");
    lv_obj_set_width(s_clock_date, 130);
    lv_label_set_long_mode(s_clock_date, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(s_clock_date, INSET, 3);

    s_clock_net = label_new(s_scr_clock, &lv_font_montserrat_14, s_pal.muted, LV_SYMBOL_WIFI);
    lv_obj_align(s_clock_net, LV_ALIGN_TOP_RIGHT, -INSET - 41, 4);

    s_clock_battery = lv_obj_create(s_scr_clock);
    lv_obj_set_pos(s_clock_battery, W - INSET - 33, 4);
    lv_obj_set_size(s_clock_battery, 31, 15);
    lv_obj_set_style_bg_opa(s_clock_battery, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_clock_battery, 1, 0);
    lv_obj_set_style_border_color(s_clock_battery, s_pal.muted, 0);
    lv_obj_set_style_pad_all(s_clock_battery, 0, 0);
    lv_obj_set_style_radius(s_clock_battery, 3, 0);
    lv_obj_clear_flag(s_clock_battery, LV_OBJ_FLAG_SCROLLABLE);
    s_clock_battery_tip = line_new(s_scr_clock, W - INSET - 2, 8, 2, 7, s_pal.muted);

    s_clock_battery_text = label_new(s_clock_battery, kk_fonts_ui12(), s_pal.muted, "--");
    lv_obj_align(s_clock_battery_text, LV_ALIGN_CENTER, 0, 1);

    s_clock_bell = label_new(s_scr_clock, &lv_font_montserrat_14, s_pal.muted, LV_SYMBOL_BELL);
    lv_obj_align(s_clock_bell, LV_ALIGN_TOP_RIGHT, -INSET - 67, 4);
    lv_obj_add_flag(s_clock_bell, LV_OBJ_FLAG_HIDDEN);

    s_clock_tg = lv_img_create(s_scr_clock);
    lv_img_set_src(s_clock_tg, &tg_icon16);
    lv_obj_set_style_img_recolor(s_clock_tg, lv_color_hex(TG_ICON_BLUE), 0);
    lv_obj_set_style_img_recolor_opa(s_clock_tg, LV_OPA_COVER, 0);
    lv_obj_align(s_clock_tg, LV_ALIGN_TOP_RIGHT, -INSET - 93, 3);
    lv_obj_add_flag(s_clock_tg, LV_OBJ_FLAG_HIDDEN);

    s_clock_rule = line_new(s_scr_clock, INSET, STATUS_H, W - 2 * INSET, 1, s_pal.line);
    lv_obj_add_flag(s_clock_rule, LV_OBJ_FLAG_HIDDEN); /* black space separates the status line */

    s_clock_time = label_new(s_scr_clock, kk_fonts_clock88(), s_pal.digits, "--:--");
    s_clock_ampm = label_new(s_scr_clock, kk_fonts_ui10(), s_pal.muted, "");
    lv_obj_align(s_clock_ampm, LV_ALIGN_TOP_RIGHT, -INSET - 87, 6);

    /* ticker band */
    s_ticker = lv_obj_create(s_scr_clock);
    lv_obj_set_pos(s_ticker, 0, H - TICKER_H);
    lv_obj_set_size(s_ticker, W, TICKER_H);
    lv_obj_set_style_bg_color(s_ticker, s_pal.bg, 0);
    lv_obj_set_style_bg_opa(s_ticker, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_ticker, 0, 0);
    lv_obj_set_style_radius(s_ticker, 0, 0);
    lv_obj_set_style_pad_all(s_ticker, 0, 0);
    lv_obj_clear_flag(s_ticker, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    s_ticker_line = lv_obj_create(s_ticker);
    lv_obj_set_pos(s_ticker_line, 0, 0);
    lv_obj_set_size(s_ticker_line, W, 1);
    lv_obj_set_style_bg_color(s_ticker_line, s_pal.line, 0);
    lv_obj_set_style_bg_opa(s_ticker_line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_ticker_line, 0, 0);
    lv_obj_set_style_pad_all(s_ticker_line, 0, 0);
    lv_obj_set_style_radius(s_ticker_line, 0, 0);
    /* Clip the moving glyphs before they reach the frame's bottom edge. */
    lv_obj_t *viewport = lv_obj_create(s_ticker);
    lv_obj_remove_style_all(viewport);
    lv_obj_clear_flag(viewport, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_scrollbar_mode(viewport, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_pos(viewport, TICKER_SIDE_MARGIN, TICKER_VERTICAL_MARGIN);
    lv_obj_set_size(viewport, TICKER_VIEW_W, TICKER_VIEW_H);
    s_ticker_view = viewport;

    const lv_font_t *ticker_font = kk_fonts_ui23();
    s_ticker_label = label_new(viewport, ticker_font, s_pal.text, "");
    lv_obj_set_x(s_ticker_label, TICKER_VIEW_W);

    /* Telegram message layer: the clock area turns into a blue marquee and the
     * RSS band shows the time while a message is played. */
    /* All status-bar markers hide while a message plays, so the sender line can
     * use the full width. */
    s_tg_from = label_new(s_scr_clock, kk_fonts_ui16(), s_pal.text, "");
    lv_obj_set_pos(s_tg_from, INSET, 2);
    lv_obj_set_width(s_tg_from, W - 2 * INSET);
    lv_label_set_long_mode(s_tg_from, LV_LABEL_LONG_DOT);
    lv_obj_add_flag(s_tg_from, LV_OBJ_FLAG_HIDDEN);

    s_tg_time = label_new(s_ticker, ticker_font, s_pal.digits, "");
    lv_obj_align(s_tg_time, LV_ALIGN_CENTER, 0, -4);
    lv_obj_add_flag(s_tg_time, LV_OBJ_FLAG_HIDDEN);

    s_tg_band = lv_obj_create(s_scr_clock);
    lv_obj_set_pos(s_tg_band, 0, STATUS_H);
    lv_obj_set_size(s_tg_band, W, TG_BAND_H);
    lv_obj_set_style_bg_color(s_tg_band, lv_color_hex(TG_BLUE), 0);
    lv_obj_set_style_bg_opa(s_tg_band, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_tg_band, 0, 0);
    lv_obj_set_style_radius(s_tg_band, 0, 0);
    lv_obj_set_style_pad_all(s_tg_band, 0, 0);
    lv_obj_clear_flag(s_tg_band, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_flag(s_tg_band, LV_OBJ_FLAG_HIDDEN);
    s_tg_edge[0] = line_new(s_tg_band, 0, 0, W, 1, lv_color_hex(0x146A92));
    s_tg_edge[1] = line_new(s_tg_band, 0, TG_BAND_H - 1, W, 1, lv_color_hex(0x146A92));
    s_tg_scroll = label_new(s_tg_band, kk_fonts_message48(), lv_color_hex(TG_TEXT), "");
    lv_obj_set_y(s_tg_scroll, 1);
    lv_obj_set_x(s_tg_scroll, W);

    update_clock_screen();
}

/* --- alarms -------------------------------------------------------------- */

static void update_alarm_screen(void)
{
    kk_alarm_t items[KK_ALARM_MAX];
    int n = kk_alarm_snapshot(items, KK_ALARM_MAX);

    if (n == 0) {
        lv_obj_clear_flag(s_alarm_empty, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_alarm_hint, LV_OBJ_FLAG_HIDDEN);
        for (int i = 0; i < ALARM_ROWS; i++) {
            lv_obj_add_flag(s_alarm_rows[i], LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    lv_obj_add_flag(s_alarm_empty, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_alarm_hint, LV_OBJ_FLAG_HIDDEN);

    if (s_alarm_sel >= n) {
        s_alarm_sel = 0;
    }
    if (s_alarm_sel < s_alarm_scroll) {
        s_alarm_scroll = s_alarm_sel;
    }
    if (s_alarm_sel >= s_alarm_scroll + ALARM_ROWS) {
        s_alarm_scroll = s_alarm_sel - (ALARM_ROWS - 1);
    }
    if (s_alarm_scroll > n - ALARM_ROWS) {
        s_alarm_scroll = n > ALARM_ROWS ? n - ALARM_ROWS : 0;
    }

    kk_settings_t cfg;
    kk_settings_copy(&cfg);

    for (int row = 0; row < ALARM_ROWS; row++) {
        int idx = s_alarm_scroll + row;
        if (idx >= n) {
            lv_obj_add_flag(s_alarm_rows[row], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(s_alarm_rows[row], LV_OBJ_FLAG_HIDDEN);
        const kk_alarm_t *a = &items[idx];

        char tbuf[24], sub[96];
        format_clock(tbuf, sizeof(tbuf), a->hour, a->minute, cfg.clock_format, false, 0);
        lv_label_set_text(s_alarm_time[row], tbuf);

        char days[40];
        alarm_days_text(a->days, days, sizeof(days));
        snprintf(sub, sizeof(sub), "%s%s%s", days, a->label[0] ? "\n" : "", a->label);
        lv_label_set_text(s_alarm_sub[row], sub);

        bool selected = idx == s_alarm_sel;
        bool on = a->enabled;
        lv_obj_set_style_bg_opa(s_alarm_rows[row], selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(s_alarm_time[row], on ? s_pal.accent : s_pal.muted, 0);
        lv_obj_set_style_bg_opa(s_alarm_bar[row], selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
}

static void alarms_build(void)
{
    s_scr_alarms = screen_new();

    s_alarm_title = screen_title(s_scr_alarms, KK_STR_ALARM_TITLE, &s_alarm_rule);

    for (int i = 0; i < ALARM_ROWS; i++) {
        int y = 28 + i * 43;
        lv_obj_t *row = lv_obj_create(s_scr_alarms);
        lv_obj_set_pos(row, INSET, y);
        lv_obj_set_size(row, W - 2 * INSET, 39);
        lv_obj_set_style_bg_color(row, s_pal.panel, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_radius(row, 0, 0);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        s_alarm_rows[i] = row;

        s_alarm_bar[i] = lv_obj_create(row);
        lv_obj_set_pos(s_alarm_bar[i], 0, 0);
        lv_obj_set_size(s_alarm_bar[i], 2, 39);
        lv_obj_set_style_bg_color(s_alarm_bar[i], s_pal.accent, 0);
        lv_obj_set_style_bg_opa(s_alarm_bar[i], LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(s_alarm_bar[i], 0, 0);
        lv_obj_set_style_pad_all(s_alarm_bar[i], 0, 0);
        lv_obj_set_style_radius(s_alarm_bar[i], 0, 0);

        s_alarm_time[i] = label_new(row, kk_fonts_brand33(), s_pal.accent, "--:--");
        lv_obj_set_width(s_alarm_time[i], 85);
        lv_obj_set_pos(s_alarm_time[i], 9, 1);

        s_alarm_sub[i] = label_new(row, kk_fonts_ui16(), s_pal.text, "");
        lv_obj_set_size(s_alarm_sub[i], W - 2 * INSET - 103, 34);
        lv_label_set_long_mode(s_alarm_sub[i], LV_LABEL_LONG_DOT);
        lv_obj_set_pos(s_alarm_sub[i], 99, 3);
    }

    s_alarm_hint = label_new(s_scr_alarms, kk_fonts_ui10(), s_pal.muted, kk_i18n_get(KK_STR_HINT_ALARM));
    lv_obj_set_pos(s_alarm_hint, INSET, 118);

    s_alarm_empty = label_new(s_scr_alarms, kk_fonts_ui23(), s_pal.muted, kk_i18n_get(KK_STR_ALARM_EMPTY));
    lv_obj_center(s_alarm_empty);
    update_alarm_screen();
}

/* --- weather ------------------------------------------------------------- */

static void weather_shape(lv_draw_ctx_t *ctx, int x, int y, int w, int h, uint32_t color)
{
    lv_draw_rect_dsc_t style;
    lv_draw_rect_dsc_init(&style);
    style.bg_color = hex(color);
    style.radius = LV_RADIUS_CIRCLE;
    lv_area_t area = {x, y, x + w - 1, y + h - 1};
    lv_draw_rect(ctx, &style, &area);
}

static void weather_stroke(lv_draw_ctx_t *ctx, int x, int y, int x2, int y2, uint32_t color)
{
    lv_draw_line_dsc_t style;
    lv_draw_line_dsc_init(&style);
    style.color = hex(color);
    style.width = 2;
    style.round_start = 1;
    style.round_end = 1;
    const lv_point_t begin = {x, y};
    const lv_point_t end = {x2, y2};
    lv_draw_line(ctx, &style, &begin, &end);
}

static void weather_icon_draw(lv_event_t *event)
{
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_area_t bounds;
    lv_obj_get_coords(lv_event_get_target(event), &bounds);
    unsigned phase = (lv_tick_get() / 180) % 8;
    int drift = (int)(phase <= 4 ? phase : 8 - phase) - 2;
    int x = bounds.x1 + 3;
    int y = bounds.y1 + 3;

    if (s_wx_kind <= 1) {
        int sx = x + (s_wx_kind == 0 ? 7 : 0);
        int sy = y + (s_wx_kind == 0 ? 6 : 0);
        int ray = 2 + (drift == 0);
        const uint32_t sun = s_light_theme ? 0x9A5200 : 0xFFD068;
        weather_shape(ctx, sx + 7, sy + 7, 18, 18, sun);
        weather_stroke(ctx, sx + 16, sy + 1, sx + 16, sy + 1 + ray, sun);
        weather_stroke(ctx, sx + 1, sy + 16, sx + 1 + ray, sy + 16, sun);
        weather_stroke(ctx, sx + 31 - ray, sy + 16, sx + 31, sy + 16, sun);
        weather_stroke(ctx, sx + 16, sy + 30 - ray, sx + 16, sy + 30, sun);
        weather_stroke(ctx, sx + 5, sy + 5, sx + 7, sy + 7, sun);
        weather_stroke(ctx, sx + 25, sy + 7, sx + 27, sy + 5, sun);
        weather_stroke(ctx, sx + 5, sy + 27, sx + 7, sy + 25, sun);
        weather_stroke(ctx, sx + 25, sy + 25, sx + 27, sy + 27, sun);
        if (s_wx_kind == 0) {
            return;
        }
    }

    int cx = x + 5 + drift;
    const uint32_t cloud = s_light_theme ? 0x5B7C96 : 0xBED5E3;
    const uint32_t water = s_light_theme ? 0x246798 : 0x72C9FA;
    const uint32_t lightning = s_light_theme ? 0x9A5200 : 0xFFCA6A;
    weather_shape(ctx, cx, y + 17, 38, 15, cloud);
    weather_shape(ctx, cx + 7, y + 9, 17, 20, cloud);
    weather_shape(ctx, cx + 19, y + 12, 15, 16, cloud);
    if (s_wx_kind == 3) {
        weather_stroke(ctx, x + 7, y + 36, x + 39, y + 36, water);
        weather_stroke(ctx, x + 13, y + 42, x + 33, y + 42, water);
    } else if (s_wx_kind == 4 || s_wx_kind == 5) {
        for (int i = 0; i < 3; i++) {
            int dy = (phase + 2 * i) % 5;
            weather_stroke(ctx, x + 13 + i * 10, y + 34 + dy, x + 10 + i * 10, y + 39 + dy, water);
        }
    } else if (s_wx_kind == 6) {
        for (int i = 0; i < 3; i++) {
            weather_shape(ctx, x + 12 + i * 10, y + 34 + (phase + i) % 7, 4, 4, s_light_theme ? water : 0xECF9FF);
        }
    } else if (s_wx_kind == 7) {
        weather_stroke(ctx, x + 26, y + 31, x + 20, y + 38, lightning);
        weather_stroke(ctx, x + 20, y + 38, x + 27, y + 38, lightning);
        weather_stroke(ctx, x + 27, y + 38, x + 21, y + 45, lightning);
    }
}

static void weather_icon_tick(lv_timer_t *timer)
{
    (void)timer;
    if (s_screen == KK_UI_WEATHER && !lv_obj_has_flag(s_wx_icon, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_invalidate(s_wx_icon);
    }
}

static void update_weather_screen(void)
{
    kk_weather_t wx;
    bool valid = kk_content_weather(&wx);
    bool imperial = imperial_units();
    char buf[64];

    if (valid) {
        lv_obj_add_flag(s_wx_empty, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_wx_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_wx_drop, LV_OBJ_FLAG_HIDDEN);
        s_wx_kind = kk_weather_condition(wx.code);
    } else {
        lv_obj_add_flag(s_wx_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_wx_drop, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(s_wx_city, "");
        lv_label_set_text(s_wx_temp, "");
        lv_label_set_text(s_wx_unit, "");
        lv_label_set_text(s_wx_cond, "");
        for (int i = 0; i < 2; i++) {
            lv_label_set_text(s_wx_stats[i], "");
        }
        for (int i = 0; i < 3; i++) {
            lv_label_set_text(s_wx_day_name[i], "");
            lv_label_set_text(s_wx_day_temp[i], "");
        }
        lv_label_set_text(s_wx_empty, kk_i18n_get(KK_STR_WEATHER_NO_DATA));
        lv_obj_clear_flag(s_wx_empty, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lv_label_set_text(s_wx_city, wx.city);
    snprintf(buf, sizeof(buf), "%d", temp_value(wx.temp, imperial));
    lv_label_set_text(s_wx_temp, buf);
    lv_obj_update_layout(s_wx_temp);
    lv_label_set_text(s_wx_unit, temp_unit(imperial));
    lv_obj_align_to(s_wx_unit, s_wx_temp, LV_ALIGN_OUT_RIGHT_TOP, 2, 2);
    lv_label_set_text(s_wx_cond, kk_i18n_get(condition_key(wx.code)));

    int wind = (int)lroundf(imperial ? wx.wind_kmh * 0.621371f : wx.wind_kmh);
    snprintf(buf, sizeof(buf), "%d %s", wind, wind_unit(imperial));
    lv_label_set_text(s_wx_stats[0], buf);
    snprintf(buf, sizeof(buf), "%d%%", wx.humidity);
    lv_label_set_text(s_wx_stats[1], buf);

    const kk_str_t names[] = {KK_STR_WEATHER_TODAY, KK_STR_WEATHER_TOMORROW, KK_STR_WEATHER_DAY_AFTER};
    for (int i = 0; i < 3; i++) {
        lv_label_set_text(s_wx_day_name[i], kk_i18n_get(names[i]));
        if (wx.days[i].date[0] == '\0') {
            lv_label_set_text(s_wx_day_temp[i], "—");
        } else {
            snprintf(buf, sizeof(buf), "%d° / %d°", temp_value(wx.days[i].tmax, imperial),
                     temp_value(wx.days[i].tmin, imperial));
            lv_label_set_text(s_wx_day_temp[i], buf);
        }
    }
}

static void weather_build(void)
{
    s_scr_weather = screen_new();
    s_wx_title = screen_title(s_scr_weather, KK_STR_WEATHER_TITLE, &s_wx_rule);

    s_wx_city = label_new(s_scr_weather, kk_fonts_ui16(), s_pal.text, "");
    lv_obj_set_width(s_wx_city, 135);
    lv_obj_set_style_text_align(s_wx_city, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(s_wx_city, W - INSET - 135, 3);
    lv_label_set_long_mode(s_wx_city, LV_LABEL_LONG_DOT);

    s_wx_temp = label_new(s_scr_weather, kk_fonts_temp48(), s_pal.text, "");
    lv_obj_set_pos(s_wx_temp, INSET, 42);
    s_wx_unit = label_new(s_scr_weather, kk_fonts_ui16(), s_pal.muted, "");

    s_wx_cond = label_new(s_scr_weather, kk_fonts_ui12(), s_pal.text, "");
    lv_obj_set_pos(s_wx_cond, 148, 34);
    lv_obj_set_width(s_wx_cond, W - INSET - 148);
    lv_label_set_long_mode(s_wx_cond, LV_LABEL_LONG_DOT);

    for (int i = 0; i < 2; i++) {
        s_wx_stats[i] = label_new(s_scr_weather, kk_fonts_ui12(), s_pal.muted, "");
        lv_obj_set_width(s_wx_stats[i], W - INSET - 148);
        lv_label_set_long_mode(s_wx_stats[i], LV_LABEL_LONG_DOT);
        lv_obj_set_pos(s_wx_stats[i], 148, 51 + i * 15);
    }

    s_wx_drop = label_new(s_scr_weather, &lv_font_montserrat_14, s_pal.accent, LV_SYMBOL_TINT);
    lv_obj_set_pos(s_wx_drop, 148, 65);
    lv_obj_set_pos(s_wx_stats[1], 166, 66);
    lv_obj_set_width(s_wx_stats[1], W - INSET - 166);

    s_wx_icon = lv_obj_create(s_scr_weather);
    lv_obj_remove_style_all(s_wx_icon);
    lv_obj_clear_flag(s_wx_icon, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(s_wx_icon, 92, 28);
    lv_obj_set_size(s_wx_icon, 54, 53);
    lv_obj_add_event_cb(s_wx_icon, weather_icon_draw, LV_EVENT_DRAW_MAIN, NULL);

    s_wx_forecast_rule = line_new(s_scr_weather, INSET, 86, W - 2 * INSET, 1, s_pal.line);
    for (int i = 0; i < 3; i++) {
        s_wx_day_name[i] = label_new(s_scr_weather, kk_fonts_ui12(), s_pal.muted, "");
        lv_obj_set_width(s_wx_day_name[i], 80);
        lv_obj_set_style_text_align(s_wx_day_name[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(s_wx_day_name[i], LV_LABEL_LONG_DOT);
        lv_obj_set_pos(s_wx_day_name[i], i * 80, 94);
        s_wx_day_temp[i] = label_new(s_scr_weather, kk_fonts_ui16(), s_pal.text, "");
        lv_obj_set_width(s_wx_day_temp[i], 80);
        lv_obj_set_style_text_align(s_wx_day_temp[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s_wx_day_temp[i], i * 80, 109);
    }

    s_wx_empty = label_new(s_scr_weather, kk_fonts_ui16(), s_pal.text, "");
    lv_obj_center(s_wx_empty);
    update_weather_screen();
}

/* --- currencies ---------------------------------------------------------- */

/* Rates from 0.0001 to millions with as many digits as the value needs:
 * 94071 · 3412.5 · 78.42 · 0.9187 · 0.00048. The large rate face has no
 * space glyph, so thousands are not grouped. */
static int format_rate(char *buf, size_t len, double v)
{
    if (!isfinite(v) || v <= 0) {
        return snprintf(buf, len, "--");
    }
    if (v >= 10000) {
        return snprintf(buf, len, "%.0f", v);
    }
    if (v >= 1000) {
        return snprintf(buf, len, "%.1f", v);
    }
    if (v >= 10) {
        return snprintf(buf, len, "%.2f", v);
    }
    if (v >= 0.01) {
        return snprintf(buf, len, "%.4f", v);
    }
    return snprintf(buf, len, "%.2g", v);
}

static void update_fx_screen(void)
{
    kk_fx_t fx;
    if (!kk_content_fx(&fx) || fx.count <= 0) {
        lv_obj_clear_flag(s_fx_empty, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(s_fx_empty, kk_i18n_get(KK_STR_FX_NO_DATA));
        lv_label_set_text(s_fx_base, "");
        lv_label_set_text(s_fx_quote, "");
        lv_label_set_text(s_fx_rate, "");
        lv_label_set_text(s_fx_change, "");
        lv_label_set_text(s_fx_page, "");
        lv_label_set_text(s_fx_updated, "");
        return;
    }

    s_fx_index %= (unsigned)fx.count;
    const kk_fx_rate_t *quote = &fx.rates[s_fx_index];
    char buf[64];
    lv_obj_add_flag(s_fx_empty, LV_OBJ_FLAG_HIDDEN);
    /* "USD/RUB" reads as 1 USD = x RUB; a coin comes as "BTC/USD". */
    char top[4] = "", bottom[4] = "";
    const char *slash = strchr(quote->pair, '/');
    if (slash) {
        snprintf(top, sizeof(top), "%.*s", (int)(slash - quote->pair), quote->pair);
        snprintf(bottom, sizeof(bottom), "%s", slash + 1);
    } else {
        snprintf(top, sizeof(top), "%s", fx.base);
        snprintf(bottom, sizeof(bottom), "%s", quote->pair);
    }
    lv_label_set_text(s_fx_base, top);
    lv_label_set_text(s_fx_quote, bottom);

    const lv_font_t *font = kk_fonts_temp48();
    int length = format_rate(buf, sizeof(buf), quote->rate);
    if (lv_txt_get_width(buf, (uint32_t)length, font, 0, LV_TEXT_FLAG_NONE) > FX_VALUE_W) {
        font = kk_fonts_brand33();
    }
    if (lv_obj_get_style_text_font(s_fx_rate, 0) != font) {
        lv_obj_set_style_text_font(s_fx_rate, font, 0);
    }
    lv_label_set_text(s_fx_rate, buf);

    double previous = quote->rate - quote->change;
    double pct = previous > 0 ? quote->change / previous * 100.0 : 0;
    if (fabs(pct) >= 0.005) {
        snprintf(buf, sizeof(buf), "%+.2f%%", pct);
        lv_label_set_text(s_fx_change, buf);
        uint32_t gain = s_light_theme ? 0x16633C : 0x5BD38D;
        uint32_t loss = s_light_theme ? 0x9A2429 : 0xFF7D72;
        lv_obj_set_style_text_color(s_fx_change, hex(quote->change > 0 ? gain : loss), 0);
    } else {
        lv_label_set_text(s_fx_change, "");
    }

    char time[16];
    format_updated(time, sizeof(time), fx.updated);
    fmt1(buf, sizeof(buf), kk_i18n_get(KK_STR_FX_UPDATED), "{time}", time);
    lv_label_set_text(s_fx_updated, buf);

    snprintf(buf, sizeof(buf), "%u / %d", s_fx_index + 1, fx.count);
    lv_label_set_text(s_fx_page, fx.count > 1 ? buf : "");
}

static void fx_build(void)
{
    s_scr_fx = screen_new();
    s_fx_divider = line_new(s_scr_fx, FX_DIVIDER_X, 21, 1, 93, s_pal.line);

    s_fx_base = label_new(s_scr_fx, kk_fonts_brand33(), s_pal.text, "");
    lv_obj_set_pos(s_fx_base, INSET, 29);
    s_fx_quote = label_new(s_scr_fx, kk_fonts_brand33(), s_pal.accent, "");
    lv_obj_set_pos(s_fx_quote, INSET, 71);
    s_fx_rule = line_new(s_scr_fx, INSET, 66, FX_DIVIDER_X - 2 * INSET, 1, s_pal.line);

    s_fx_page = label_new(s_scr_fx, kk_fonts_ui12(), s_pal.muted, "");
    lv_obj_align(s_fx_page, LV_ALIGN_TOP_RIGHT, -INSET, 7);

    s_fx_rate = label_new(s_scr_fx, kk_fonts_temp48(), s_pal.text, "");
    lv_obj_set_width(s_fx_rate, FX_VALUE_W);
    lv_obj_set_style_text_align(s_fx_rate, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(s_fx_rate, LV_ALIGN_RIGHT_MID, -INSET, -1);
    s_fx_change = label_new(s_scr_fx, kk_fonts_ui16(), s_pal.muted, "");
    lv_obj_align(s_fx_change, LV_ALIGN_TOP_RIGHT, -INSET, 94);

    s_fx_updated = label_new(s_scr_fx, kk_fonts_ui10(), s_pal.muted, "");
    lv_obj_align(s_fx_updated, LV_ALIGN_BOTTOM_RIGHT, -INSET, -8);

    s_fx_empty = label_new(s_scr_fx, kk_fonts_ui12(), s_pal.muted, "");
    lv_obj_align(s_fx_empty, LV_ALIGN_RIGHT_MID, -INSET, 0);

    update_fx_screen();
}

/* --- setup --------------------------------------------------------------- */

#define SETUP_TEXT_W 106
#define SETUP_QR_SIDE 78
#define SETUP_QR_BORDER 12

/* Align the visible glyphs within a row, including accents and descenders. */
static void setup_label_row(lv_obj_t *label, const char *text, int top, int height)
{
    const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
    int ascent, descent;
    ticker_ink_bounds(text, font, &ascent, &descent);
    lv_obj_set_y(label, top + (height + ascent - descent) / 2 -
                        (font->line_height - font->base_line));
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void setup_font(lv_obj_t *label, const lv_font_t *font)
{
    if (lv_obj_get_style_text_font(label, 0) != font) {
        lv_obj_set_style_text_font(label, font, 0);
    }
}

static void setup_visibility(lv_obj_t *obj, bool visible)
{
    if (visible) {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

/* Wi-Fi QR fields use backslash escaping before the standard separators. */
static char *setup_qr_escape(char *dst, const char *value)
{
    for (; *value; value++) {
        if (strchr("\\;,:\"", *value)) {
            *dst++ = '\\';
        }
        *dst++ = *value;
    }
    *dst = '\0';
    return dst;
}

static void setup_wifi_payload(char *out, const char *ssid, const char *pass)
{
    bool protected = strlen(pass) >= 8;
    strcpy(out, protected ? "WIFI:T:WPA;S:" : "WIFI:T:nopass;S:");
    char *end = setup_qr_escape(out + strlen(out), ssid);
    if (protected) {
        strcpy(end, ";P:");
        end = setup_qr_escape(end + 3, pass);
    }
    strcpy(end, ";;");
}

static void setup_update_qr(const char *payload)
{
    if (strcmp(s_setup_qr_payload, payload) != 0) {
        if (payload[0] && lv_qrcode_update(s_setup_qr, payload, strlen(payload)) == LV_RES_OK) {
            strlcpy(s_setup_qr_payload, payload, sizeof(s_setup_qr_payload));
        } else {
            s_setup_qr_payload[0] = '\0';
        }
    }
    setup_visibility(s_setup_qr_tile, s_setup_qr_payload[0] != '\0');
}

static void setup_show_password(const char *password)
{
    const lv_font_t *fonts[] = {
        kk_fonts_ticker36(), kk_fonts_ui23(), kk_fonts_ui16(),
    };
    const lv_font_t *font = fonts[2];
    for (size_t i = 0; i < 2; i++) {
        int width = lv_txt_get_width(password, strlen(password), fonts[i], 0, LV_TEXT_FLAG_NONE);
        if (width <= W - 4 * INSET) {
            font = fonts[i];
            break;
        }
    }
    setup_font(s_setup_heading, kk_fonts_news_cjk());
    lv_obj_set_width(s_setup_heading, W - 2 * INSET);
    setup_label_row(s_setup_heading, kk_i18n_get(KK_STR_SETUP_ADMIN_PASSWORD), 29, 24);
    setup_font(s_setup_code, font);
    setup_label_row(s_setup_code, password, 0, 48);
}

static void setup_show_qr_page(const kk_net_status_t *net, const kk_settings_t *cfg, bool wifi)
{
    const bool connected = net->state == KK_WIFI_CONNECTED;
    const char *address = connected ? net->ip : net->ap_ip;
    /* Longest case: escaped SSID and password, Wi-Fi prefix and separators. */
    char payload[sizeof(s_setup_qr_payload)] = "";
    if (wifi && net->ap_ssid[0]) {
        setup_wifi_payload(payload, net->ap_ssid, cfg->ap_pass);
    } else if (!wifi && address[0]) {
        snprintf(payload, sizeof(payload), "http://%s/", address);
    }
    setup_update_qr(payload);

    const char *heading = wifi ? "Wi-Fi" : kk_i18n_get(KK_STR_SETUP_WEB_PANEL);
    const lv_font_t *font = kk_fonts_news_cjk();
    if (lv_txt_get_width(heading, strlen(heading), font, 0, LV_TEXT_FLAG_NONE) > SETUP_TEXT_W) {
        font = kk_fonts_ui16();
    }
    setup_font(s_setup_heading, font);
    lv_obj_set_width(s_setup_heading, SETUP_TEXT_W);
    setup_label_row(s_setup_heading, heading, 27, wifi ? 22 : 25);

    const char *primary = wifi ? net->ap_ssid : address;
    font = kk_fonts_ui16();
    if (lv_txt_get_width(primary, strlen(primary), font, 0, LV_TEXT_FLAG_NONE) > SETUP_TEXT_W) {
        font = kk_fonts_ui12();
    }
    setup_font(s_setup_primary, font);
    setup_label_row(s_setup_primary, primary, wifi ? 48 : 54, 19);
    if (wifi) {
        setup_label_row(s_setup_secondary_cap, kk_i18n_get(KK_STR_SETUP_PASSWORD), 67, 13);
        setup_label_row(s_setup_secondary, cfg->ap_pass, 80, 18);
        setup_label_row(s_setup_ap_ip, address, 99, 17);
    } else if (connected) {
        setup_label_row(s_setup_secondary, "kukushka.local", 79, 20);
    }
}

static void update_setup_screen(void)
{
    kk_net_status_t net;
    kk_net_status(&net);
    kk_settings_t cfg;
    kk_settings_copy(&cfg);

    unsigned pages = net.state == KK_WIFI_CONNECTED ? 2 : 3;
    s_setup_page %= pages;
    char counter[12];
    snprintf(counter, sizeof(counter), "%u / %u", s_setup_page + 1, pages);
    setup_label_row(s_setup_counter, counter, 0, 22);
    setup_label_row(s_setup_title, kk_i18n_get(KK_STR_SETUP_TITLE), 0, 22);
    setup_label_row(s_setup_next, kk_i18n_get(KK_STR_SETUP_NEXT_PAGE), 114, 19);

    bool password = s_setup_page == pages - 1;
    bool wifi = pages == 3 && s_setup_page == 0;
    setup_visibility(s_setup_primary, !password);
    setup_visibility(s_setup_secondary_cap, wifi);
    setup_visibility(s_setup_ap_ip, wifi);
    setup_visibility(s_setup_secondary, wifi || (!password && pages == 2));
    setup_visibility(s_setup_code_card, password);

    if (password) {
        setup_visibility(s_setup_qr_tile, false);
        setup_show_password(cfg.admin_pass);
    } else {
        setup_show_qr_page(&net, &cfg, wifi);
    }
}

static void setup_build(void)
{
    s_scr_setup = screen_new();
    s_setup_title = label_new(s_scr_setup, kk_fonts_ui16(), s_pal.muted, "");
    lv_obj_set_x(s_setup_title, INSET);
    s_setup_counter = label_new(s_scr_setup, kk_fonts_ui12(), s_pal.accent, "");
    lv_obj_set_pos(s_setup_counter, W - 50, 0);
    lv_obj_set_width(s_setup_counter, 50 - INSET);
    lv_obj_set_style_text_align(s_setup_counter, LV_TEXT_ALIGN_RIGHT, 0);
    s_setup_rule = line_new(s_scr_setup, INSET, 22, W - 2 * INSET, 1, s_pal.line);

    s_setup_heading = label_new(s_scr_setup, kk_fonts_news_cjk(), s_pal.text, "");
    s_setup_primary = label_new(s_scr_setup, kk_fonts_ui16(), s_pal.text, "");
    s_setup_secondary_cap = label_new(s_scr_setup, kk_fonts_ui12(), s_pal.muted, "");
    s_setup_secondary = label_new(s_scr_setup, kk_fonts_ui16(), s_pal.text, "");
    s_setup_ap_ip = label_new(s_scr_setup, kk_fonts_ui16(), s_pal.text, "");
    s_setup_next = label_new(s_scr_setup, kk_fonts_ui12(), s_pal.accent, "");
    lv_obj_t *labels[] = {s_setup_heading, s_setup_primary, s_setup_secondary_cap,
                          s_setup_secondary, s_setup_ap_ip, s_setup_next};
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++) {
        lv_obj_set_x(labels[i], INSET);
        lv_obj_set_width(labels[i], SETUP_TEXT_W);
    }
    lv_label_set_long_mode(s_setup_primary, LV_LABEL_LONG_DOT);
    lv_label_set_long_mode(s_setup_secondary, LV_LABEL_LONG_DOT);

    /* Keep a four-module white quiet zone even at three pixels per module. */
    int tile_side = SETUP_QR_SIDE + 2 * SETUP_QR_BORDER;
    s_setup_qr_tile = line_new(s_scr_setup, W - INSET - tile_side, 28, tile_side, tile_side, lv_color_white());
    s_setup_qr = lv_qrcode_create(s_setup_qr_tile, SETUP_QR_SIDE, lv_color_black(), lv_color_white());
    lv_obj_center(s_setup_qr);

    s_setup_code_card = line_new(s_scr_setup, INSET, 59, W - 2 * INSET, 48, s_pal.panel);
    lv_obj_set_style_radius(s_setup_code_card, 6, 0);
    s_setup_code = label_new(s_setup_code_card, kk_fonts_ticker36(), s_pal.accent, "");
    lv_obj_set_x(s_setup_code, INSET);
    lv_obj_set_width(s_setup_code, W - 4 * INSET);
    lv_obj_set_style_text_align(s_setup_code, LV_TEXT_ALIGN_CENTER, 0);

    update_setup_screen();
}

/* --- ring overlay -------------------------------------------------------- */

static void ring_build(void)
{
    s_ring = lv_obj_create(lv_layer_top());
    lv_obj_set_pos(s_ring, 0, 0);
    lv_obj_set_size(s_ring, W, H);
    lv_obj_set_style_bg_color(s_ring, s_pal.bg, 0);
    lv_obj_set_style_bg_opa(s_ring, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_ring, 0, 0);
    lv_obj_set_style_radius(s_ring, 0, 0);
    lv_obj_set_style_pad_all(s_ring, 0, 0);
    lv_obj_clear_flag(s_ring, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_ring, LV_OBJ_FLAG_HIDDEN);

    s_ring_title = label_new(s_ring, kk_fonts_ui12(), s_pal.accent, kk_i18n_get(KK_STR_ALARM_RINGING_TITLE));
    lv_obj_set_pos(s_ring_title, 8, 6);

    s_ring_time = label_new(s_ring, kk_fonts_clock88(), s_pal.accent, "--:--");
    lv_obj_set_style_text_letter_space(s_ring_time, -1, 0);
    lv_obj_set_pos(s_ring_time, 0, 20);

    s_ring_label = label_new(s_ring, kk_fonts_ui12(), s_pal.text, "");
    lv_obj_set_pos(s_ring_label, INSET, 96);
    lv_obj_set_width(s_ring_label, W - 2 * INSET);
    lv_obj_set_style_text_align(s_ring_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_ring_label, LV_LABEL_LONG_DOT);

    s_ring_hint = label_new(s_ring, kk_fonts_ui10(), s_pal.muted, kk_i18n_get(KK_STR_HINT_RING));
    lv_obj_set_width(s_ring_hint, W - 16);
    lv_obj_set_style_text_align(s_ring_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s_ring_hint, 8, 120);
}

static void update_ring_overlay(void)
{
    uint8_t id = 0;
    char label[KK_ALARM_LABEL_MAX + 1] = {0};
    if (!kk_alarm_is_ringing(&id, label, sizeof(label), NULL)) {
        lv_obj_add_flag(s_ring, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    kk_alarm_t a;
    if (kk_alarm_get(id, &a)) {
        char tbuf[24];
        kk_settings_t cfg;
        kk_settings_copy(&cfg);
        format_clock(tbuf, sizeof(tbuf), a.hour, a.minute, cfg.clock_format, false, 0);
        lv_obj_set_style_text_font(s_ring_time, kk_fonts_clock88_variant(cfg.clock_font), 0);
        lv_label_set_text(s_ring_time, tbuf);
        lv_obj_align(s_ring_time, LV_ALIGN_TOP_MID, 0, 20);
        lv_label_set_text(s_ring_label, a.label);
        lv_label_set_text(s_ring_hint, kk_i18n_get(KK_STR_HINT_RING));
    }
    lv_obj_clear_flag(s_ring, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_ring);
}

/* --- telegram messages --------------------------------------------------- */

static void tg_store_remove_first(void)
{
    if (!s_tg_msgs || s_tg_count <= 0) {
        return;
    }
    memmove(&s_tg_msgs[0], &s_tg_msgs[1], (size_t)(s_tg_count - 1) * sizeof(tg_msg_t));
    s_tg_count--;
}

static void tg_store_add(const char *sender, const char *text, int64_t epoch)
{
    if (!s_tg_msgs) {
        return;
    }
    char display[TG_TEXT_MAX];
    ui_text_sanitize(display, sizeof(display), text ? text : "", kk_fonts_message48());
    if (!display[0] || strspn(display, " \r\n\t") == strlen(display)) {
        return;
    }
    if (s_tg_count >= TG_STORE) {
        s_tg_count = TG_STORE - 1; /* drop the oldest */
    }
    if (s_tg_count > 0) {
        memmove(&s_tg_msgs[1], &s_tg_msgs[0], (size_t)s_tg_count * sizeof(tg_msg_t));
    }
    tg_msg_t *m = &s_tg_msgs[0];
    memset(m, 0, sizeof(*m));
    ui_text_sanitize(m->sender, sizeof(m->sender), sender && sender[0] ? sender : "Telegram",
                     kk_fonts_ui12());
    strlcpy(m->text, display, sizeof(m->text));
    for (char *p = m->text; *p; p++) {
        if (*p == '\n' || *p == '\r' || *p == '\t') {
            *p = ' ';
        }
    }
    m->epoch = epoch;
    m->pending = true;
    s_tg_count++;
}

static void tg_time_label(void)
{
    struct tm now;
    kk_clock_now_tm(&now);
    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", now.tm_hour, now.tm_min);
    if (strcmp(lv_label_get_text(s_tg_time), buf) != 0) {
        lv_label_set_text(s_tg_time, buf);
    }
}

static const lv_font_t *tg_text_font(uint8_t text_px)
{
    switch (text_px) {
    case KK_TG_TEXT_SMALL:
        return kk_fonts_ui23();
    case KK_TG_TEXT_MEDIUM:
        return kk_fonts_ticker36();
    case KK_TG_TEXT_XL:
        return kk_fonts_message64();
    default:
        return kk_fonts_message48();
    }
}

/* Shows one message: clock area becomes a blue marquee, the RSS band shows the
 * time, and the top-left brand turns into "Message from: <sender>". */
static void tg_show(const tg_msg_t *m, bool manual)
{
    screen_wake();
    if (s_screen != KK_UI_CLOCK) {
        s_screen = KK_UI_CLOCK;
        lv_scr_load(s_scr_clock);
    }
    lv_obj_add_flag(s_clock_time, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_clock_ampm, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_clock_date, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_clock_brand, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_clock_tg, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_clock_bell, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_clock_net, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_clock_battery, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_clock_battery_tip, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_clock_battery_text, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_ticker_view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_tg_band, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_tg_band);
    lv_obj_clear_flag(s_tg_from, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_tg_time, LV_OBJ_FLAG_HIDDEN);

    char header[96];
    fmt1(header, sizeof(header), kk_i18n_get(KK_STR_TELEGRAM_FROM), "{name}", m->sender);
    lv_label_set_text(s_tg_from, header);
    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    const lv_font_t *font = tg_text_font(cfg.tg_text_px);
    int band_height = font->line_height + 2 * TG_BAND_INSET;
    if (band_height > TG_BAND_H) {
        /* Keep one pixel above and below the largest font's full ink bounds. */
        const lv_font_t *time_font = kk_fonts_ui23();
        lv_obj_set_style_text_font(s_tg_time, time_font, 0);
        int footer_height = H - STATUS_H - band_height;
        lv_obj_align(s_tg_time, LV_ALIGN_BOTTOM_MID, 0, (time_font->line_height - footer_height) / 2);
    } else {
        band_height = TG_BAND_H;
        lv_obj_set_style_text_font(s_tg_time, kk_fonts_ui23(), 0);
        lv_obj_align(s_tg_time, LV_ALIGN_CENTER, 0, 2);
    }
    lv_obj_set_height(s_tg_band, band_height);
    lv_obj_set_y(s_tg_edge[1], band_height - 1);
    lv_obj_set_style_text_font(s_tg_scroll, font, 0);
    lv_obj_set_y(s_tg_scroll, (band_height - font->line_height) / 2);
    lv_label_set_text(s_tg_scroll, m->text);

    lv_color_t bg = lv_color_hex(cfg.tg_bg);
    lv_obj_set_style_bg_color(s_tg_band, bg, 0);
    lv_obj_set_style_text_color(s_tg_scroll, lv_color_hex(cfg.tg_fg), 0);
    for (int i = 0; i < 2; i++) {
        lv_obj_set_style_bg_color(s_tg_edge[i], lv_color_darken(bg, 80), 0);
    }

    s_tg_width = lv_txt_get_width(m->text, (uint32_t)strlen(m->text), font, 0,
                                  LV_TEXT_FLAG_NONE);
    if (s_tg_width < 1) {
        s_tg_width = 1;
    }
    /* At 100%, keep the original fast pace with bounds for short and long text. */
    int speed = s_tg_width / 5;
    if (speed < 140) {
        speed = 140;
    } else if (speed > 420) {
        speed = 420;
    }
    s_tg_speed = speed * cfg.tg_speed_pct / 100;
    s_tg_passes = cfg.tg_passes;
    s_tg_completed = 0;
    s_tg_x = W;
    s_tg_acc = 0;
    lv_obj_set_x(s_tg_scroll, s_tg_x);
    s_tg_active = true;
    lv_obj_clear_flag(s_ticker, LV_OBJ_FLAG_HIDDEN);
    marquee_sync();
    s_tg_manual = manual;
    tg_time_label();
}

static void tg_stop(void)
{
    if (!s_tg_active) {
        return;
    }
    s_tg_active = false;
    s_tg_manual = false;
    lv_obj_add_flag(s_tg_band, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_tg_from, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_tg_time, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_clock_time, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_clock_bell, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_clock_net, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_clock_battery, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_clock_battery_tip, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_clock_battery_text, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_ticker_view, LV_OBJ_FLAG_HIDDEN);
    if (s_screen == KK_UI_CLOCK) {
        update_clock_screen();
    }
}

/* Front button opened the queue: the message counts as viewed right away. */
static void tg_manual_start(void)
{
    if (s_tg_count <= 0 || s_screen != KK_UI_CLOCK) {
        return;
    }
    tg_msg_t m = s_tg_msgs[0];
    tg_store_remove_first();
    tg_show(&m, true);
}

static void tg_manual_next(void)
{
    if (!s_tg_active || !s_tg_manual) {
        return;
    }
    if (s_tg_count <= 0) {
        tg_stop();
        return;
    }
    tg_msg_t m = s_tg_msgs[0];
    tg_store_remove_first();
    tg_show(&m, true);
}

static void tg_manual_clear(void)
{
    s_tg_count = 0;
    tg_stop();
}

static void tg_tick(int64_t elapsed_us)
{
    s_tg_acc += s_tg_speed * (int)elapsed_us;
    int step = s_tg_acc / 1000000;
    s_tg_acc %= 1000000;
    if (step <= 0) {
        return;
    }
    s_tg_x -= step;
    if (s_tg_x + s_tg_width <= 0) {
        if (++s_tg_completed < s_tg_passes) {
            s_tg_x = W;
            s_tg_acc = 0;
        } else if (s_tg_manual) {
            s_tg_x = 0;
            s_tg_until = lv_tick_get() + TG_MANUAL_MS;
            marquee_sync();
        } else {
            tg_stop();
            return;
        }
    }
    lv_obj_set_x(s_tg_scroll, s_tg_x);
}

/* Keep automatic playback in arrival order without consuming the unread list. */
static void tg_play_pending(void)
{
    if (s_tg_active || !s_booted || s_screen != KK_UI_CLOCK ||
        kk_alarm_is_ringing(NULL, NULL, 0, NULL)) {
        return;
    }
    for (int i = s_tg_count - 1; i >= 0; i--) {
        if (s_tg_msgs[i].pending) {
            s_tg_msgs[i].pending = false;
            tg_show(&s_tg_msgs[i], false);
            break;
        }
    }
}

/* Blinks the Telegram marker while unread messages are waiting. */
static void tg_blink_cb(lv_timer_t *timer)
{
    (void)timer;
    if (!s_clock_tg || s_dark) {
        return;
    }
    if (!s_tg_connected || s_tg_active) {
        lv_obj_add_flag(s_clock_tg, LV_OBJ_FLAG_HIDDEN);
        s_tg_blink_on = false;
        return;
    }
    if (s_tg_count == 0) {
        lv_obj_clear_flag(s_clock_tg, LV_OBJ_FLAG_HIDDEN);
        s_tg_blink_on = true;
        return;
    }
    s_tg_blink_on = !s_tg_blink_on;
    if (s_tg_blink_on) {
        lv_obj_clear_flag(s_clock_tg, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_clock_tg, LV_OBJ_FLAG_HIDDEN);
    }
}

/* --- battery saver ------------------------------------------------------- */

static void screen_update_current(void)
{
    switch (s_screen) {
    case KK_UI_CLOCK:
        update_clock_screen();
        break;
    case KK_UI_ALARMS:
        update_alarm_screen();
        break;
    case KK_UI_WEATHER:
        update_weather_screen();
        break;
    case KK_UI_FX:
        update_fx_screen();
        break;
    case KK_UI_SETUP:
        update_setup_screen();
        break;
    default:
        break;
    }
}

/* Called with the LVGL lock held. Counts as activity even when already lit. */
static void screen_wake(void)
{
    s_last_input = lv_tick_get();
    if (!s_dark) {
        return;
    }
    s_dark = false;
    screen_update_current();
    lv_obj_invalidate(lv_scr_act());
    kk_display_set_dark(false);
    if (s_marquee_timer) {
        marquee_sync();
    }
}

static void screen_power_tick(void)
{
    if (!s_power_sampled || lv_tick_elaps(s_power_sample) >= POWER_SAMPLE_MS) {
        s_power_sample = lv_tick_get();
        s_power_sampled = true;
        bool on_battery = kk_board_on_battery();
        if (on_battery != s_on_battery) {
            s_on_battery = on_battery;
            ESP_LOGI(TAG, "power source: %s", on_battery ? "battery" : "USB");
            /* Plugging in or pulling the cable is activity too. */
            screen_wake();
        }
    }
    bool busy = !s_booted || s_tg_active || kk_alarm_is_ringing(NULL, NULL, 0, NULL) ||
                !kk_settings_get()->setup_done;
    if (!s_on_battery || busy) {
        if (s_dark) {
            screen_wake();
        } else {
            s_last_input = lv_tick_get();
        }
        return;
    }
    if (!s_dark && lv_tick_elaps(s_last_input) >= SCREEN_OFF_MS) {
        s_dark = true;
        if (s_marquee_timer) {
            marquee_sync();
        }
        kk_display_set_dark(true);
    }
}

/* --- public -------------------------------------------------------------- */

static void ui_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (atomic_exchange(&s_refresh_pending, false)) {
        kk_ui_refresh();
    }
    if (s_tg_active) {
        tg_time_label();
        if (s_tg_manual && s_tg_completed >= s_tg_passes &&
            (int32_t)(lv_tick_get() - s_tg_until) >= 0) {
            tg_stop();
        }
    }
    update_ring_overlay();
    if (s_booted && s_screen != KK_UI_CLOCK && lv_tick_elaps(s_menu_activity) >= MENU_IDLE_MS &&
        lv_obj_has_flag(s_ring, LV_OBJ_FLAG_HIDDEN)) {
        kk_ui_show_screen(KK_UI_CLOCK);
        return;
    }
    tg_play_pending();
    screen_power_tick();
    if (s_dark) {
        /* Nothing is visible: skip the per-second redraw and SPI traffic. */
        return;
    }
    screen_update_current();
}

static void poll_buttons(lv_timer_t *timer)
{
    (void)timer;
    button_event_t event;
    while (xQueueReceive(s_buttons, &event, 0) == pdTRUE) {
        handle_button(event.id, event.event);
    }
}

esp_err_t kk_ui_init(void)
{
    /* The Telegram queue lives in PSRAM to leave internal RAM for DMA. */
    if (!s_tg_msgs) {
        s_tg_msgs = heap_caps_malloc(TG_STORE * sizeof(tg_msg_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_tg_msgs) {
            s_tg_msgs = malloc(TG_STORE * sizeof(tg_msg_t));
        }
    }
    if (!s_tg_msgs) {
        ESP_LOGE(TAG, "no memory for the message queue");
    }
    s_buttons = xQueueCreate(8, sizeof(button_event_t));
    if (!s_buttons) {
        return ESP_ERR_NO_MEM;
    }
    if (!kk_display_lock(1000)) {
        return ESP_ERR_TIMEOUT;
    }
    theme_load();
    boot_build();
    clock_build();
    alarms_build();
    weather_build();
    fx_build();
    setup_build();
    ring_build();

    lv_scr_load(s_scr_boot);
    s_screen = KK_UI_CLOCK;
    lv_timer_create(ui_timer_cb, 1000, NULL);
    lv_timer_create(poll_buttons, 25, NULL);
    s_marquee_timer = lv_timer_create(ticker_timer_cb, TICKER_FRAME_MS, NULL);
    marquee_sync();
    lv_timer_create(weather_icon_tick, 180, NULL);
    lv_timer_create(tg_blink_cb, 400, NULL);

    s_ui_ready = true;
    kk_display_unlock();
    ESP_LOGI(TAG, "UI ready");
    return ESP_OK;
}

void kk_ui_show_boot(void)
{
    if (!s_ui_ready) {
        return;
    }
    if (!kk_display_lock(100)) {
        return;
    }
    lv_scr_load(s_scr_boot);
    lv_timer_create(boot_finish_cb, 2000, NULL);
    kk_display_unlock();
}

void kk_ui_show_screen(kk_ui_screen_t screen)
{
    if (!s_ui_ready) {
        return;
    }
    if (screen < 0 || screen >= KK_UI_SCREEN_COUNT) {
        return;
    }
    if (screen == KK_UI_SETUP && s_screen != KK_UI_SETUP) {
        s_setup_page = 0;
    }
    s_screen = screen;
    s_menu_activity = lv_tick_get();
    marquee_sync();
    switch (screen) {
    case KK_UI_CLOCK:
        update_clock_screen();
        lv_scr_load(s_scr_clock);
        break;
    case KK_UI_ALARMS:
        update_alarm_screen();
        lv_scr_load(s_scr_alarms);
        break;
    case KK_UI_WEATHER:
        update_weather_screen();
        lv_scr_load(s_scr_weather);
        break;
    case KK_UI_FX:
        update_fx_screen();
        lv_scr_load(s_scr_fx);
        break;
    case KK_UI_SETUP:
        update_setup_screen();
        lv_scr_load(s_scr_setup);
        break;
    default:
        break;
    }
}

kk_ui_screen_t kk_ui_current_screen(void)
{
    return s_screen;
}

bool kk_ui_ready(void)
{
    return s_ui_ready;
}

void kk_ui_refresh(void)
{
    if (!s_ui_ready) {
        return;
    }
    if (!kk_display_lock(200)) {
        atomic_store(&s_refresh_pending, true);
        return;
    }
    atomic_store(&s_refresh_pending, false);
    /* A settings save from the web page should be visible right away. */
    screen_wake();
    theme_load();
    lv_obj_set_style_bg_color(s_scr_boot, s_pal.bg, 0);
    lv_obj_set_style_bg_color(s_scr_clock, s_pal.bg, 0);
    lv_obj_set_style_bg_color(s_scr_alarms, s_pal.bg, 0);
    lv_obj_set_style_bg_color(s_scr_weather, s_pal.bg, 0);
    lv_obj_set_style_bg_color(s_scr_fx, s_pal.bg, 0);
    lv_obj_set_style_bg_color(s_scr_setup, s_pal.bg, 0);
    lv_obj_set_style_bg_color(s_ring, s_pal.bg, 0);
    lv_obj_set_style_bg_color(s_ticker, s_pal.bg, 0);
    lv_obj_set_style_bg_color(s_ticker_line, s_pal.line, 0);

    lv_obj_set_style_text_color(s_boot_brand, s_pal.text, 0);
    lv_obj_set_style_text_color(s_boot_gen, s_pal.accent, 0);
    lv_obj_set_style_bg_color(s_boot_line, s_pal.accent, 0);
    lv_obj_set_style_text_color(s_boot_version, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_boot_build, s_pal.muted, 0);

    lv_obj_set_style_text_color(s_clock_time, s_pal.digits, 0);
    lv_obj_set_style_text_color(s_clock_bell, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_clock_battery_text, s_pal.muted, 0);
    lv_obj_set_style_bg_color(s_clock_rule, s_pal.line, 0);
    lv_obj_set_style_text_color(s_clock_brand, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_clock_net, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_clock_date, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_clock_ampm, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_ticker_label, s_pal.text, 0);
    lv_obj_set_style_text_color(s_tg_from, s_pal.text, 0);
    lv_obj_set_style_text_color(s_tg_time, s_pal.digits, 0);

    lv_obj_set_style_text_color(s_alarm_title, s_pal.accent, 0);
    lv_obj_set_style_text_color(s_alarm_hint, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_alarm_empty, s_pal.muted, 0);
    lv_obj_set_style_bg_color(s_alarm_rule, s_pal.line, 0);
    for (int i = 0; i < ALARM_ROWS; i++) {
        lv_obj_set_style_bg_color(s_alarm_rows[i], s_pal.panel, 0);
        lv_obj_set_style_bg_color(s_alarm_bar[i], s_pal.accent, 0);
        lv_obj_set_style_text_color(s_alarm_sub[i], s_pal.text, 0);
    }

    lv_obj_set_style_text_color(s_wx_title, s_pal.accent, 0);
    lv_obj_set_style_text_color(s_wx_city, s_pal.text, 0);
    lv_obj_set_style_text_color(s_wx_unit, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_wx_empty, s_pal.text, 0);
    lv_obj_set_style_text_color(s_wx_drop, s_pal.accent, 0);
    lv_obj_set_style_bg_color(s_wx_rule, s_pal.line, 0);
    lv_obj_set_style_bg_color(s_wx_forecast_rule, s_pal.line, 0);
    lv_obj_set_style_text_color(s_wx_temp, s_pal.text, 0);
    lv_obj_set_style_text_color(s_wx_cond, s_pal.text, 0);
    for (int i = 0; i < 2; i++) {
        lv_obj_set_style_text_color(s_wx_stats[i], s_pal.muted, 0);
    }
    for (int i = 0; i < 3; i++) {
        lv_obj_set_style_text_color(s_wx_day_name[i], s_pal.muted, 0);
        lv_obj_set_style_text_color(s_wx_day_temp[i], s_pal.text, 0);
    }

    lv_obj_set_style_bg_color(s_fx_rule, s_pal.line, 0);
    lv_obj_set_style_bg_color(s_fx_divider, s_pal.line, 0);
    lv_obj_set_style_text_color(s_fx_page, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_fx_empty, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_fx_updated, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_fx_base, s_pal.text, 0);
    lv_obj_set_style_text_color(s_fx_quote, s_pal.accent, 0);
    lv_obj_set_style_text_color(s_fx_rate, s_pal.text, 0);

    lv_obj_set_style_text_color(s_setup_title, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_setup_counter, s_pal.accent, 0);
    lv_obj_set_style_text_color(s_setup_next, s_pal.accent, 0);
    lv_obj_set_style_text_color(s_setup_heading, s_pal.text, 0);
    lv_obj_set_style_text_color(s_setup_primary, s_pal.text, 0);
    lv_obj_set_style_text_color(s_setup_secondary_cap, s_pal.muted, 0);
    lv_obj_set_style_text_color(s_setup_secondary, s_pal.text, 0);
    lv_obj_set_style_text_color(s_setup_ap_ip, s_pal.text, 0);
    lv_obj_set_style_text_color(s_setup_code, s_pal.accent, 0);
    lv_obj_set_style_bg_color(s_setup_rule, s_pal.line, 0);
    lv_obj_set_style_bg_color(s_setup_code_card, s_pal.panel, 0);

    lv_obj_set_style_text_color(s_ring_title, s_pal.accent, 0);
    lv_obj_set_style_text_color(s_ring_time, s_pal.accent, 0);
    lv_obj_set_style_text_color(s_ring_label, s_pal.text, 0);
    lv_obj_set_style_text_color(s_ring_hint, s_pal.muted, 0);

    const char *brand = kk_i18n_get(KK_STR_BOOT_BRAND);
    lv_label_set_text(s_boot_brand, brand);
    lv_label_set_text_fmt(s_clock_brand, "%s 2.0", brand);
    char boot_info[64];
    fmt1(boot_info, sizeof(boot_info), kk_i18n_get(KK_STR_BOOT_FIRMWARE), "{version}", kk_version());
    lv_label_set_text(s_boot_version, boot_info);
    fmt1(boot_info, sizeof(boot_info), kk_i18n_get(KK_STR_BOOT_BUILD), "{date}", kk_build_date());
    lv_label_set_text(s_boot_build, boot_info);
    lv_label_set_text(s_alarm_title, kk_i18n_get(KK_STR_ALARM_TITLE));
    lv_label_set_text(s_alarm_hint, kk_i18n_get(KK_STR_HINT_ALARM));
    lv_label_set_text(s_wx_title, kk_i18n_get(KK_STR_WEATHER_TITLE));
    lv_label_set_text(s_alarm_empty, kk_i18n_get(KK_STR_ALARM_EMPTY));
    lv_label_set_text(s_ring_title, kk_i18n_get(KK_STR_ALARM_RINGING_TITLE));
    lv_label_set_text(s_ring_hint, kk_i18n_get(KK_STR_HINT_RING));

    lv_coord_t w1 = lv_txt_get_width(brand, (uint32_t)strlen(brand), kk_fonts_brand33(), 0, LV_TEXT_FLAG_NONE);
    lv_coord_t w2 = lv_txt_get_width(" 2.0", 4, kk_fonts_brand33(), 0, LV_TEXT_FLAG_NONE);
    lv_coord_t x = (W - (w1 + w2)) / 2;
    lv_obj_set_pos(s_boot_brand, x, 26);
    lv_obj_set_pos(s_boot_gen, x + w1, 26);
    lv_obj_set_pos(s_boot_line, x, 66);
    lv_obj_set_size(s_boot_line, w1 + w2, 2);

    kk_settings_t cfg;
    kk_settings_copy(&cfg);
    kk_display_set_brightness(cfg.brightness);

    update_battery();
    update_clock_screen();
    update_alarm_screen();
    update_weather_screen();
    update_fx_screen();
    update_setup_screen();
    update_ring_overlay();
    kk_display_unlock();
}

void kk_ui_alarm_changed(void)
{
    if (!s_ui_ready) {
        return;
    }
    if (!kk_display_lock(100)) {
        return;
    }
    if (kk_alarm_is_ringing(NULL, NULL, 0, NULL)) {
        screen_wake();
    }
    update_ring_overlay();
    update_alarm_screen();
    if (s_screen == KK_UI_CLOCK) {
        update_clock_screen();
    }
    kk_display_unlock();
}

void kk_ui_content_changed(void)
{
    if (!s_ui_ready) {
        return;
    }
    if (!kk_display_lock(100)) {
        return;
    }
    switch (s_screen) {
    case KK_UI_WEATHER:
        update_weather_screen();
        break;
    case KK_UI_FX:
        update_fx_screen();
        break;
    case KK_UI_CLOCK:
        update_clock_screen();
        break;
    default:
        break;
    }
    kk_display_unlock();
}

void kk_ui_telegram_state(bool connected)
{
    s_tg_connected = connected; /* the blink timer applies it within 400 ms */
}

int kk_ui_telegram_unread(void)
{
    return s_tg_count;
}

/* Drops characters the UI font cannot draw (emoji, exotic scripts) so the
 * clock shows a space instead of LVGL's placeholder rectangle. */
static void ui_text_sanitize(char *dst, size_t dst_len, const char *src, const lv_font_t *font)
{
    size_t o = 0;
    uint32_t offset = 0;
    while (src[offset] && o + 4 < dst_len) {
        uint32_t start = offset;
        uint32_t codepoint = _lv_txt_encoded_next(src, &offset);
        if (codepoint < 0x20 && codepoint != '\n' && codepoint != '\t') {
            continue;
        }
        lv_font_glyph_dsc_t glyph;
        if (!lv_font_get_glyph_dsc(font, &glyph, codepoint, 0)) {
            if (o > 0 && dst[o - 1] != ' ') {
                dst[o++] = ' ';
            }
            continue;
        }
        memcpy(dst + o, src + start, offset - start);
        o += offset - start;
    }
    dst[o] = '\0';
}

bool kk_ui_telegram_test(const char *sender, const char *text)
{
    if (!s_ui_ready || !s_scr_clock || !kk_display_lock(200)) {
        return false;
    }
    tg_msg_t m;
    memset(&m, 0, sizeof(m));
    ui_text_sanitize(m.sender, sizeof(m.sender), sender && sender[0] ? sender : "Telegram",
                     kk_fonts_ui12());
    ui_text_sanitize(m.text, sizeof(m.text), text ? text : "", kk_fonts_message48());
    for (char *p = m.text; *p; p++) {
        if (*p == '\n' || *p == '\r' || *p == '\t') {
            *p = ' ';
        }
    }
    bool shown = s_booted && !s_tg_active && !kk_alarm_is_ringing(NULL, NULL, 0, NULL) && m.text[0];
    if (shown) {
        tg_show(&m, false);
    }
    kk_display_unlock();
    return shown;
}

bool kk_ui_telegram_message(const char *sender, const char *text, int64_t epoch)
{
    if (!s_ui_ready || !s_scr_clock || !s_tg_msgs || !kk_display_lock(200)) {
        return false;
    }
    tg_store_add(sender, text, epoch);
    tg_play_pending();
    kk_display_unlock();
    return true;
}

void kk_ui_handle_button(kk_button_id_t id, kk_button_event_t event)
{
    if (!s_ui_ready) {
        return;
    }
    const button_event_t message = {id, event};
    xQueueSend(s_buttons, &message, 0);
}

static void handle_button(kk_button_id_t id, kk_button_event_t event)
{
    if (!s_booted) {
        return;
    }
    if (s_swallow_hold[id]) {
        s_swallow_hold[id] = false;
        if (event == KK_BTN_EVENT_HOLD) {
            return;
        }
    }
    if (s_dark) {
        /* The press that wakes the screen does nothing else. */
        screen_wake();
        s_swallow_hold[id] = event == KK_BTN_EVENT_LONG;
        return;
    }
    s_last_input = lv_tick_get();
    s_menu_activity = lv_tick_get();
    uint8_t ring_id = 0;
    bool ringing = kk_alarm_is_ringing(&ring_id, NULL, 0, NULL);

    if (ringing) {
        if (id == KK_BTN_FRONT && event == KK_BTN_EVENT_SHORT) {
            kk_alarm_t a;
            if (kk_alarm_get(ring_id, &a)) {
                kk_alarm_snooze(ring_id, a.snooze_min);
            }
        } else if (event == KK_BTN_EVENT_LONG) {
            kk_alarm_stop();
        } else if (id == KK_BTN_SIDE) {
            kk_alarm_stop();
        }
        return;
    }

    if (id == KK_BTN_FRONT && s_tg_active) {
        if (event == KK_BTN_EVENT_HOLD) {
            tg_manual_clear();
            return;
        }
        if (event == KK_BTN_EVENT_SHORT) {
            if (s_tg_manual) {
                tg_manual_next();
            } else {
                tg_stop(); /* take over the automatic pass */
                tg_manual_start();
            }
            return;
        }
        if (event == KK_BTN_EVENT_LONG) {
            return; /* the 0.6 s press is not used while browsing messages */
        }
    }
    if (id == KK_BTN_FRONT && event == KK_BTN_EVENT_SHORT && !s_tg_active &&
        s_screen == KK_UI_CLOCK) {
        tg_manual_start(); /* no-op when there is no message stored */
        return;
    }
    if (s_tg_active && id == KK_BTN_SIDE) {
        tg_stop(); /* leave the message and let the screen switch below run */
    }

    if (id == KK_BTN_SIDE) {
        if (event == KK_BTN_EVENT_SHORT) {
            kk_ui_show_screen((kk_ui_screen_t)((s_screen + 1) % KK_UI_SCREEN_COUNT));
        } else if (event == KK_BTN_EVENT_LONG) {
            kk_ui_show_screen((kk_ui_screen_t)((s_screen + KK_UI_SCREEN_COUNT - 1) % KK_UI_SCREEN_COUNT));
        }
    } else if (id == KK_BTN_FRONT) {
        if (s_screen == KK_UI_SETUP && event == KK_BTN_EVENT_SHORT) {
            s_setup_page++;
            update_setup_screen();
        } else if (s_screen == KK_UI_ALARMS && event == KK_BTN_EVENT_SHORT) {
            s_alarm_sel++;
            update_alarm_screen();
        } else if (s_screen == KK_UI_FX && event == KK_BTN_EVENT_SHORT) {
            s_fx_index++;
            update_fx_screen();
        }
    }
}
