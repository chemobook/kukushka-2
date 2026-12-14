#include "kk_alarm.h"

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

#include "kk_clock.h"

static const char *TAG = "kk_alarm";
static const char *NVS_NS = "kk_alarm";
static const char *NVS_KEY = "items";

#define STORE_MAGIC 0x4B4B414Cu /* "KKAL" */
#define STORE_VERSION 1

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t count;
    kk_alarm_t items[KK_ALARM_MAX];
} alarm_store_t;

static alarm_store_t s_store;
static nvs_handle_t s_nvs;
static bool s_nvs_ok;
static SemaphoreHandle_t s_mtx;
static kk_alarm_event_cb_t s_cb;

static uint8_t s_ringing_id;
static time_t s_ring_started;
/* Volatile scheduler state indexed by alarm id (ids are 1..254). */
static kk_alarm_sched_t s_sched[256];

static void notify(void)
{
    if (s_cb) {
        s_cb();
    }
}

static void persist(void)
{
    if (!s_nvs_ok) {
        return;
    }
    s_store.magic = STORE_MAGIC;
    s_store.version = STORE_VERSION;
    esp_err_t err = nvs_set_blob(s_nvs, NVS_KEY, &s_store, sizeof(s_store));
    if (err == ESP_OK) {
        nvs_commit(s_nvs);
    } else {
        ESP_LOGE(TAG, "persist: %s", esp_err_to_name(err));
    }
}

static void load(void)
{
    memset(&s_store, 0, sizeof(s_store));
    s_store.magic = STORE_MAGIC;
    s_store.version = STORE_VERSION;
    if (!s_nvs_ok) {
        return;
    }
    size_t size = sizeof(s_store);
    alarm_store_t tmp;
    if (nvs_get_blob(s_nvs, NVS_KEY, &tmp, &size) == ESP_OK &&
        size == sizeof(tmp) && tmp.magic == STORE_MAGIC && tmp.version == STORE_VERSION &&
        tmp.count <= KK_ALARM_MAX) {
        s_store = tmp;
        /* sanitize after an interrupted write */
        uint16_t n = 0;
        for (int i = 0; i < s_store.count; i++) {
            if (kk_alarm_valid(&s_store.items[i]) && s_store.items[i].id != 0) {
                s_store.items[n++] = s_store.items[i];
            }
        }
        s_store.count = n;
        ESP_LOGI(TAG, "loaded %u alarm(s)", (unsigned)n);
    }
}

static int find_index(uint8_t id)
{
    for (int i = 0; i < s_store.count; i++) {
        if (s_store.items[i].id == id) {
            return i;
        }
    }
    return -1;
}

static void sort_items(void)
{
    for (int i = 1; i < s_store.count; i++) {
        kk_alarm_t key = s_store.items[i];
        int j = i - 1;
        int km = key.hour * 60 + key.minute;
        while (j >= 0 && (s_store.items[j].hour * 60 + s_store.items[j].minute) > km) {
            s_store.items[j + 1] = s_store.items[j];
            j--;
        }
        s_store.items[j + 1] = key;
    }
}

esp_err_t kk_alarm_init(void)
{
    s_mtx = xSemaphoreCreateRecursiveMutex();
    if (!s_mtx) {
        return ESP_ERR_NO_MEM;
    }
    if (nvs_open(NVS_NS, NVS_READWRITE, &s_nvs) == ESP_OK) {
        s_nvs_ok = true;
    }
    load();
    memset(s_sched, 0, sizeof(s_sched));
    return ESP_OK;
}

void kk_alarm_set_event_cb(kk_alarm_event_cb_t cb)
{
    s_cb = cb;
}

int kk_alarm_count(void)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    int n = s_store.count;
    xSemaphoreGiveRecursive(s_mtx);
    return n;
}

int kk_alarm_snapshot(kk_alarm_t *out, int max)
{
    if (!out || max <= 0) {
        return 0;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    int n = s_store.count < max ? s_store.count : max;
    memcpy(out, s_store.items, sizeof(kk_alarm_t) * (size_t)n);
    xSemaphoreGiveRecursive(s_mtx);
    return n;
}

bool kk_alarm_get(uint8_t id, kk_alarm_t *out)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    int idx = find_index(id);
    bool ok = idx >= 0;
    if (ok && out) {
        *out = s_store.items[idx];
    }
    xSemaphoreGiveRecursive(s_mtx);
    return ok;
}

esp_err_t kk_alarm_add(const kk_alarm_t *in, uint8_t *out_id)
{
    if (!in || !kk_alarm_valid(in)) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    if (s_store.count >= KK_ALARM_MAX) {
        xSemaphoreGiveRecursive(s_mtx);
        return ESP_ERR_NO_MEM;
    }
    uint8_t id = 0;
    for (uint8_t candidate = 1; candidate < 255 && id == 0; candidate++) {
        if (find_index(candidate) < 0) {
            id = candidate;
        }
    }
    if (id == 0) {
        xSemaphoreGiveRecursive(s_mtx);
        return ESP_ERR_NO_MEM;
    }
    kk_alarm_t item = *in;
    item.id = id;
    if (item.snooze_min == 0) {
        item.snooze_min = 5;
    }
    /* An id can be reused after remove(); never inherit a stale snooze. */
    kk_alarm_sched_reset(&s_sched[id]);
    s_store.items[s_store.count++] = item;
    sort_items();
    persist();
    xSemaphoreGiveRecursive(s_mtx);
    if (out_id) {
        *out_id = id;
    }
    notify();
    return ESP_OK;
}

esp_err_t kk_alarm_update(uint8_t id, const kk_alarm_t *in)
{
    if (!in || !kk_alarm_valid(in)) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    int idx = find_index(id);
    if (idx < 0) {
        xSemaphoreGiveRecursive(s_mtx);
        return ESP_ERR_NOT_FOUND;
    }
    kk_alarm_t item = *in;
    item.id = id;
    s_store.items[idx] = item;
    sort_items();
    /* An edit cancels a pending snooze and the same-minute guard. */
    kk_alarm_sched_reset(&s_sched[id]);
    persist();
    xSemaphoreGiveRecursive(s_mtx);
    notify();
    return ESP_OK;
}

esp_err_t kk_alarm_remove(uint8_t id)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    int idx = find_index(id);
    if (idx < 0) {
        xSemaphoreGiveRecursive(s_mtx);
        return ESP_ERR_NOT_FOUND;
    }
    for (int i = idx; i < s_store.count - 1; i++) {
        s_store.items[i] = s_store.items[i + 1];
    }
    s_store.count--;
    kk_alarm_sched_reset(&s_sched[id]);
    if (s_ringing_id == id) {
        s_ringing_id = 0;
    }
    persist();
    xSemaphoreGiveRecursive(s_mtx);
    notify();
    return ESP_OK;
}

esp_err_t kk_alarm_set_enabled(uint8_t id, bool enabled)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    int idx = find_index(id);
    if (idx < 0) {
        xSemaphoreGiveRecursive(s_mtx);
        return ESP_ERR_NOT_FOUND;
    }
    s_store.items[idx].enabled = enabled;
    /* Disabling cancels a pending snooze; re-enabling starts from a clean
     * scheduler state as well, so a stale snooze can never ring a new cycle. */
    kk_alarm_sched_reset(&s_sched[id]);
    persist();
    xSemaphoreGiveRecursive(s_mtx);
    notify();
    return ESP_OK;
}

bool kk_alarm_next(const struct tm *now, kk_alarm_t *out, long *in_seconds)
{
    if (!now) {
        return false;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    long best = -1;
    int best_idx = -1;
    time_t now_epoch = time(NULL);
    for (int i = 0; i < s_store.count; i++) {
        uint8_t id = s_store.items[i].id;
        /* next_delay() consults the snooze before the enabled gate, so a
         * snoozed disabled one-shot is still reported to the web UI. */
        long secs = kk_alarm_next_delay(&s_store.items[i], &s_sched[id], now, now_epoch);
        if (secs < 0) {
            continue;
        }
        if (best < 0 || secs < best) {
            best = secs;
            best_idx = i;
        }
    }
    bool found = best_idx >= 0;
    if (found) {
        if (out) {
            *out = s_store.items[best_idx];
        }
        if (in_seconds) {
            *in_seconds = best < 0 ? 0 : best;
        }
    }
    xSemaphoreGiveRecursive(s_mtx);
    return found;
}

bool kk_alarm_is_ringing(uint8_t *out_id, char *label, size_t label_len, bool *snoozed)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    bool ringing = s_ringing_id != 0;
    if (snoozed) {
        *snoozed = false;
    }
    if (ringing) {
        if (out_id) {
            *out_id = s_ringing_id;
        }
        int idx = find_index(s_ringing_id);
        if (label && label_len > 0) {
            label[0] = '\0';
            if (idx >= 0) {
                strlcpy(label, s_store.items[idx].label, label_len);
            }
        }
    }
    xSemaphoreGiveRecursive(s_mtx);
    return ringing;
}

esp_err_t kk_alarm_stop(void)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    bool was = s_ringing_id != 0;
    if (was) {
        /* Stopping cancels any snooze tied to the ringing alarm. A one-shot
         * that rang again after its snooze stays disabled. */
        kk_alarm_sched_clear_snooze(&s_sched[s_ringing_id]);
        s_ringing_id = 0;
    }
    xSemaphoreGiveRecursive(s_mtx);
    if (was) {
        notify();
    }
    return ESP_OK;
}

esp_err_t kk_alarm_snooze(uint8_t id, int minutes)
{
    if (minutes < 1 || minutes > 30) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    int idx = find_index(id);
    if (idx < 0) {
        xSemaphoreGiveRecursive(s_mtx);
        return ESP_ERR_NOT_FOUND;
    }
    s_ringing_id = 0;
    s_sched[id].snooze_until = time(NULL) + (time_t)minutes * 60;
    xSemaphoreGiveRecursive(s_mtx);
    ESP_LOGI(TAG, "alarm %u snoozed %d min", id, minutes);
    notify();
    return ESP_OK;
}

esp_err_t kk_alarm_test(uint8_t id)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    int idx = find_index(id);
    if (idx < 0) {
        xSemaphoreGiveRecursive(s_mtx);
        return ESP_ERR_NOT_FOUND;
    }
    s_ringing_id = id;
    s_ring_started = time(NULL);
    xSemaphoreGiveRecursive(s_mtx);
    notify();
    return ESP_OK;
}

long kk_alarm_snooze_left(uint8_t id)
{
    xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
    long left = 0;
    time_t until = s_sched[id].snooze_until;
    if (until > 0) {
        time_t now = time(NULL);
        if (until > now) {
            left = (long)(until - now);
        }
    }
    xSemaphoreGiveRecursive(s_mtx);
    return left;
}

static void alarm_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        time_t now_epoch = time(NULL);
        if (now_epoch < 1700000000) {
            continue;
        }
        struct tm now;
        localtime_r(&now_epoch, &now);
        bool changed = false;

        xSemaphoreTakeRecursive(s_mtx, portMAX_DELAY);
        if (s_ringing_id != 0 && now_epoch - s_ring_started > 5 * 60) {
            ESP_LOGW(TAG, "auto-stop after 5 min");
            /* Never leave a snooze behind for an auto-stopped alarm. */
            kk_alarm_sched_clear_snooze(&s_sched[s_ringing_id]);
            s_ringing_id = 0;
            changed = true;
        }
        kk_alarm_t *next = NULL;
        for (int i = 0; i < s_store.count; i++) {
            kk_alarm_t *alarm = &s_store.items[i];
            kk_alarm_sched_t *state = &s_sched[alarm->id];
            if (!state->pending_since) {
                /* Keep a one-shot armed until it actually starts ringing. */
                kk_alarm_t candidate = *alarm;
                if (kk_alarm_fire_check(&candidate, state, &now, now_epoch) != KK_ALARM_FIRE_NONE) {
                    state->pending_since = now_epoch;
                }
            }
            if (state->pending_since && (!next || state->pending_since < s_sched[next->id].pending_since)) {
                next = alarm;
            }
        }
        if (s_ringing_id == 0 && next) {
            s_sched[next->id].pending_since = 0;
            s_ringing_id = next->id;
            s_ring_started = now_epoch;
            changed = true;
            if (next->days == 0 && next->enabled) {
                next->enabled = false;
                persist();
            }
        }
        xSemaphoreGiveRecursive(s_mtx);

        if (changed) {
            if (s_ringing_id) {
                ESP_LOGW(TAG, "ringing id=%u", s_ringing_id);
            }
            notify();
        }
    }
}

void kk_alarm_start(void)
{
    static bool started;
    if (started) {
        return;
    }
    started = true;
    xTaskCreate(alarm_task, "kk_alarm", 4096, NULL, 4, NULL);
}
