/* Kukushka 2.0 - Telegram bot link (long polling, messages on screen) */
#ifndef KK_TELEGRAM_H
#define KK_TELEGRAM_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KK_TG_USERNAME_MAX 33
#define KK_TG_SENDER_MAX 33
#define KK_TG_ERROR_MAX 80
#define KK_TG_PREVIEW_MAX 97

typedef struct {
    bool enabled;   /* bot is configured and the polling task is active */
    bool token_set;
    bool connected; /* the last getMe/getUpdates call succeeded */
    char bot_username[KK_TG_USERNAME_MAX];
    char last_error[KK_TG_ERROR_MAX];
    char last_sender[KK_TG_SENDER_MAX];
    char last_text[KK_TG_PREVIEW_MAX];
    int64_t last_message_epoch;
    long long last_chat;
    /* The last message that was dropped because the allowlist did not match.
     * The web page uses it to show the chat id the user has to add. */
    char ignored_sender[KK_TG_SENDER_MAX];
    long long ignored_chat;
} kk_telegram_status_t;

/* Creates the polling task; safe to call before Wi-Fi is up. */
esp_err_t kk_telegram_init(void);

/* Marks the configuration dirty and wakes the polling task. Non-blocking: the
 * task applies the new token/allowlist/sound/style between getUpdates calls,
 * so the change is live within one poll window (TG_POLL_SECONDS) and forces a
 * fresh getMe so the web page sees the link state. */
void kk_telegram_config_changed(void);

void kk_telegram_status(kk_telegram_status_t *out);

/* Shows a sample message on the clock (the web "Show test message" button). */
void kk_telegram_test_message(void);

/* Plays the configured notification melody (the web "Test sound" button). */
void kk_telegram_sound_test(void);

#ifdef __cplusplus
}
#endif

#endif /* KK_TELEGRAM_H */
