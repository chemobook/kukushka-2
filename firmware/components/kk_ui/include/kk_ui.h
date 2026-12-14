/* Kukushka 2.0 - screen manager: boot, clock, alarms, setup, ring overlay */
#ifndef KK_UI_H
#define KK_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "kk_board.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    KK_UI_CLOCK = 0,
    KK_UI_ALARMS,
    KK_UI_WEATHER,
    KK_UI_FX,
    KK_UI_SETUP,
    KK_UI_SCREEN_COUNT,
} kk_ui_screen_t;

esp_err_t kk_ui_init(void);

/* Shows the wordmark for ~2 s, then the clock. */
void kk_ui_show_boot(void);

void kk_ui_show_screen(kk_ui_screen_t screen);

/* Re-reads settings (language, theme, formats) and repaints. */
void kk_ui_refresh(void);

/* Ringing state changed from any task. */
void kk_ui_alarm_changed(void);

/* Content (news/weather/FX) changed from the content task. */
void kk_ui_content_changed(void);

/* An incoming Telegram message: play it inside the clock screen. */
bool kk_ui_telegram_message(const char *sender, const char *text, int64_t epoch);

/* Bot connection state changed; toggles the Telegram marker in the clock bar. */
void kk_ui_telegram_state(bool connected);

/* Number of stored (unread) messages, newest first. */
int kk_ui_telegram_unread(void);

/* Plays a preview message without storing it. */
bool kk_ui_telegram_test(const char *sender, const char *text);

void kk_ui_handle_button(kk_button_id_t id, kk_button_event_t event);

kk_ui_screen_t kk_ui_current_screen(void);

/* True once every screen exists and LVGL may be touched. False when the display
 * failed to initialise; the public kk_ui_* callers are safe no-ops then. */
bool kk_ui_ready(void);

#ifdef __cplusplus
}
#endif

#endif /* KK_UI_H */
