/* Kukushka 2.0 - alarm model, pure logic (host-testable, no ESP-IDF) */
#ifndef KK_ALARM_LOGIC_H
#define KK_ALARM_LOGIC_H

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KK_ALARM_MAX 16
#define KK_ALARM_LABEL_MAX 24
#define KK_ALARM_DAYS_ALL 0x7F

/* days: bit 0 = Sunday .. bit 6 = Saturday. 0 means a one-shot alarm that
 * fires at the next occurrence and disables itself afterwards. */
typedef struct {
    uint8_t id;
    uint8_t hour;
    uint8_t minute;
    uint8_t days;
    bool enabled;
    char label[KK_ALARM_LABEL_MAX + 1];
    uint8_t snooze_min;
    uint8_t melody;
} kk_alarm_t;

/* Volatile per-alarm scheduler state kept by the service (never persisted). */
typedef struct {
    time_t pending_since;  /* epoch seconds when queued; 0 when idle */
    time_t snooze_until;   /* epoch seconds; 0 when no snooze is armed */
    int64_t last_fire_min; /* epoch minute of the last scheduled ring; 0 = never */
} kk_alarm_sched_t;

/* Result of one scheduler tick for one alarm. */
typedef enum {
    KK_ALARM_FIRE_NONE = 0,
    KK_ALARM_FIRE_SNOOZE,           /* an armed snooze elapsed: ring again */
    KK_ALARM_FIRE_SCHEDULE,         /* scheduled minute reached: ring */
    KK_ALARM_FIRE_SCHEDULE_ONESHOT, /* scheduled ring that disabled a one-shot */
} kk_alarm_fire_t;

/* Decides what the 500 ms scheduler should do with one alarm now.
 * An armed snooze is evaluated BEFORE the enabled gate, so a one-shot alarm
 * that disabled itself when it first fired still rings again after snoozing.
 * Mutates st (clears an elapsed snooze, records the fire minute) and *a
 * (disables a one-shot on its scheduled fire). Call under the alarm mutex. */
kk_alarm_fire_t kk_alarm_fire_check(kk_alarm_t *a, kk_alarm_sched_t *st,
                                    const struct tm *now, time_t now_epoch);

/* Seconds until this alarm next fires, counting an armed snooze; 0 when due
 * now (including an elapsed-but-not-yet-processed snooze), -1 when the alarm
 * cannot fire (disabled and not snoozed). */
long kk_alarm_next_delay(const kk_alarm_t *a, const kk_alarm_sched_t *st,
                         const struct tm *now, time_t now_epoch);

/* Drops an armed snooze but keeps the fire-minute memory, so stopping a ring
 * in the same minute cannot immediately ring the same alarm again. */
void kk_alarm_sched_clear_snooze(kk_alarm_sched_t *st);

/* Forgets all volatile scheduling state for an id (remove/disable/edit/add). */
void kk_alarm_sched_reset(kk_alarm_sched_t *st);

/* Fills out[] with weekday indices (0=Sun..6=Sat), returns count. */
int kk_alarm_days_to_list(uint8_t mask, uint8_t out[7]);

/* "Every day", "Mon-Fri", "Weekend" or "-" — a UI hint, not translated. */
const char *kk_alarm_days_hint(uint8_t mask);

/* Returns day offset (0..7) of the next occurrence, or -1 when disabled.
 * If the alarm is due in the current minute, offset 0 is returned and
 * out->tm_sec is set to 0. */
int kk_alarm_next_tm(const kk_alarm_t *a, const struct tm *now, struct tm *out);

/* Seconds until the next occurrence; 0 when due now, -1 when disabled. */
long kk_alarm_seconds_until(const kk_alarm_t *a, const struct tm *now);

/* True when the local minute matches and the weekday is enabled. */
bool kk_alarm_due(const kk_alarm_t *a, const struct tm *now);

/* Validates user input. Returns false for out-of-range values. */
bool kk_alarm_valid(const kk_alarm_t *a);

#ifdef __cplusplus
}
#endif

#endif /* KK_ALARM_LOGIC_H */
