/* Kukushka 2.0 - content fetch scheduling and failure backoff.
 *
 * Pure C11 helper with no ESP-IDF dependencies: the fetch task keeps one
 * kk_fetch_schedule_t per content source and asks this module when the source
 * is due, how long to wait and how long to postpone a retry after a failure.
 *
 * Backoff policy for a failed source:
 *   delay(n) = min(60 s * 2^(n-1), min(configured interval, 30 min))
 * where n is the number of consecutive failures. A success resets n to 0.
 * The schedule is epoch based, so a wake-up that happens early (for example a
 * Wi-Fi status re-check) can never start a request before the delay elapsed.
 */
#ifndef KK_CONTENT_BACKOFF_H
#define KK_CONTENT_BACKOFF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* First retry delay after a failure. */
#define KK_BACKOFF_BASE_SEC 60u
/* Hard cap on the retry delay, regardless of the configured interval. */
#define KK_BACKOFF_CAP_SEC (30u * 60u)

/* Per-source fetch schedule. Owned by the single content task; all times are
 * wall-clock epochs (time_t). */
typedef struct {
    time_t next_due_epoch;   /* next regular (interval) attempt; 0 = as soon as possible */
    time_t next_retry_epoch; /* earliest retry after a failure; 0 = no retry pending */
    uint32_t failure_count;  /* consecutive failures since the last success */
} kk_fetch_schedule_t;

/* Cap applied to the exponential retry delay for the configured interval.
 * Never below KK_BACKOFF_BASE_SEC and never above KK_BACKOFF_CAP_SEC. */
uint32_t kk_backoff_cap_sec(uint32_t interval_sec);

/* Retry delay for the given consecutive failure count (1 = first failure).
 * Returns 0 for failure_count == 0 and always within [base, cap]. */
uint32_t kk_backoff_delay_sec(uint32_t failure_count, uint32_t interval_sec);

/* Record a successful fetch: clear the failure count and schedule the next
 * regular attempt one interval later. */
void kk_schedule_success(kk_fetch_schedule_t *s, time_t now, uint32_t interval_sec);

/* Record a failed fetch: bump the failure count and schedule the next retry
 * with the exponential backoff delay. The next regular attempt is not moved;
 * the retry gates it. */
void kk_schedule_failure(kk_fetch_schedule_t *s, time_t now, uint32_t interval_sec);

/* Explicit user refresh (web UI / config save): make the source due now and
 * drop any pending retry. This is a one-shot action, not a retry loop; a
 * failure after it is scheduled by kk_schedule_failure() as usual. */
void kk_schedule_force(kk_fetch_schedule_t *s);

/* True when the source should be fetched now. */
bool kk_schedule_due(const kk_fetch_schedule_t *s, time_t now);

/* Earliest epoch at which the source becomes due; 0 means "as soon as
 * possible" (never fetched). */
time_t kk_schedule_next(const kk_fetch_schedule_t *s);

/* Milliseconds until the nearest source is due, rounded down and clamped to
 * [0, max_wait_ms]. Returns 0 when a source is due now or when the list is
 * empty of pending work. The caller sleeps this long (and ulTaskNotifyTake()
 * still lets an explicit refresh cut the wait short). */
uint32_t kk_schedule_wait_ms(const kk_fetch_schedule_t *const *schedules, size_t count,
                             time_t now, uint32_t max_wait_ms);

#ifdef __cplusplus
}
#endif

#endif /* KK_CONTENT_BACKOFF_H */
