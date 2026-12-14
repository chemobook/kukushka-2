#include "kk_alarm_logic.h"

#include <string.h>

int kk_alarm_days_to_list(uint8_t mask, uint8_t out[7])
{
    int n = 0;
    for (int d = 0; d < 7; d++) {
        if (mask & (1u << d)) {
            if (out) {
                out[n] = (uint8_t)d;
            }
            n++;
        }
    }
    return n;
}

const char *kk_alarm_days_hint(uint8_t mask)
{
    if (mask == KK_ALARM_DAYS_ALL || mask == 0) {
        return mask == 0 ? "ONCE" : "EVERY DAY";
    }
    if (mask == 0x3E) { /* Mon..Fri */
        return "MON-FRI";
    }
    if (mask == 0x41) { /* Sun + Sat */
        return "WEEKEND";
    }
    return "CUSTOM";
}

int kk_alarm_next_tm(const kk_alarm_t *a, const struct tm *now, struct tm *out)
{
    if (!a || !now || !a->enabled) {
        return -1;
    }
    const int target = a->hour * 60 + a->minute;
    const int current = now->tm_hour * 60 + now->tm_min;

    for (int d = 0; d < 8; d++) {
        int wday = (now->tm_wday + d) % 7;
        bool day_ok = (a->days == 0) ? true : ((a->days & (1u << wday)) != 0);
        if (!day_ok) {
            continue;
        }
        if (d == 0 && target < current) {
            continue;
        }
        struct tm cand = *now;
        cand.tm_mday += d;
        cand.tm_hour = a->hour;
        cand.tm_min = a->minute;
        cand.tm_sec = 0;
        cand.tm_isdst = -1;
        /* mktime normalizes the date and applies DST for the target day */
        time_t t = mktime(&cand);
        if (t == (time_t)-1 || cand.tm_hour != a->hour || cand.tm_min != a->minute) {
            continue;
        }
        if (out) {
            *out = cand;
        }
        return d;
    }
    return -1;
}

long kk_alarm_seconds_until(const kk_alarm_t *a, const struct tm *now)
{
    struct tm next;
    if (kk_alarm_next_tm(a, now, &next) < 0) {
        return -1;
    }
    struct tm current = *now;
    time_t from = mktime(&current);
    time_t to = mktime(&next);
    if (from == (time_t)-1 || to == (time_t)-1) {
        return -1;
    }
    return to > from ? (long)difftime(to, from) : 0;
}

bool kk_alarm_due(const kk_alarm_t *a, const struct tm *now)
{
    if (!a || !now || !a->enabled) {
        return false;
    }
    if (a->hour != now->tm_hour || a->minute != now->tm_min) {
        return false;
    }
    if (a->days == 0) {
        return true;
    }
    return (a->days & (1u << now->tm_wday)) != 0;
}

kk_alarm_fire_t kk_alarm_fire_check(kk_alarm_t *a, kk_alarm_sched_t *st,
                                    const struct tm *now, time_t now_epoch)
{
    if (!a || !st || !now) {
        return KK_ALARM_FIRE_NONE;
    }
    /* An armed snooze outranks the enabled flag: a one-shot disables itself on
     * its first fire, but it must still ring once the snooze elapses. */
    if (st->snooze_until > 0) {
        if (now_epoch < st->snooze_until) {
            return KK_ALARM_FIRE_NONE;
        }
        st->snooze_until = 0;
        return KK_ALARM_FIRE_SNOOZE;
    }
    if (!a->enabled || !kk_alarm_due(a, now)) {
        return KK_ALARM_FIRE_NONE;
    }
    /* One ring per minute even when the task ticks several times inside it. */
    int64_t now_min = (int64_t)(now_epoch / 60);
    if (st->last_fire_min == now_min) {
        return KK_ALARM_FIRE_NONE;
    }
    st->last_fire_min = now_min;
    if (a->days == 0) {
        a->enabled = false;
        return KK_ALARM_FIRE_SCHEDULE_ONESHOT;
    }
    return KK_ALARM_FIRE_SCHEDULE;
}

long kk_alarm_next_delay(const kk_alarm_t *a, const kk_alarm_sched_t *st,
                         const struct tm *now, time_t now_epoch)
{
    if (!a || !now) {
        return -1;
    }
    if (st && st->pending_since > 0) {
        return 0;
    }
    /* A snoozed alarm is due at its snooze time even when disabled. */
    if (st && st->snooze_until > 0) {
        if (st->snooze_until > now_epoch) {
            return (long)(st->snooze_until - now_epoch);
        }
        return 0;
    }
    if (!a->enabled) {
        return -1;
    }
    return kk_alarm_seconds_until(a, now);
}

void kk_alarm_sched_clear_snooze(kk_alarm_sched_t *st)
{
    if (!st) {
        return;
    }
    st->snooze_until = 0;
}

void kk_alarm_sched_reset(kk_alarm_sched_t *st)
{
    if (!st) {
        return;
    }
    st->snooze_until = 0;
    st->last_fire_min = 0;
    st->pending_since = 0;
}

bool kk_alarm_valid(const kk_alarm_t *a)
{
    if (!a) {
        return false;
    }
    if (a->hour > 23 || a->minute > 59) {
        return false;
    }
    if (a->days & ~KK_ALARM_DAYS_ALL) {
        return false;
    }
    if (a->snooze_min < 1 || a->snooze_min > 30) {
        return false;
    }
    if (a->melody > 2) {
        return false;
    }
    size_t len = strnlen(a->label, KK_ALARM_LABEL_MAX + 1);
    return len <= KK_ALARM_LABEL_MAX;
}
