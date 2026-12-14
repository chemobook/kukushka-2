/* Kukushka 2.0 - application entry point
 *
 * Bring-up order matters:
 *   NVS -> settings -> i18n -> clock -> alarms -> board -> display/UI ->
 *   audio -> network -> web.
 * The boot wordmark is the first thing on screen; everything else starts in
 * the background so the 2 s boot budget in docs/TYPOGRAPHY.md is kept.
 *
 * Only the subsystems the clock cannot exist without (settings storage, the
 * clock/alarm state) abort on failure. Board, display, UI, audio and network
 * failures are logged and the clock keeps running: a transient panel, codec or
 * Wi-Fi fault must never reboot the device.
 */
#include <stdio.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_idf_version.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kk_alarm.h"
#include "kk_audio.h"
#include "kk_board.h"
#include "kk_chime.h"
#include "kk_clock.h"
#include "kk_content.h"
#include "kk_display.h"
#include "kk_i18n.h"
#include "kk_net.h"
#include "kk_settings.h"
#include "kk_telegram.h"
#include "kk_ui.h"
#include "kk_version.h"
#include "kk_web.h"

static const char *TAG = "kukushka";

/* The LVGL UI is optional at runtime: the clock logic above it keeps ticking
 * (and the web/Alarm services stay usable) even when the panel failed. */
static bool s_ui_ok;

/* Play the hourly six-pip signal at :00:00 local time. A 100 ms poll keeps the
 * pips within a tick of the hour without a dedicated esp_timer. */
static void chime_task(void *arg)
{
    (void)arg;
    int last_key = -1;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (!kk_clock_is_set()) {
            continue;
        }
        struct tm tm;
        kk_clock_now_tm(&tm);
        if (tm.tm_min != 0 || tm.tm_sec != 0) {
            continue;
        }
        int key = (tm.tm_yday << 8) | tm.tm_hour;
        if (key == last_key) {
            continue;
        }
        last_key = key;
        kk_settings_t cfg;
        kk_settings_copy(&cfg);
        if (!cfg.chime_enabled) {
            continue;
        }
        if (!kk_audio_chime_start(KK_CHIME_SIX_PIPS, cfg.chime_volume)) {
            ESP_LOGW(TAG, "hourly signal skipped (audio unavailable or alarm ringing)");
        } else {
            ESP_LOGI(TAG, "hourly signal: six pips");
        }
    }
}

static void on_content_event(void)
{
    if (s_ui_ok) {
        kk_ui_content_changed();
    }
}

static void on_alarm_event(void)
{
    uint8_t id = 0;
    char label[KK_ALARM_LABEL_MAX + 1] = {0};
    if (kk_alarm_is_ringing(&id, label, sizeof(label), NULL)) {
        kk_audio_alarm_start();
    } else {
        kk_audio_alarm_stop();
    }
    if (s_ui_ok) {
        kk_ui_alarm_changed();
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Kukushka %s (%s) build %s, IDF %s", kk_version(), kk_generation(), kk_build_date(),
             esp_get_idf_version());

    const esp_pm_config_t power = {
        .max_freq_mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
        .min_freq_mhz = 80,
        .light_sleep_enable = false,
    };
    esp_err_t pm_err = esp_pm_configure(&power);
    if (pm_err != ESP_OK) {
        ESP_LOGW(TAG, "CPU frequency scaling unavailable: %s", esp_err_to_name(pm_err));
    }

    /* Fatal: every other subsystem persists and reads its state through NVS. */
    ESP_ERROR_CHECK(kk_settings_init());

    kk_i18n_init();
    kk_i18n_set_lang(kk_settings_get()->lang);

    /* Fatal: the clock and alarm engines only fail when the heap is exhausted
     * before the app has started; their APIs are not safe to use half-inited. */
    ESP_ERROR_CHECK(kk_clock_init());
    kk_clock_apply_tz(kk_settings_get()->tz);
    kk_clock_start();

    ESP_ERROR_CHECK(kk_alarm_init());
    kk_alarm_start();

    /* Content state must exist before the UI builds the ticker and screens. */
    if (kk_content_init() != ESP_OK) {
        ESP_LOGW(TAG, "content services unavailable");
    }

    /* Non-fatal from here on: log the fault, keep the clock alive. */
    if (kk_board_init() != ESP_OK) {
        ESP_LOGE(TAG, "board init failed; display, buttons and audio may be unavailable");
    }
    if (!kk_board_panel_io()) {
        ESP_LOGE(TAG, "display init skipped: the LCD bus is unavailable");
    } else if (kk_display_init() != ESP_OK) {
        ESP_LOGE(TAG, "display init failed; the UI stays off");
    } else if (kk_ui_init() == ESP_OK) {
        s_ui_ok = true;
    } else {
        ESP_LOGE(TAG, "UI init failed; the UI stays off");
    }

    /* Register the UI callers only when the UI exists: on the event paths a
     * missing LVGL screen must be a no-op, not a crash. */
    if (s_ui_ok) {
        kk_board_set_button_cb(kk_ui_handle_button);
        kk_display_set_brightness(kk_settings_get()->brightness);
        /* start the 2 s boot timer now; network bring-up must not delay it */
        kk_ui_show_boot();
    }
    kk_alarm_set_event_cb(on_alarm_event);

    if (kk_audio_init() != ESP_OK) {
        ESP_LOGW(TAG, "audio unavailable, alarm stays visual");
    }
    if (xTaskCreate(chime_task, "kk_chime", 3072, NULL, 2, NULL) != pdPASS) {
        ESP_LOGW(TAG, "cannot start hourly signal task");
    }

    if (kk_net_init() != ESP_OK) {
        ESP_LOGW(TAG, "network unavailable; the clock keeps running and can still be rebooted");
    }

    kk_content_set_event_cb(on_content_event);
    kk_content_start();

    if (kk_web_init() != ESP_OK) {
        ESP_LOGW(TAG, "web API unavailable; settings stay read-only on the device");
    }

    if (kk_telegram_init() != ESP_OK) {
        ESP_LOGW(TAG, "telegram link unavailable");
    }

    ESP_LOGI(TAG, "ready: %s, tz %s, lang %s", kk_settings_get()->device_name, kk_settings_get()->tz,
             kk_i18n_lang());
}
