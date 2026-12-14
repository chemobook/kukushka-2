/* Host tests for the portable content fetch scheduling/backoff helper.
 *
 * The helper has no ESP-IDF dependencies, so the exact retry schedule that
 * guards the "HTTPS request every 5 s" bug can be verified on the host:
 *
 *   cmake -S tests/host -B /tmp/t1-host && cmake --build /tmp/t1-host
 *   /tmp/t1-host/kk_content_backoff_tests
 */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "kk_content_backoff.h"

static int g_checks;
static int g_failures;

#define CHECK(cond)                                                                  \
    do {                                                                             \
        g_checks++;                                                                  \
        if (!(cond)) {                                                               \
            g_failures++;                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
        }                                                                            \
    } while (0)

#define CHECK_EQ_U32(a, b)                                                           \
    do {                                                                             \
        unsigned long _a = (unsigned long)(a), _b = (unsigned long)(b);              \
        g_checks++;                                                                  \
        if (_a != _b) {                                                              \
            g_failures++;                                                            \
            fprintf(stderr, "FAIL %s:%d: %s=%lu != %s=%lu\n", __FILE__, __LINE__, #a, \
                    _a, #b, _b);                                                     \
        }                                                                            \
    } while (0)

#define CHECK_EQ_TIME(a, b)                                                          \
    do {                                                                             \
        long long _a = (long long)(a), _b = (long long)(b);                          \
        g_checks++;                                                                  \
        if (_a != _b) {                                                              \
            g_failures++;                                                            \
            fprintf(stderr, "FAIL %s:%d: %s=%lld != %s=%lld\n", __FILE__, __LINE__,   \
                    #a, _a, #b, _b);                                                 \
        }                                                                            \
    } while (0)

/* Retry schedule for the shortest configured interval (5 min): the configured
 * interval is the cap because it is below 30 min. */
static void test_backoff_5min_interval(void)
{
    const uint32_t interval = 5u * 60u; /* 300 s */
    CHECK_EQ_U32(kk_backoff_cap_sec(interval), 300);
    CHECK_EQ_U32(kk_backoff_delay_sec(0, interval), 0);
    CHECK_EQ_U32(kk_backoff_delay_sec(1, interval), 60);
    CHECK_EQ_U32(kk_backoff_delay_sec(2, interval), 120);
    CHECK_EQ_U32(kk_backoff_delay_sec(3, interval), 240);
    /* 480 would exceed the interval cap, so it is clamped to 300. */
    CHECK_EQ_U32(kk_backoff_delay_sec(4, interval), 300);
    CHECK_EQ_U32(kk_backoff_delay_sec(100, interval), 300);
    CHECK_EQ_U32(kk_backoff_delay_sec(UINT32_MAX, interval), 300);
}

/* Default news interval is 15 min: 60, 120, 240, 480, 900, 900... */
static void test_backoff_15min_interval(void)
{
    const uint32_t interval = 15u * 60u; /* 900 s */
    static const uint32_t want[] = {60, 120, 240, 480, 900, 900, 900};
    for (uint32_t i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
        CHECK_EQ_U32(kk_backoff_delay_sec(i + 1, interval), want[i]);
    }
}

/* Day-long interval: the 30 min hard cap wins. */
static void test_backoff_30min_cap(void)
{
    const uint32_t interval = 24u * 60u * 60u;
    CHECK_EQ_U32(kk_backoff_cap_sec(interval), KK_BACKOFF_CAP_SEC);
    static const uint32_t want[] = {60, 120, 240, 480, 960, 1800, 1800};
    for (uint32_t i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
        CHECK_EQ_U32(kk_backoff_delay_sec(i + 1, interval), want[i]);
    }
}

/* A zero/very small interval (bad config) must not turn into a tight retry. */
static void test_backoff_defensive_interval(void)
{
    CHECK_EQ_U32(kk_backoff_cap_sec(0), KK_BACKOFF_BASE_SEC);
    CHECK_EQ_U32(kk_backoff_cap_sec(1), KK_BACKOFF_BASE_SEC);
    CHECK_EQ_U32(kk_backoff_delay_sec(4, 0), KK_BACKOFF_BASE_SEC);

    kk_fetch_schedule_t s = {0};
    kk_schedule_success(&s, 1000, 0);
    CHECK_EQ_TIME(s.next_due_epoch, 1000 + KK_BACKOFF_BASE_SEC);
    CHECK(!kk_schedule_due(&s, 1000 + KK_BACKOFF_BASE_SEC - 1));
    CHECK(kk_schedule_due(&s, 1000 + KK_BACKOFF_BASE_SEC));
}

static void test_success_schedule(void)
{
    kk_fetch_schedule_t s = {0};
    /* Fresh schedule: due immediately (first fetch after boot). */
    CHECK(kk_schedule_due(&s, 1000));
    CHECK_EQ_TIME(kk_schedule_next(&s), 0);

    kk_schedule_success(&s, 1000, 900);
    CHECK_EQ_TIME(s.next_due_epoch, 1900);
    CHECK_EQ_TIME(s.next_retry_epoch, 0);
    CHECK_EQ_U32(s.failure_count, 0);
    CHECK(!kk_schedule_due(&s, 1899));
    CHECK(kk_schedule_due(&s, 1900));
    CHECK_EQ_TIME(kk_schedule_next(&s), 1900);
}

static void test_failure_never_retries_early(void)
{
    kk_fetch_schedule_t s = {0};
    const uint32_t interval = 900;

    /* First failure at t=5000: retry exactly 60 s later, not on the next tick. */
    kk_schedule_failure(&s, 5000, interval);
    CHECK_EQ_U32(s.failure_count, 1);
    CHECK_EQ_TIME(s.next_retry_epoch, 5060);
    CHECK(!kk_schedule_due(&s, 5001));
    CHECK(!kk_schedule_due(&s, 5059));
    CHECK(kk_schedule_due(&s, 5060));

    /* Second failure at t=5060 -> 120 s backoff. */
    kk_schedule_failure(&s, 5060, interval);
    CHECK_EQ_U32(s.failure_count, 2);
    CHECK_EQ_TIME(s.next_retry_epoch, 5180);
    CHECK(!kk_schedule_due(&s, 5179));

    /* Even if the old interval deadline (next_due == 0 = asap) looks due, the
     * retry gates it until the backoff elapsed. */
    CHECK_EQ_TIME(kk_schedule_next(&s), 5180);

    /* Walk the whole schedule: every retry is strictly later than the previous
     * one until the cap, so a 5 s poll cannot fire an HTTPS request. */
    time_t now = 5180;
    static const uint32_t want_delays[] = {240, 480, 900, 900};
    for (uint32_t i = 0; i < sizeof(want_delays) / sizeof(want_delays[0]); i++) {
        CHECK(kk_schedule_due(&s, now)); /* the previous retry deadline arrived */
        kk_schedule_failure(&s, now, interval);
        time_t retry_at = now + want_delays[i];
        CHECK_EQ_TIME(s.next_retry_epoch, retry_at);
        CHECK(!kk_schedule_due(&s, retry_at - 1));
        CHECK(kk_schedule_due(&s, retry_at));
        now = retry_at;
    }
}

static void test_success_resets_backoff(void)
{
    kk_fetch_schedule_t s = {0};
    kk_schedule_failure(&s, 100, 900);
    kk_schedule_failure(&s, 160, 900);
    CHECK_EQ_U32(s.failure_count, 2);

    kk_schedule_success(&s, 200, 900);
    CHECK_EQ_U32(s.failure_count, 0);
    CHECK_EQ_TIME(s.next_retry_epoch, 0);
    CHECK_EQ_TIME(s.next_due_epoch, 1100);

    /* Next failure starts from the base delay again. */
    kk_schedule_failure(&s, 1100, 900);
    CHECK_EQ_U32(s.failure_count, 1);
    CHECK_EQ_TIME(s.next_retry_epoch, 1160);
}

static void test_force_refresh(void)
{
    kk_fetch_schedule_t s = {0};
    kk_schedule_failure(&s, 100, 900);
    CHECK(!kk_schedule_due(&s, 101));

    kk_schedule_force(&s);
    CHECK(kk_schedule_due(&s, 101));
    CHECK_EQ_TIME(kk_schedule_next(&s), 0);
    CHECK_EQ_U32(s.failure_count, 1); /* failures are only reset by a success */

    /* A failed forced attempt still goes through the bounded backoff. */
    kk_schedule_failure(&s, 101, 900);
    CHECK_EQ_TIME(s.next_retry_epoch, 101 + 120); /* second consecutive failure */
    CHECK(!kk_schedule_due(&s, 102));
}

static void test_wait_computation(void)
{
    kk_fetch_schedule_t a = {0};
    kk_fetch_schedule_t b = {0};
    kk_fetch_schedule_t c = {0};
    const kk_fetch_schedule_t *list[] = {&a, &b, &c};

    /* A never-fetched source is due now. */
    CHECK_EQ_U32(kk_schedule_wait_ms(list, 3, 1000, 15000), 0);

    /* Everything scheduled: wait = nearest delta, clamped to max_wait. */
    kk_schedule_success(&a, 1000, 900);  /* due at 1900 -> 900 s away */
    kk_schedule_success(&b, 1000, 1800); /* due at 2800 */
    kk_schedule_success(&c, 1000, 3600); /* due at 4600 */
    CHECK_EQ_U32(kk_schedule_wait_ms(list, 3, 1000, 15000), 15000); /* clamp */
    CHECK_EQ_U32(kk_schedule_wait_ms(list, 3, 1000, 2000000), 900000);

    /* A retry in the near future wins over a far regular attempt. */
    kk_schedule_failure(&b, 1000, 1800); /* retry at 1060 -> 60 s */
    CHECK_EQ_U32(kk_schedule_wait_ms(list, 3, 1000, 2000000), 60000);
    CHECK_EQ_U32(kk_schedule_wait_ms(list, 3, 1000, 5000), 5000);

    /* Same second as the deadline: due now, sleep 0 (the fetch runs next). */
    CHECK_EQ_U32(kk_schedule_wait_ms(list, 3, 1060, 15000), 0);

    /* Empty list: idle for the full status re-check bound. */
    CHECK_EQ_U32(kk_schedule_wait_ms(list, 0, 1000, 15000), 15000);
    CHECK_EQ_U32(kk_schedule_wait_ms(NULL, 3, 1000, 15000), 15000);
}

/* A simulated long outage with a 15 s status poll: no HTTP attempt happens
 * before the backoff deadline, no matter how many poll wake-ups occur. */
static void test_poll_wakeups_cannot_retry_early(void)
{
    kk_fetch_schedule_t s = {0};
    const kk_fetch_schedule_t *list[] = {&s};
    const uint32_t interval = 900;
    kk_schedule_failure(&s, 0, interval);
    CHECK_EQ_TIME(s.next_retry_epoch, 60);

    int attempts = 0;
    static const uint32_t want_wait_ms[] = {15000, 15000, 15000, 15000, 0};
    int tick = 0;
    for (time_t now = 0; now <= 60; now += 15, tick++) {
        uint32_t wait_ms = kk_schedule_wait_ms(list, 1, now, 15000);
        /* Every poll wake-up asks for a sleep that ends no later than the
         * backoff deadline, and only the deadline tick is due. */
        CHECK_EQ_U32(wait_ms, want_wait_ms[tick]);
        if (kk_schedule_due(&s, now)) {
            attempts++;
        }
    }
    /* Poll ticks at 0, 15, 30, 45, 60: only the last one is due. */
    CHECK_EQ_U32(attempts, 1);
    CHECK_EQ_TIME(kk_schedule_next(&s), 60);
}

int main(void)
{
    test_backoff_5min_interval();
    test_backoff_15min_interval();
    test_backoff_30min_cap();
    test_backoff_defensive_interval();
    test_success_schedule();
    test_failure_never_retries_early();
    test_success_resets_backoff();
    test_force_refresh();
    test_wait_computation();
    test_poll_wakeups_cannot_retry_early();

    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
