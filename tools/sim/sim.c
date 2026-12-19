/* Host simulator for the Kukushka device screens.
 *
 * Builds the real firmware UI (kk_ui.c, fonts, translations) against LVGL 8.3
 * on the host, feeds it sample data and writes each screen as a PNG-ready
 * PPM. Nothing here runs on the device. See tools/sim/README.md.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "lvgl.h"
#include "freertos/queue.h"
#include "esp_timer.h"

#include "kk_alarm.h"
#include "kk_board.h"
#include "kk_clock.h"
#include "kk_content.h"
#include "kk_display.h"
#include "kk_i18n.h"
#include "kk_net.h"
#include "kk_settings.h"
#include "kk_ui.h"
#include "kk_version.h"

#define W 240
#define H 135

/* --- fake time ----------------------------------------------------------- */
static int64_t s_now_us;
int64_t esp_timer_get_time(void) { return s_now_us; }

/* --- queue --------------------------------------------------------------- */
struct sim_queue { size_t item; int len, head, count; unsigned char *buf; };
QueueHandle_t xQueueCreate(int len, size_t item)
{
    QueueHandle_t q = calloc(1, sizeof(*q));
    q->item = item; q->len = len; q->buf = calloc((size_t)len, item);
    return q;
}
BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait)
{
    (void)wait;
    if (q->count == q->len) return pdFALSE;
    memcpy(q->buf + ((q->head + q->count) % q->len) * q->item, item, q->item);
    q->count++;
    return pdTRUE;
}
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait)
{
    (void)wait;
    if (!q->count) return pdFALSE;
    memcpy(item, q->buf + q->head * q->item, q->item);
    q->head = (q->head + 1) % q->len; q->count--;
    return pdTRUE;
}

/* --- settings ------------------------------------------------------------ */
static kk_settings_t s_cfg;
static kk_content_cfg_t s_content;
const kk_settings_t *kk_settings_get(void) { return &s_cfg; }
void kk_settings_copy(kk_settings_t *out) { *out = s_cfg; }
void kk_settings_content_copy(kk_content_cfg_t *out) { *out = s_content; }

/* --- clock --------------------------------------------------------------- */
static struct tm s_tm;
bool kk_clock_is_set(void) { return true; }
void kk_clock_now_tm(struct tm *out) { *out = s_tm; }
int kk_clock_format_hm(char *buf, size_t n, const struct tm *tm, bool h24, bool seconds)
{
    int h = tm->tm_hour;
    if (!h24) { h %= 12; if (!h) h = 12; }
    return seconds ? snprintf(buf, n, "%d:%02d:%02d", h, tm->tm_min, tm->tm_sec)
                   : snprintf(buf, n, h24 ? "%02d:%02d" : "%d:%02d", h, tm->tm_min);
}
int kk_clock_format_date(char *buf, size_t n, const struct tm *tm)
{
    return snprintf(buf, n, "%s, %d %s", kk_i18n_weekday(tm->tm_wday), tm->tm_mday, kk_i18n_month(tm->tm_mon));
}
const char *kk_clock_ampm(const struct tm *tm) { return tm->tm_hour < 12 ? "AM" : "PM"; }

/* --- alarms -------------------------------------------------------------- */
static kk_alarm_t s_alarms[3] = {
    {.id = 1, .hour = 7, .minute = 0, .days = 0x3E, .enabled = true, .label = "Work", .snooze_min = 9},
    {.id = 2, .hour = 9, .minute = 30, .days = 0x41, .enabled = true, .label = "Weekend", .snooze_min = 9},
    {.id = 3, .hour = 22, .minute = 45, .days = 0, .enabled = false, .label = "Pills", .snooze_min = 5},
};
static bool s_ringing;
int kk_alarm_count(void) { return 3; }
int kk_alarm_snapshot(kk_alarm_t *out, int max) { int n = max < 3 ? max : 3; memcpy(out, s_alarms, sizeof(kk_alarm_t) * (size_t)n); return n; }
bool kk_alarm_get(uint8_t id, kk_alarm_t *out) { for (int i = 0; i < 3; i++) if (s_alarms[i].id == id) { *out = s_alarms[i]; return true; } return false; }
bool kk_alarm_is_ringing(uint8_t *id, char *label, size_t len, bool *snoozed)
{
    if (!s_ringing) return false;
    if (id) *id = 1;
    if (label) snprintf(label, len, "%s", s_alarms[0].label);
    if (snoozed) *snoozed = false;
    return true;
}
esp_err_t kk_alarm_stop(void) { return ESP_OK; }
esp_err_t kk_alarm_snooze(uint8_t id, int m) { (void)id; (void)m; return ESP_OK; }
bool kk_alarm_next(const struct tm *now, kk_alarm_t *out, long *in_s) { (void)now; *out = s_alarms[0]; if (in_s) *in_s = 8 * 3600; return true; }
long kk_alarm_snooze_left(uint8_t id) { (void)id; return 0; }

/* --- board / display ----------------------------------------------------- */
bool kk_board_battery(int *pct, bool *chg) { if (pct) *pct = 76; if (chg) *chg = false; return true; }
bool kk_board_on_battery(void) { return false; }
bool kk_display_lock(uint32_t t) { (void)t; return true; }
void kk_display_unlock(void) {}
esp_err_t kk_display_set_brightness(uint8_t p) { (void)p; return ESP_OK; }
void kk_display_set_dark(bool d) { (void)d; }
bool kk_display_is_dark(void) { return false; }

/* --- net ----------------------------------------------------------------- */
static kk_wifi_state_t s_net_state = KK_WIFI_CONNECTED;
void kk_net_status(kk_net_status_t *o)
{
    memset(o, 0, sizeof(*o));
    o->state = s_net_state;
    strcpy(o->ssid, "HomeNet"); strcpy(o->ip, "192.168.1.42"); o->rssi = -55;
    strcpy(o->ap_ssid, "Kukushka-F2F8"); strcpy(o->ap_ip, "192.168.4.1");
}

/* --- content ------------------------------------------------------------- */
uint32_t kk_content_news_revision(const kk_content_cfg_t *c) { (void)c; return 1; }
bool kk_content_next_headline(const kk_content_cfg_t *c, kk_news_t *out)
{
    (void)c;
    memset(out, 0, sizeof(*out));
    strcpy(out->title, getenv("SIM_HEADLINE") ? getenv("SIM_HEADLINE") : "Центробанк сохранил ключевую ставку на уровне 16%");
    strcpy(out->source, "lenta.ru");
    return true;
}
bool kk_content_weather(kk_weather_t *w)
{
    memset(w, 0, sizeof(*w));
    w->valid = true; strcpy(w->city, "Moscow"); w->temp = -4.6f; w->feels = -9.1f; w->humidity = 82; w->wind_kmh = 14; w->code = 71;
    const char *d[3] = {"2026-12-20", "2026-12-21", "2026-12-22"};
    int code[3] = {3, 61, 0}; float hi[3] = {-2, 1, -6}, lo[3] = {-7, -3, -12};
    for (int i = 0; i < 3; i++) { strcpy(w->days[i].date, d[i]); w->days[i].code = code[i]; w->days[i].tmax = hi[i]; w->days[i].tmin = lo[i]; }
    w->updated = 1766140000;
    return true;
}
bool kk_content_fx(kk_fx_t *fx)
{
    memset(fx, 0, sizeof(*fx));
    fx->valid = true; strcpy(fx->base, "USD"); fx->updated = 1766140000;
    const char *p[4] = {"USD/RUB", "USD/EUR", "BTC/USD", "ETH/USD"};
    double r[4] = {78.42, 0.9187, 94071.3, 3412.55}, ch[4] = {0.35, -0.0012, 1210.4, -41.2};
    for (int i = 0; i < 4; i++) { strcpy(fx->rates[i].pair, p[i]); fx->rates[i].rate = r[i]; fx->rates[i].change = ch[i]; }
    fx->count = 4;
    return true;
}

/* --- version ------------------------------------------------------------- */
const char *kk_version(void) { return "2.0.26"; }
const char *kk_build_date(void) { return "2026-12-19"; }
const char *kk_generation(void) { return "2.0"; }
const char *kk_git_desc(void) { return ""; }

/* --- display driver ------------------------------------------------------ */
static lv_color_t s_fb[W * H];
static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *a, lv_color_t *px)
{
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++)
            s_fb[y * W + x] = *px++;
    lv_disp_flush_ready(drv);
}

static void run_ms(int ms)
{
    for (int t = 0; t < ms; t += 5) {
        s_now_us += 5000;
        lv_tick_inc(5);
        lv_timer_handler();
    }
}

static void save(const char *dir, const char *name)
{
    lv_refr_now(NULL);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        uint16_t v = s_fb[i].full;
        unsigned char rgb[3] = {(unsigned char)(((v >> 11) & 31) * 255 / 31), (unsigned char)(((v >> 5) & 63) * 255 / 63),
                                (unsigned char)((v & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : ".";
    int theme = argc > 2 ? atoi(argv[2]) : 0;
    const char *lang = argc > 3 ? argv[3] : "ru";

    memset(&s_cfg, 0, sizeof(s_cfg));
    strcpy(s_cfg.device_name, "Kukushka"); strcpy(s_cfg.lang, lang); strcpy(s_cfg.tz, "Europe/Moscow");
    s_cfg.brightness = 40; s_cfg.theme = (uint8_t)theme; s_cfg.clock_format = 24;
    s_cfg.clock_font = (uint8_t)(getenv("SIM_FONT") ? atoi(getenv("SIM_FONT")) : 3);
    s_cfg.show_date = true; s_cfg.setup_done = true;
    strcpy(s_cfg.admin_pass, "K7M2QX9P"); strcpy(s_cfg.ap_pass, "R4TZ8WNA");
    s_cfg.tg_bg = 0x1E9BD7; s_cfg.tg_fg = 0xFFFFFF; s_cfg.tg_passes = 1; s_cfg.tg_speed_pct = 100; s_cfg.tg_text_px = 48;
    memset(&s_content, 0, sizeof(s_content));
    s_content.ticker_enabled = true; s_content.ticker_speed = 65; s_content.ticker_first_speed = 130;
    s_content.ticker_passes = 1; strcpy(s_content.fx_base, "USD"); strcpy(s_content.fx_pairs, "RUB,EUR,BTC,ETH");

    s_tm = (struct tm){.tm_year = 126, .tm_mon = 11, .tm_mday = 19, .tm_hour = 18, .tm_min = 42, .tm_sec = 7, .tm_wday = 6};

    kk_i18n_init();
    kk_i18n_set_lang(lang);

    lv_init();
    extern void kk_fonts_init(void);
    kk_fonts_init();
    static lv_disp_draw_buf_t buf;
    static lv_color_t b1[W * 40];
    lv_disp_draw_buf_init(&buf, b1, NULL, W * 40);
    static lv_disp_drv_t drv;
    lv_disp_drv_init(&drv);
    drv.hor_res = W; drv.ver_res = H; drv.flush_cb = flush_cb; drv.draw_buf = &buf;
    lv_disp_drv_register(&drv);

    if (kk_ui_init() != ESP_OK) { fprintf(stderr, "kk_ui_init failed\n"); return 1; }
    kk_ui_show_boot();
    run_ms(300);
    save(out, "boot");
    run_ms(2500);
    kk_ui_show_screen(KK_UI_CLOCK);
    run_ms(1100);
    save(out, "clock");
    run_ms(1500);
    save(out, "clock_ticker");
    kk_ui_show_screen(KK_UI_ALARMS); run_ms(1100); save(out, "alarms");
    kk_ui_show_screen(KK_UI_WEATHER); run_ms(1100); save(out, "weather");
    kk_ui_show_screen(KK_UI_FX); run_ms(1100); save(out, "rates");
    kk_ui_handle_button(KK_BTN_FRONT, KK_BTN_EVENT_SHORT); run_ms(100);
    kk_ui_handle_button(KK_BTN_FRONT, KK_BTN_EVENT_SHORT); run_ms(1100); save(out, "rates_btc");
    kk_ui_show_screen(KK_UI_SETUP); run_ms(1100); save(out, "setup");
    kk_ui_show_screen(KK_UI_CLOCK); run_ms(500);
    kk_ui_telegram_message("Анна", "Привет! Купи, пожалуйста, хлеб по дороге домой", 1766140000);
    run_ms(800); save(out, "telegram");
    return 0;
}
