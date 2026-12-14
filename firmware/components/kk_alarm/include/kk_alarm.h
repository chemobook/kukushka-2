/* Kukushka 2.0 - alarm service: storage, scheduler, snooze */
#ifndef KK_ALARM_H
#define KK_ALARM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"
#include "kk_alarm_logic.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*kk_alarm_event_cb_t)(void);

esp_err_t kk_alarm_init(void);

/* Starts the 500 ms scheduler task (call once). */
void kk_alarm_start(void);

/* Called from the alarm task on ring/stop/list change. */
void kk_alarm_set_event_cb(kk_alarm_event_cb_t cb);

int kk_alarm_count(void);
/* Copies up to max alarms sorted by time. Returns the count copied. */
int kk_alarm_snapshot(kk_alarm_t *out, int max);
bool kk_alarm_get(uint8_t id, kk_alarm_t *out);

esp_err_t kk_alarm_add(const kk_alarm_t *in, uint8_t *out_id);
esp_err_t kk_alarm_update(uint8_t id, const kk_alarm_t *in);
esp_err_t kk_alarm_remove(uint8_t id);
esp_err_t kk_alarm_set_enabled(uint8_t id, bool enabled);

/* Nearest alarm (including an active snooze, even for a disabled one-shot
 * that already fired). Returns false when none. `in_seconds` is the delay
 * until it fires; 0 when it is due now. */
bool kk_alarm_next(const struct tm *now, kk_alarm_t *out, long *in_seconds);

bool kk_alarm_is_ringing(uint8_t *out_id, char *label, size_t label_len, bool *snoozed);
esp_err_t kk_alarm_stop(void);
/* Snoozes a ringing alarm; a one-shot keeps its disabled state but rings once
 * more when the snooze elapses. Stop/remove/disable/edit cancel any snooze. */
esp_err_t kk_alarm_snooze(uint8_t id, int minutes);
esp_err_t kk_alarm_test(uint8_t id);

/* Remaining snooze time in seconds, 0 when not snoozed. */
long kk_alarm_snooze_left(uint8_t id);

#ifdef __cplusplus
}
#endif

#endif /* KK_ALARM_H */
