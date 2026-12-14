/* Kukushka 2.0 - time service: timezone, SNTP, persistence, formatting */
#ifndef KK_CLOCK_H
#define KK_CLOCK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *id;        /* IANA id, stored in settings */
    const char *label;     /* short English label for the web UI */
    const char *posix;     /* POSIX TZ rule for newlib */
    int16_t offset_min;    /* standard offset, minutes east of UTC */
} kk_tz_t;

extern const kk_tz_t kk_tz_table[];
extern const int kk_tz_count;

const kk_tz_t *kk_clock_tz_find(const char *id);
const kk_tz_t *kk_clock_tz_at(int index);

esp_err_t kk_clock_init(void);

/* Starts the 30 s persistence task (call once). */
void kk_clock_start(void);

/* Applies an IANA zone id, e.g. "Europe/Moscow". */
esp_err_t kk_clock_apply_tz(const char *id);
const char *kk_clock_tz(void);

time_t kk_clock_now(void);
void kk_clock_now_tm(struct tm *out);

/* Manual set (AP setup without internet) or NTP callback. Persists. */
esp_err_t kk_clock_set_epoch(time_t epoch);

bool kk_clock_synced(void);

/* True once the clock has a plausible wall time (NTP or manual set). */
bool kk_clock_is_set(void);

void kk_clock_start_sntp(void);
/* Throttled to one NVS write per 6 h; forced variant used for manual sets. */
void kk_clock_persist(void);
void kk_clock_persist_force(void);

/* "23:57", "23:57:05", "11:57" or "11:57:05"; returns snprintf length. */
int kk_clock_format_hm(char *buf, size_t n, const struct tm *tm, bool h24, bool seconds);

/* Localized date line, e.g. "SAT, 12 DEC" / "СБ, 12 ДЕК" / "周六, 12月12日". */
int kk_clock_format_date(char *buf, size_t n, const struct tm *tm);

/* "AM" / "PM" in the active language. */
const char *kk_clock_ampm(const struct tm *tm);

#ifdef __cplusplus
}
#endif

#endif /* KK_CLOCK_H */
