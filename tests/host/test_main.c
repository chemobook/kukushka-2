/* Host tests for the portable alarm logic (no ESP-IDF required).
 *
 *   cmake -S tests/host -B build/host && cmake --build build/host
 *   ./build/host/kk_tests
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "kk_alarm_logic.h"
#include "kk_rss.h"
#include "kk_weather_code.h"
#include "kk_chime.h"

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

#define CHECK_EQ_INT(a, b)                                                           \
    do {                                                                             \
        long _a = (long)(a), _b = (long)(b);                                         \
        g_checks++;                                                                  \
        if (_a != _b) {                                                              \
            g_failures++;                                                            \
            fprintf(stderr, "FAIL %s:%d: %s=%ld != %s=%ld\n", __FILE__, __LINE__, #a, \
                    _a, #b, _b);                                                     \
        }                                                                            \
    } while (0)

/* Wednesday 2026-12-09 23:57:00 UTC, tm_wday = 3 */
static struct tm make_tm(int year, int mon, int mday, int hour, int min)
{
    struct tm tm = {0};
    tm.tm_year = year - 1900;
    tm.tm_mon = mon - 1;
    tm.tm_mday = mday;
    tm.tm_hour = hour;
    tm.tm_min = min;
    tm.tm_isdst = -1;
    mktime(&tm); /* normalizes tm_wday / tm_yday */
    return tm;
}

static kk_alarm_t alarm_at(int hour, int minute, uint8_t days)
{
    kk_alarm_t a = {0};
    a.id = 1;
    a.hour = (uint8_t)hour;
    a.minute = (uint8_t)minute;
    a.days = days;
    a.enabled = true;
    a.snooze_min = 5;
    strcpy(a.label, "Wake");
    return a;
}

static void test_days_helpers(void)
{
    uint8_t out[7];
    CHECK_EQ_INT(kk_alarm_days_to_list(0x3E, out), 5);
    CHECK_EQ_INT(out[0], 1);
    CHECK_EQ_INT(out[4], 5);
    CHECK_EQ_INT(kk_alarm_days_to_list(0, out), 0);
    CHECK_EQ_INT(kk_alarm_days_to_list(0x7F, out), 7);
}

static void test_daily_next_occurrence(void)
{
    /* 23:57 Wednesday, alarm 07:30 daily -> Thursday 07:30 */
    struct tm now = make_tm(2026, 12, 9, 23, 57);
    kk_alarm_t a = alarm_at(7, 30, KK_ALARM_DAYS_ALL);
    struct tm next;
    CHECK_EQ_INT(kk_alarm_next_tm(&a, &now, &next), 1);
    CHECK_EQ_INT(next.tm_mday, 10);
    CHECK_EQ_INT(next.tm_hour, 7);
    CHECK_EQ_INT(next.tm_min, 30);
    CHECK_EQ_INT(next.tm_wday, 4);
    CHECK(kk_alarm_seconds_until(&a, &now) > 0);
}

static void test_due_today_is_zero_offset(void)
{
    struct tm now = make_tm(2026, 12, 10, 7, 30);
    kk_alarm_t a = alarm_at(7, 30, KK_ALARM_DAYS_ALL);
    struct tm next;
    CHECK_EQ_INT(kk_alarm_next_tm(&a, &now, &next), 0);
    CHECK_EQ_INT(kk_alarm_seconds_until(&a, &now), 0);
    CHECK(kk_alarm_due(&a, &now));
}

static void test_alarm_dst_countdown(void)
{
    setenv("TZ", "EST5EDT,M3.2.0/2,M11.1.0/2", 1);
    tzset();
    kk_alarm_t alarm = alarm_at(3, 30, KK_ALARM_DAYS_ALL);
    struct tm spring = make_tm(2026, 3, 8, 1, 30);
    struct tm autumn = make_tm(2026, 11, 1, 0, 30);
    CHECK_EQ_INT(kk_alarm_seconds_until(&alarm, &spring), 3600);
    CHECK_EQ_INT(kk_alarm_seconds_until(&alarm, &autumn), 14400);
    alarm.hour = 2;
    CHECK_EQ_INT(kk_alarm_seconds_until(&alarm, &spring), 86400);
    setenv("TZ", "UTC0", 1);
    tzset();
}

static void test_past_time_rolls_to_tomorrow(void)
{
    struct tm now = make_tm(2026, 12, 10, 8, 0);
    kk_alarm_t a = alarm_at(7, 30, KK_ALARM_DAYS_ALL);
    struct tm next;
    CHECK_EQ_INT(kk_alarm_next_tm(&a, &now, &next), 1);
    CHECK_EQ_INT(next.tm_mday, 11);
}

static void test_one_shot(void)
{
    struct tm now = make_tm(2026, 12, 10, 8, 0);
    kk_alarm_t a = alarm_at(7, 30, 0); /* one-shot */
    struct tm next;
    CHECK_EQ_INT(kk_alarm_next_tm(&a, &now, &next), 1);
    CHECK_EQ_INT(next.tm_mday, 11);

    struct tm before = make_tm(2026, 12, 10, 6, 0);
    CHECK_EQ_INT(kk_alarm_next_tm(&a, &before, &next), 0);
}

static void test_weekdays_only(void)
{
    /* Saturday 2026-12-12, Mon-Fri alarm -> Monday 2026-12-14 */
    struct tm now = make_tm(2026, 12, 12, 10, 0);
    kk_alarm_t a = alarm_at(7, 30, 0x3E);
    struct tm next;
    CHECK_EQ_INT(kk_alarm_next_tm(&a, &now, &next), 2);
    CHECK_EQ_INT(next.tm_wday, 1);
    CHECK_EQ_INT(next.tm_mday, 14);
    CHECK(!kk_alarm_due(&a, &now));

    /* Friday 07:30 is due */
    struct tm friday = make_tm(2026, 12, 11, 7, 30);
    CHECK(kk_alarm_due(&a, &friday));

    /* Saturday 07:30 is not due */
    struct tm sat = make_tm(2026, 12, 12, 7, 30);
    CHECK(!kk_alarm_due(&a, &sat));
}

static void test_disabled(void)
{
    struct tm now = make_tm(2026, 12, 10, 7, 30);
    kk_alarm_t a = alarm_at(7, 30, KK_ALARM_DAYS_ALL);
    a.enabled = false;
    CHECK_EQ_INT(kk_alarm_next_tm(&a, &now, NULL), -1);
    CHECK_EQ_INT(kk_alarm_seconds_until(&a, &now), -1);
    CHECK(!kk_alarm_due(&a, &now));
}

static void test_snooze_and_validation(void)
{
    kk_alarm_t a = alarm_at(7, 30, KK_ALARM_DAYS_ALL);
    CHECK(kk_alarm_valid(&a));

    a.hour = 24;
    CHECK(!kk_alarm_valid(&a));
    a.hour = 7;
    a.minute = 60;
    CHECK(!kk_alarm_valid(&a));
    a.minute = 30;
    a.snooze_min = 0;
    CHECK(!kk_alarm_valid(&a));
    a.snooze_min = 31;
    CHECK(!kk_alarm_valid(&a));
    a.snooze_min = 10;
    a.days = 0xFF;
    CHECK(!kk_alarm_valid(&a));
}

static void test_six_pips_pattern(void)
{
    const kk_chime_pattern_t *p = kk_chime_pattern(KK_CHIME_SIX_PIPS);
    CHECK(p != NULL);
    CHECK_EQ_INT(p->count, 6);
    CHECK_EQ_INT(p->total_ms, 5500);
    CHECK(strcmp(kk_chime_slug(KK_CHIME_SIX_PIPS), "six-pips") == 0);
    CHECK(strcmp(kk_chime_name(KK_CHIME_SIX_PIPS), "Six pips (BBC)") == 0);
    CHECK(kk_chime_pattern((kk_chime_id_t)KK_CHIME_COUNT) == NULL);

    for (int i = 0; i < 6; i++) {
        CHECK_EQ_INT(p->pips[i].offset_ms, i * 1000);
        CHECK_EQ_INT(p->pips[i].freq_hz, 1000);
        CHECK_EQ_INT(p->pips[i].amplitude, 70);
        CHECK_EQ_INT(p->pips[i].duration_ms, i == 5 ? 500 : 100);
    }
}

static void test_six_pips_timeline(void)
{
    const kk_chime_pattern_t *p = kk_chime_pattern(KK_CHIME_SIX_PIPS);
    uint16_t freq = 0;
    uint16_t pip_elapsed = 0;
    uint16_t pip_duration = 0;
    uint8_t amp = 0;

    CHECK(kk_chime_pip_at(p, 0, &freq, &amp, &pip_elapsed, &pip_duration));
    CHECK_EQ_INT(freq, 1000);
    CHECK_EQ_INT(amp, 70);
    CHECK_EQ_INT(pip_elapsed, 0);
    CHECK_EQ_INT(pip_duration, 100);

    CHECK(kk_chime_pip_at(p, 99, NULL, NULL, &pip_elapsed, NULL));
    CHECK_EQ_INT(pip_elapsed, 99);
    CHECK(!kk_chime_pip_at(p, 100, NULL, NULL, NULL, NULL));
    CHECK(!kk_chime_pip_at(p, 999, NULL, NULL, NULL, NULL));

    CHECK(kk_chime_pip_at(p, 1000, &freq, NULL, &pip_elapsed, NULL));
    CHECK_EQ_INT(freq, 1000);
    CHECK_EQ_INT(pip_elapsed, 0);

    CHECK(kk_chime_pip_at(p, 5000, NULL, NULL, &pip_elapsed, &pip_duration));
    CHECK_EQ_INT(pip_elapsed, 0);
    CHECK_EQ_INT(pip_duration, 500);
    CHECK(kk_chime_pip_at(p, 5499, NULL, NULL, &pip_elapsed, NULL));
    CHECK_EQ_INT(pip_elapsed, 499);
    CHECK(!kk_chime_pip_at(p, 5500, NULL, NULL, NULL, NULL));
    CHECK(!kk_chime_pip_at(NULL, 0, NULL, NULL, NULL, NULL));
}

static void test_days_hint(void)
{
    CHECK(strcmp(kk_alarm_days_hint(KK_ALARM_DAYS_ALL), "EVERY DAY") == 0);
    CHECK(strcmp(kk_alarm_days_hint(0), "ONCE") == 0);
    CHECK(strcmp(kk_alarm_days_hint(0x3E), "MON-FRI") == 0);
    CHECK(strcmp(kk_alarm_days_hint(0x41), "WEEKEND") == 0);
    CHECK(strcmp(kk_alarm_days_hint(0x02), "CUSTOM") == 0);
}

static void test_rss_rss2(void)
{
    const char *xml =
        "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>Feed</title>"
        "<item><title><![CDATA[Hello &amp; <b>world</b>]]></title>"
        "<link>https://example.com/a</link><guid>guid-1</guid></item>"
        "<item><title>Second &#39;quote&#39;</title><link>https://example.com/b</link></item>"
        "<item><title>Third</title><link>https://example.com/c</link></item>"
        "</channel></rss>";
    kk_rss_item_t items[8];
    int n = kk_rss_parse(xml, strlen(xml), items, 8, "example.com");
    CHECK_EQ_INT(n, 3);
    CHECK(strcmp(items[0].title, "Hello & world") == 0);
    CHECK(strcmp(items[1].title, "Second 'quote'") == 0);
    CHECK(strcmp(items[0].link, "https://example.com/a") == 0);
    CHECK(strcmp(items[0].source, "example.com") == 0);
    CHECK(items[0].hash != items[1].hash);
    CHECK(items[0].hash != 0);
}

static void test_rss_atom(void)
{
    const char *xml =
        "<feed xmlns=\"http://www.w3.org/2005/Atom\">"
        "<entry><title>Atom One</title>"
        "<link rel=\"alternate\" href=\"https://ex.com/1\"/><id>tag:1</id></entry>"
        "<entry><title>Atom Two</title>"
        "<link href=\"https://ex.com/2\"/><id>tag:2</id></entry>"
        "</feed>";
    kk_rss_item_t items[8];
    int n = kk_rss_parse(xml, strlen(xml), items, 8, "ex.com");
    CHECK_EQ_INT(n, 2);
    CHECK(strcmp(items[0].title, "Atom One") == 0);
    CHECK(strcmp(items[0].link, "https://ex.com/1") == 0);
    CHECK(strcmp(items[1].title, "Atom Two") == 0);
}

static void test_rss_unicode(void)
{
    static const char xml[] =
        "<rss><item><title>  香港賽馬奪冠  </title></item>"
        "<item><title>中文&#x51a0; &#x1F4F0; &amp; Tagalog&#160;</title></item></rss>";
    kk_rss_item_t items[2];
    CHECK_EQ_INT(kk_rss_parse(xml, sizeof(xml) - 1, items, 2, "example.com"), 2);
    CHECK(strcmp(items[0].title, "香港賽馬奪冠") == 0);
    CHECK(strcmp(items[1].title, "中文冠 📰 & Tagalog\xc2\xa0") == 0);
}

static void test_rss_edges(void)
{
    kk_rss_item_t items[4];
    const char empty[] = "<rss><channel></channel></rss>";
    const char html[] = "<!doctype html><html><rss></rss></html>";
    const char truncated[] = "<rss><item><title>Incomplete</title>";
    const char rdf[] = "\xef\xbb\xbf<?xml version='1.0'?><!-- RSS 1.0 -->"
                       "<rdf:RDF><item><title>News</title></item></rdf:RDF><!-- end -->";
    CHECK_EQ_INT(kk_rss_parse("", 0, items, 4, "x"), -1);
    CHECK_EQ_INT(kk_rss_parse(empty, sizeof(empty) - 1, items, 4, "x"), 0);
    CHECK_EQ_INT(kk_rss_parse(html, sizeof(html) - 1, items, 4, "x"), -1);
    CHECK_EQ_INT(kk_rss_parse(truncated, sizeof(truncated) - 1, items, 4, "x"), -1);
    CHECK_EQ_INT(kk_rss_parse(rdf, sizeof(rdf) - 1, items, 4, "x"), 1);
    CHECK(kk_rss_contains_casefold("ЁЖ: Новости Москвы", "ёж: нОвОсТи", strlen("ёж: нОвОсТи")));
    CHECK(kk_rss_contains_casefold("Änderung: Ñ, ẞ", "änderung: ñ, ß", strlen("änderung: ñ, ß")));
    CHECK(kk_rss_contains_casefold("Update: 香港賽馬", "賽馬", strlen("賽馬")));
    CHECK(!kk_rss_contains_casefold("Новости Москвы", "москвич", strlen("москвич")));
    CHECK_EQ_INT(kk_rss_hash("abc"), kk_rss_hash("abc"));
    CHECK(kk_rss_hash("abc") != kk_rss_hash("abd"));
}

static void test_weather_codes(void)
{
    CHECK_EQ_INT(kk_weather_condition(0), 0);
    CHECK_EQ_INT(kk_weather_condition(1), 1);
    CHECK_EQ_INT(kk_weather_condition(2), 1);
    CHECK_EQ_INT(kk_weather_condition(3), 2);
    CHECK_EQ_INT(kk_weather_condition(45), 3);
    CHECK_EQ_INT(kk_weather_condition(53), 4);
    CHECK_EQ_INT(kk_weather_condition(63), 5);
    CHECK_EQ_INT(kk_weather_condition(81), 5);
    CHECK_EQ_INT(kk_weather_condition(75), 6);
    CHECK_EQ_INT(kk_weather_condition(86), 6);
    CHECK_EQ_INT(kk_weather_condition(95), 7);
    CHECK_EQ_INT(kk_weather_condition(99), 7);
}

/* --- alarm scheduler: snooze / one-shot ---------------------------------- */

/* Epoch for a local wall-clock time; TZ is forced to UTC0 in main(). */
static time_t tm_epoch(int year, int mon, int mday, int hour, int min, int sec)
{
    struct tm t = make_tm(year, mon, mday, hour, min);
    t.tm_sec = sec;
    return mktime(&t);
}

/* Mirrors the alarm_task() ring decision for one alarm: returns the id that
 * should ring on this tick, or 0. */
static uint8_t sim_tick(kk_alarm_t *a, kk_alarm_sched_t *st, time_t now_epoch)
{
    struct tm now;
    localtime_r(&now_epoch, &now);
    if (kk_alarm_fire_check(a, st, &now, now_epoch) == KK_ALARM_FIRE_NONE) {
        return 0;
    }
    return a->id;
}

static void test_one_shot_snooze_rings_again(void)
{
    /* One-shot 07:30 fires, auto-disables itself, then the user snoozes. */
    kk_alarm_t a = alarm_at(7, 30, 0); /* one-shot */
    kk_alarm_sched_t st = {0};
    time_t t0 = tm_epoch(2026, 12, 10, 7, 30, 5);
    struct tm now;
    localtime_r(&t0, &now);

    CHECK_EQ_INT(sim_tick(&a, &st, t0), 1);
    CHECK(!a.enabled); /* one-shot semantics: disabled after the first ring */
    CHECK_EQ_INT(st.snooze_until, 0);
    CHECK_EQ_INT(st.last_fire_min, (long)(t0 / 60));
    CHECK_EQ_INT(sim_tick(&a, &st, t0 + 10), 0); /* nothing re-rings by itself */

    /* kk_alarm_snooze(): ring again in 5 minutes even though a->enabled is 0 */
    st.snooze_until = t0 + 5 * 60;
    CHECK_EQ_INT(sim_tick(&a, &st, t0 + 60), 0); /* snooze not elapsed yet */
    CHECK_EQ_INT(st.snooze_until, t0 + 5 * 60);
    CHECK_EQ_INT(sim_tick(&a, &st, t0 + 5 * 60 - 1), 0);
    CHECK_EQ_INT(sim_tick(&a, &st, t0 + 5 * 60), 1); /* the reported bug */
    CHECK_EQ_INT(st.snooze_until, 0);                /* snooze consumed */
    CHECK(!a.enabled);                               /* still a one-shot */

    /* After stop the one-shot must stay silent. */
    CHECK_EQ_INT(sim_tick(&a, &st, t0 + 5 * 60 + 1), 0);
    CHECK_EQ_INT(sim_tick(&a, &st, t0 + 6 * 60), 0);

    /* A daily alarm must not ring twice in the same minute. */
    kk_alarm_t daily = alarm_at(7, 30, KK_ALARM_DAYS_ALL);
    kk_alarm_sched_t ds = {0};
    CHECK_EQ_INT(sim_tick(&daily, &ds, t0), 1);
    CHECK(daily.enabled); /* recurring alarms stay enabled */
    CHECK_EQ_INT(sim_tick(&daily, &ds, t0 + 20), 0);
    CHECK_EQ_INT(sim_tick(&daily, &ds, t0 + 60), 0); /* 07:31, not the alarm minute */

    /* A daily alarm snoozed across its minute also rings again. */
    ds.snooze_until = t0 + 3 * 60;
    CHECK_EQ_INT(sim_tick(&daily, &ds, t0 + 3 * 60), 1);
    CHECK_EQ_INT(ds.snooze_until, 0);
    CHECK(daily.enabled);

    /* While a snooze is armed, the regular schedule must not ring early. */
    kk_alarm_t d2 = alarm_at(7, 30, KK_ALARM_DAYS_ALL);
    kk_alarm_sched_t d2s = {0};
    d2s.snooze_until = t0 + 120;
    CHECK_EQ_INT(sim_tick(&d2, &d2s, t0), 0);
    CHECK_EQ_INT(d2s.snooze_until, t0 + 120);
    CHECK_EQ_INT(kk_alarm_fire_check(NULL, &d2s, &now, t0), KK_ALARM_FIRE_NONE);
}

static void test_snooze_cleared_on_stop_and_reset(void)
{
    time_t t0 = tm_epoch(2026, 12, 10, 7, 30, 5);
    kk_alarm_t a = alarm_at(7, 30, 0);
    a.enabled = false; /* already rang once */
    kk_alarm_sched_t st = {0};
    struct tm now;
    localtime_r(&t0, &now);

    st.snooze_until = t0 + 300;
    st.last_fire_min = (int64_t)(t0 / 60);
    CHECK_EQ_INT(kk_alarm_next_delay(&a, &st, &now, t0), 300);

    /* kk_alarm_stop(): clears the snooze, keeps the same-minute guard. */
    kk_alarm_sched_clear_snooze(&st);
    CHECK_EQ_INT(st.snooze_until, 0);
    CHECK_EQ_INT(st.last_fire_min, (long)(t0 / 60));
    CHECK_EQ_INT(kk_alarm_next_delay(&a, &st, &now, t0), -1);
    CHECK_EQ_INT(sim_tick(&a, &st, t0 + 300), 0);

    /* remove / disable / edit reset all volatile state. */
    st.snooze_until = t0 + 60;
    kk_alarm_sched_reset(&st);
    CHECK_EQ_INT(st.snooze_until, 0);
    CHECK_EQ_INT(st.last_fire_min, 0);

    /* NULL-safe, as the service may pass a stale id. */
    kk_alarm_sched_clear_snooze(NULL);
    kk_alarm_sched_reset(NULL);
}

static void test_next_delay_snoozed_disabled(void)
{
    /* Web UI "next alarm" must report a snoozed disabled one-shot. */
    time_t t0 = tm_epoch(2026, 12, 10, 7, 30, 5);
    struct tm now;
    localtime_r(&t0, &now);

    kk_alarm_t a = alarm_at(7, 30, 0);
    a.enabled = false;
    kk_alarm_sched_t st = {0};
    CHECK_EQ_INT(kk_alarm_next_delay(&a, &st, &now, t0), -1); /* disabled, no snooze */

    st.snooze_until = t0 + 240;
    CHECK_EQ_INT(kk_alarm_next_delay(&a, &st, &now, t0), 240);
    CHECK_EQ_INT(kk_alarm_next_delay(&a, &st, &now, t0 + 240), 0); /* due now */
    CHECK_EQ_INT(kk_alarm_next_delay(&a, &st, &now, t0 + 300), 0); /* elapsed */

    /* Snooze wins over the regular schedule, so the UI shows the ring time. */
    time_t t1 = tm_epoch(2026, 12, 10, 7, 0, 0);
    struct tm early;
    localtime_r(&t1, &early);
    kk_alarm_t daily = alarm_at(7, 30, KK_ALARM_DAYS_ALL);
    kk_alarm_sched_t ds = {0};
    CHECK_EQ_INT(kk_alarm_next_delay(&daily, &ds, &early, t1), 30 * 60);
    ds.snooze_until = t1 + 90;
    CHECK_EQ_INT(kk_alarm_next_delay(&daily, &ds, &early, t1), 90);

    /* Defensive arguments. */
    CHECK_EQ_INT(kk_alarm_next_delay(NULL, &st, &now, t0), -1);
    CHECK_EQ_INT(kk_alarm_next_delay(&a, NULL, &now, t0), -1); /* disabled */
    CHECK_EQ_INT(kk_alarm_next_delay(&daily, &ds, NULL, t0), -1);
}

int main(void)
{
    setenv("TZ", "UTC0", 1);
    tzset();

    test_days_helpers();
    test_daily_next_occurrence();
    test_due_today_is_zero_offset();
    test_alarm_dst_countdown();
    test_past_time_rolls_to_tomorrow();
    test_one_shot();
    test_weekdays_only();
    test_disabled();
    test_snooze_and_validation();
    test_days_hint();
    test_rss_rss2();
    test_rss_atom();
    test_rss_edges();
    test_rss_unicode();
    test_weather_codes();
    test_six_pips_pattern();
    test_six_pips_timeline();
    test_one_shot_snooze_rings_again();
    test_snooze_cleared_on_stop_and_reset();
    test_next_delay_snoozed_disabled();

    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
