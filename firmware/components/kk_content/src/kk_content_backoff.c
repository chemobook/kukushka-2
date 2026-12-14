/* Kukushka 2.0 - content fetch scheduling/backoff (no ESP-IDF dependencies). */
#include "kk_content_backoff.h"

#include <stdint.h>

/* Guard against a bogus/zero configured interval: the schedule must never be
 * able to make a source due immediately on every wake-up. */
static uint32_t normalize_interval(uint32_t interval_sec)
{
    return interval_sec < KK_BACKOFF_BASE_SEC ? KK_BACKOFF_BASE_SEC : interval_sec;
}

uint32_t kk_backoff_cap_sec(uint32_t interval_sec)
{
    uint32_t cap = normalize_interval(interval_sec);
    return cap < KK_BACKOFF_CAP_SEC ? cap : KK_BACKOFF_CAP_SEC;
}

uint32_t kk_backoff_delay_sec(uint32_t failure_count, uint32_t interval_sec)
{
    if (failure_count == 0) {
        return 0;
    }
    uint32_t cap = kk_backoff_cap_sec(interval_sec);
    uint32_t delay = KK_BACKOFF_BASE_SEC;
    /* Doubling loop instead of a shift: overflow safe for any failure count,
     * and it stops as soon as the cap is reached (a handful of iterations). */
    for (uint32_t i = 1; i < failure_count && delay < cap; i++) {
        if (delay > cap / 2) {
            delay = cap;
            break;
        }
        delay *= 2;
    }
    return delay < cap ? delay : cap;
}

void kk_schedule_success(kk_fetch_schedule_t *s, time_t now, uint32_t interval_sec)
{
    if (!s) {
        return;
    }
    s->failure_count = 0;
    s->next_retry_epoch = 0;
    s->next_due_epoch = now + (time_t)normalize_interval(interval_sec);
}

void kk_schedule_failure(kk_fetch_schedule_t *s, time_t now, uint32_t interval_sec)
{
    if (!s) {
        return;
    }
    if (s->failure_count < UINT32_MAX) {
        s->failure_count++;
    }
    uint32_t delay = kk_backoff_delay_sec(s->failure_count, interval_sec);
    s->next_retry_epoch = now + (time_t)delay;
}

void kk_schedule_force(kk_fetch_schedule_t *s)
{
    if (!s) {
        return;
    }
    s->next_due_epoch = 0;
    s->next_retry_epoch = 0;
}

bool kk_schedule_due(const kk_fetch_schedule_t *s, time_t now)
{
    if (!s) {
        return false;
    }
    if (s->next_retry_epoch != 0) {
        /* A failed source only becomes due when its backoff delay elapsed. */
        return now >= s->next_retry_epoch;
    }
    return s->next_due_epoch == 0 || now >= s->next_due_epoch;
}

time_t kk_schedule_next(const kk_fetch_schedule_t *s)
{
    if (!s) {
        return 0;
    }
    if (s->next_retry_epoch != 0) {
        return s->next_retry_epoch;
    }
    return s->next_due_epoch;
}

uint32_t kk_schedule_wait_ms(const kk_fetch_schedule_t *const *schedules, size_t count,
                             time_t now, uint32_t max_wait_ms)
{
    uint32_t wait = max_wait_ms;
    if (!schedules) {
        return wait;
    }
    for (size_t i = 0; i < count; i++) {
        time_t next = kk_schedule_next(schedules[i]);
        if (next == 0 || next <= now) {
            return 0;
        }
        uint64_t delta_ms = (uint64_t)(next - now) * 1000u;
        if (delta_ms < (uint64_t)wait) {
            wait = (uint32_t)delta_ms;
        }
    }
    return wait;
}
