#include "kk_clock.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#include "kk_i18n.h"

static const char *TAG = "kk_clock";
static const char *NVS_NS = "kk_time";

#define KK_EPOCH_MIN_VALID ((time_t)1700000000) /* 2023-11-14 */

/* Standard offsets only; POSIX rules below handle DST automatically. */
const kk_tz_t kk_tz_table[] = {
    {"UTC",                "UTC",                 "UTC0",                          0},
    {"Europe/London",      "London",              "GMT0BST,M3.5.0/1,M10.5.0",      0},
    {"Europe/Berlin",      "Berlin",              "CET-1CEST,M3.5.0,M10.5.0/3",    60},
    {"Europe/Paris",       "Paris",               "CET-1CEST,M3.5.0,M10.5.0/3",    60},
    {"Europe/Moscow",      "Moscow",              "MSK-3",                         180},
    {"Europe/Kyiv",        "Kyiv",                "EET-2EEST,M3.5.0/3,M10.5.0/4",  120},
    {"Asia/Tbilisi",       "Tbilisi",             "GET-4",                         240},
    {"Asia/Almaty",        "Almaty",              "QYZT-5",                        300},
    {"Asia/Tokyo",         "Tokyo",               "JST-9",                         540},
    {"Asia/Shanghai",      "Shanghai",            "CST-8",                         480},
    {"Asia/Singapore",     "Singapore",           "SGT-8",                         480},
    {"Asia/Manila",        "Manila",              "PST-8",                         480},
    {"America/New_York",   "New York",            "EST5EDT,M3.2.0,M11.1.0",       -300},
    {"America/Los_Angeles","Los Angeles",         "PST8PDT,M3.2.0,M11.1.0",       -480},
    {"America/Sao_Paulo",  "Sao Paulo",           "<-03>3",                       -180},
    {"Australia/Sydney",   "Sydney",              "AEST-10AEDT,M10.1.0,M4.1.0/3",  600},
};
const int kk_tz_count = sizeof(kk_tz_table) / sizeof(kk_tz_table[0]);

static char s_tz_id[40] = "UTC";
static bool s_synced;
static bool s_sntp_started;
static nvs_handle_t s_nvs;
static bool s_nvs_ok;

const kk_tz_t *kk_clock_tz_find(const char *id)
{
    if (!id) {
        return NULL;
    }
    for (int i = 0; i < kk_tz_count; i++) {
        if (strcmp(kk_tz_table[i].id, id) == 0) {
            return &kk_tz_table[i];
        }
    }
    return NULL;
}

const kk_tz_t *kk_clock_tz_at(int index)
{
    if (index < 0 || index >= kk_tz_count) {
        return &kk_tz_table[0];
    }
    return &kk_tz_table[index];
}

/* Persisting the wall clock every 10 minutes wore out the 16 KB NVS partition
 * (there are five more subsystems writing to it). The saved value is only used
 * to start the clock after a reboot without network, so 6 hours of accuracy is
 * plenty and the write rate drops by a factor of 36. */
#define KK_TIME_SAVE_INTERVAL_S (6 * 60 * 60)

static void persist_internal(bool force)
{
    static time_t s_last_saved;
    if (!s_nvs_ok) {
        return;
    }
    time_t now = time(NULL);
    if (now < KK_EPOCH_MIN_VALID) {
        return;
    }
    if (!force && s_last_saved != 0 && now >= s_last_saved && now - s_last_saved < KK_TIME_SAVE_INTERVAL_S) {
        return;
    }
    if (nvs_set_u32(s_nvs, "epoch", (uint32_t)now) == ESP_OK) {
        nvs_commit(s_nvs);
        s_last_saved = now;
    }
}

void kk_clock_persist(void)
{
    persist_internal(false);
}

void kk_clock_persist_force(void)
{
    persist_internal(true);
}

static void restore(void)
{
    uint32_t epoch = 0;
    if (s_nvs_ok && nvs_get_u32(s_nvs, "epoch", &epoch) == ESP_OK &&
        (time_t)epoch >= KK_EPOCH_MIN_VALID) {
        struct timeval tv = {.tv_sec = (time_t)epoch, .tv_usec = 0};
        settimeofday(&tv, NULL);
        ESP_LOGI(TAG, "restored clock from NVS: %u", (unsigned)epoch);
    } else {
        ESP_LOGW(TAG, "no saved time: clock waits for NTP or manual set");
    }
}

esp_err_t kk_clock_init(void)
{
    if (nvs_open(NVS_NS, NVS_READWRITE, &s_nvs) == ESP_OK) {
        s_nvs_ok = true;
    }
    restore();

    /* UTC until main() applies the configured zone. */
    setenv("TZ", "UTC0", 1);
    tzset();
    return ESP_OK;
}

esp_err_t kk_clock_apply_tz(const char *id)
{
    const kk_tz_t *tz = kk_clock_tz_find(id);
    if (!tz) {
        return ESP_ERR_INVALID_ARG;
    }
    strlcpy(s_tz_id, tz->id, sizeof(s_tz_id));
    setenv("TZ", tz->posix, 1);
    tzset();
    ESP_LOGI(TAG, "timezone: %s (%s)", tz->id, tz->posix);
    return ESP_OK;
}

const char *kk_clock_tz(void)
{
    return s_tz_id;
}

time_t kk_clock_now(void)
{
    return time(NULL);
}

void kk_clock_now_tm(struct tm *out)
{
    if (!out) {
        return;
    }
    time_t now = time(NULL);
    localtime_r(&now, out);
}

esp_err_t kk_clock_set_epoch(time_t epoch)
{
    if (epoch < KK_EPOCH_MIN_VALID) {
        return ESP_ERR_INVALID_ARG;
    }
    struct timeval tv = {.tv_sec = epoch, .tv_usec = 0};
    if (settimeofday(&tv, NULL) != 0) {
        return ESP_FAIL;
    }
    kk_clock_persist_force();
    ESP_LOGI(TAG, "clock set: %lld", (long long)epoch);
    return ESP_OK;
}

bool kk_clock_synced(void)
{
    return s_synced;
}

bool kk_clock_is_set(void)
{
    return time(NULL) >= KK_EPOCH_MIN_VALID;
}

static void sntp_sync_cb(struct timeval *tv)
{
    ESP_LOGI(TAG, "SNTP synced: %lld", (long long)tv->tv_sec);
    s_synced = true;
    kk_clock_persist();
}

void kk_clock_start_sntp(void)
{
    if (s_sntp_started) {
        return;
    }
    s_sntp_started = true;

    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    cfg.sync_cb = sntp_sync_cb;
    cfg.start = true;
    esp_err_t err = esp_netif_sntp_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_netif_sntp_init: %s", esp_err_to_name(err));
        s_sntp_started = false;
        return;
    }
    ESP_LOGI(TAG, "SNTP started");
}

static void clock_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(30000));
        /* kk_clock_persist() throttles itself to one NVS write per 6 hours. */
        kk_clock_persist();
    }
}

void kk_clock_start(void)
{
    static bool started;
    if (started) {
        return;
    }
    started = true;
    xTaskCreate(clock_task, "kk_clock", 3072, NULL, 3, NULL);
}

int kk_clock_format_hm(char *buf, size_t n, const struct tm *tm, bool h24, bool seconds)
{
    if (!buf || n == 0 || !tm) {
        return 0;
    }
    int hour = tm->tm_hour;
    if (!h24) {
        hour %= 12;
        if (hour == 0) {
            hour = 12;
        }
    }
    if (seconds) {
        return snprintf(buf, n, h24 ? "%02d:%02d:%02d" : "%d:%02d:%02d",
                        hour, tm->tm_min, tm->tm_sec);
    }
    return snprintf(buf, n, h24 ? "%02d:%02d" : "%d:%02d", hour, tm->tm_min);
}

int kk_clock_format_date(char *buf, size_t n, const struct tm *tm)
{
    if (!buf || n == 0 || !tm) {
        return 0;
    }
    const char *pattern = kk_i18n_get(KK_STR_DATE_PATTERN);
    char wd[24], mon[24], day[8];
    strlcpy(wd, kk_i18n_weekday(tm->tm_wday), sizeof(wd));
    strlcpy(mon, kk_i18n_month(tm->tm_mon), sizeof(mon));
    snprintf(day, sizeof(day), "%d", tm->tm_mday);

    size_t used = 0;
    const char *p = pattern;
    buf[0] = '\0';
    while (*p && used + 1 < n) {
        if (strncmp(p, "{weekday}", 9) == 0) {
            used += strlcpy(buf + used, wd, n - used);
            p += 9;
        } else if (strncmp(p, "{month}", 7) == 0) {
            used += strlcpy(buf + used, mon, n - used);
            p += 7;
        } else if (strncmp(p, "{day}", 5) == 0) {
            used += strlcpy(buf + used, day, n - used);
            p += 5;
        } else {
            buf[used++] = *p++;
            buf[used] = '\0';
        }
    }
    return (int)strlen(buf);
}

const char *kk_clock_ampm(const struct tm *tm)
{
    if (!tm) {
        return "";
    }
    return kk_i18n_get(tm->tm_hour < 12 ? KK_STR_TIME_AM : KK_STR_TIME_PM);
}
