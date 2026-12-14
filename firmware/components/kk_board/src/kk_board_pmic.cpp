/* M5PM1 power management init.
 *
 * The PM1 gates power for the LCD and the audio PA, so it must be brought up
 * before the panel and the codec. The vendor driver is C++, hence this file.
 */
#include "kk_board.h"

#include "M5PM1.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "kk_pmic";

static M5PM1 s_pmic;
static bool s_pmic_ok;

extern "C" esp_err_t kk_board_pmic_init(i2c_master_bus_handle_t bus)
{
    if (s_pmic_ok) {
        return ESP_OK;
    }

    m5pm1_err_t err = s_pmic.begin(bus, M5PM1_DEFAULT_ADDR, M5PM1_I2C_FREQ_100K);
    if (err != M5PM1_OK) {
        ESP_LOGE(TAG, "PM1 begin failed: %d", (int)err);
        return ESP_FAIL;
    }

    s_pmic.setChargeEnable(true);
    s_pmic.setBoostEnable(false);

    /* PM1_G0: input, low while charging */
    s_pmic.pinMode(0, INPUT);

    /* PM1_G2: LCD + audio power rail, must be high */
    s_pmic.pinMode(2, OUTPUT);
    s_pmic.gpioSetDrive(M5PM1_GPIO_NUM_2, M5PM1_GPIO_DRIVE_PUSHPULL);
    s_pmic.digitalWrite(2, HIGH);
    vTaskDelay(pdMS_TO_TICKS(100));

    /* PM1_G3: speaker PA enable */
    s_pmic.pinMode(3, OUTPUT);
    s_pmic.gpioSetDrive(M5PM1_GPIO_NUM_3, M5PM1_GPIO_DRIVE_PUSHPULL);
    s_pmic.digitalWrite(3, HIGH);

    /* keep double-click power-off available */
    s_pmic.setDoubleOffDisable(false);

    s_pmic_ok = true;
    ESP_LOGI(TAG, "PM1 ready (LCD/audio power on, PA enabled)");
    return ESP_OK;
}

extern "C" bool kk_board_battery(int *percent, bool *charging)
{
    if (!s_pmic_ok) {
        return false;
    }
    uint16_t mv = 0;
    if (s_pmic.readVbat(&mv) != M5PM1_OK) {
        return false;
    }
    int g0 = s_pmic.digitalRead(0);
    if (charging) {
        *charging = (g0 == 0);
    }
    if (percent) {
        const int vmin = 3000, vmax = 4200;
        int pct;
        if (mv < (uint16_t)vmin) {
            pct = 0;
        } else if (mv > (uint16_t)vmax) {
            pct = 100;
        } else {
            pct = ((int)mv - vmin) * 100 / (vmax - vmin);
        }
        *percent = pct;
    }
    return true;
}
