/* Kukushka 2.0 - content services: RSS news, weather, currencies.
 *
 * A single background task refreshes the three sources, keeps an offline cache
 * in NVS and composes nothing UI-specific. Network failures never block the
 * clock: the last cache stays visible and the error is reported to the web UI.
 */
#ifndef KK_CONTENT_H
#define KK_CONTENT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "esp_err.h"
#include "kk_rss.h"
#include "kk_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KK_NEWS_MAX (KK_FEEDS_MAX * 3)
#define KK_NEWS_CACHE_MAX 6
#define KK_WX_DAYS 3
#define KK_FX_PAIRS_MAX 6

typedef struct {
    char title[KK_RSS_TITLE_MAX + 1];
    char source[KK_RSS_SOURCE_MAX + 1];
    char link[KK_RSS_LINK_MAX + 1];
    uint32_t hash;
} kk_news_t;

typedef struct {
    char date[12];
    int code;
    float tmax;
    float tmin;
} kk_wx_day_t;

typedef struct {
    bool valid;
    char city[33];
    double lat;
    double lon;
    float temp;
    float feels;
    int humidity;
    float wind_kmh;
    int code;
    time_t updated;
    kk_wx_day_t days[KK_WX_DAYS];
} kk_weather_t;

typedef struct {
    char pair[10];
    double rate;
    double change;
} kk_fx_rate_t;

typedef struct {
    bool valid;
    char base[4];
    time_t updated;
    int count;
    kk_fx_rate_t rates[KK_FX_PAIRS_MAX];
} kk_fx_t;

esp_err_t kk_content_init(void);
void kk_content_start(void);

/* Schedule an immediate refresh; "all", "news", "weather" or "fx". */
void kk_content_refresh(const char *what);

/* Notification from the web UI after content config was saved. */
void kk_content_config_changed(const kk_content_cfg_t *old, const kk_content_cfg_t *cfg);
uint32_t kk_content_news_revision(const kk_content_cfg_t *cfg);
bool kk_content_next_headline(const kk_content_cfg_t *cfg, kk_news_t *out);
void kk_content_set_event_cb(void (*cb)(void));

bool kk_content_busy(void);

/* Last HTTP/TLS error text for diagnostics ("" when the last request worked). */
const char *kk_content_http_error(void);

int kk_content_news(kk_news_t *out, int max);
void kk_content_news_status(time_t *updated, char *error, size_t error_len);

bool kk_content_weather(kk_weather_t *out);
bool kk_content_fx(kk_fx_t *out);

/* WMO weather code -> 0 clear, 1 partly, 2 cloudy, 3 fog, 4 drizzle,
 * 5 rain, 6 snow, 7 thunder. */
int kk_weather_condition(int code);

#ifdef __cplusplus
}
#endif

#endif /* KK_CONTENT_H */
