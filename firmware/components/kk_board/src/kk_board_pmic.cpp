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

    /* PM1_G3: speaker PA enable. The class-D amplifier draws current and
     * warms the stick even when it plays silence, so it starts off and the
     * audio task switches it on only while a sound is playing. */
    s_pmic.pinMode(3, OUTPUT);
    s_pmic.gpioSetDrive(M5PM1_GPIO_NUM_3, M5PM1_GPIO_DRIVE_PUSHPULL);
    s_pmic.digitalWrite(3, LOW);

    /* keep double-click power-off available */
    s_pmic.setDoubleOffDisable(false);

    s_pmic_ok = true;
    ESP_LOGI(TAG, "PM1 ready (LCD/audio power on, PA off until a sound plays)");
    return ESP_OK;
}

extern "C" void kk_board_set_speaker(bool on)
{
    if (s_pmic_ok) {
        s_pmic.digitalWrite(3, on ? HIGH : LOW);
    }
}

extern "C" bool kk_board_on_battery(void)
{
    if (!s_pmic_ok) {
        return false;
    }
    m5pm1_pwr_src_t src = M5PM1_PWR_SRC_UNKNOWN;
    if (s_pmic.getPowerSource(&src) != M5PM1_OK) {
        return false;
    }
    return src == M5PM1_PWR_SRC_BAT;
}

/* Open-circuit voltage of a small LiPo cell against its remaining charge.
 * A straight 3.0..4.2 V line reads ~25% too low in the middle of the curve
 * and makes a healthy battery look nearly empty. */
static int battery_percent(uint16_t mv)
{
    static const struct {
        uint16_t mv;
        uint8_t pct;
    } curve[] = {
        {4180, 100}, {4100, 92}, {4000, 82}, {3920, 72}, {3860, 62}, {3810, 52},
        {3770, 42},  {3740, 32}, {3710, 22}, {3670, 14}, {3610, 7},  {3500, 3}, {3300, 0},
    };
    const int n = (int)(sizeof(curve) / sizeof(curve[0]));
    if (mv >= curve[0].mv) {
        return 100;
    }
    for (int i = 1; i < n; i++) {
        if (mv >= curve[i].mv) {
            int span_mv = curve[i - 1].mv - curve[i].mv;
            int span_pct = curve[i - 1].pct - curve[i].pct;
            return curve[i].pct + (int)(mv - curve[i].mv) * span_pct / span_mv;
        }
    }
    return 0;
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
        *percent = battery_percent(mv);
    }
    return true;
}
