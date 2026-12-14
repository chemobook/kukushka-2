#include "kk_board.h"

#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "driver/temperature_sensor.h"
#include "esp_check.h"
#include "esp_lcd_panel_st7789.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "kk_board";

/* Rotation: the panel is native 135x240. For landscape we swap the axes and
 * move the visible window by (40, 52). If the picture is mirrored or upside
 * down on a unit, flip these two booleans first — nothing else changes. */
#define KK_LCD_SWAP_XY true
#define KK_LCD_MIRROR_X false
#define KK_LCD_MIRROR_Y true
#define KK_LCD_INVERT true

static i2c_master_bus_handle_t s_i2c;
static esp_lcd_panel_io_handle_t s_panel_io;
static esp_lcd_panel_handle_t s_panel;
static kk_button_cb_t s_button_cb;
static temperature_sensor_handle_t s_tsens;
static bool s_ready;

static esp_err_t init_i2c(void)
{
    i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = KK_PIN_I2C_SDA,
        .scl_io_num = KK_PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .trans_queue_depth = 0,
        .flags = {
            .enable_internal_pullup = 1,
        },
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&cfg, &s_i2c), TAG, "i2c bus");
    return ESP_OK;
}

static esp_err_t init_lcd(void)
{
    spi_bus_config_t buscfg = {
        .isr_cpu_id = ESP_INTR_CPU_AFFINITY_0,
        .mosi_io_num = KK_PIN_LCD_MOSI,
        .miso_io_num = GPIO_NUM_NC,
        .sclk_io_num = KK_PIN_LCD_SCLK,
        .quadwp_io_num = GPIO_NUM_NC,
        .quadhd_io_num = GPIO_NUM_NC,
        .max_transfer_sz = KK_LCD_WIDTH * KK_LCD_HEIGHT * sizeof(uint16_t),
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO), TAG, "spi bus");

    esp_lcd_panel_io_spi_config_t io_cfg = {
        .cs_gpio_num = KK_PIN_LCD_CS,
        .dc_gpio_num = KK_PIN_LCD_DC,
        .spi_mode = 0,
        .pclk_hz = 26 * 1000 * 1000,
        .trans_queue_depth = 1,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI3_HOST, &io_cfg, &s_panel_io),
                        TAG, "panel io");

    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = KK_PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(s_panel_io, &panel_cfg, &s_panel), TAG, "panel");

    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel), TAG, "init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(s_panel, KK_LCD_INVERT), TAG, "invert");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_swap_xy(s_panel, KK_LCD_SWAP_XY), TAG, "swap");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(s_panel, KK_LCD_MIRROR_X, KK_LCD_MIRROR_Y), TAG, "mirror");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_set_gap(s_panel, KK_LCD_GAP_X, KK_LCD_GAP_Y), TAG, "gap");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_panel, true), TAG, "disp on");
    return ESP_OK;
}

static esp_err_t init_backlight(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 20000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "ledc timer");

    ledc_channel_config_t ch = {
        .gpio_num = KK_PIN_LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&ch), TAG, "ledc channel");
    return ESP_OK;
}

esp_err_t kk_board_write_madctl(uint8_t value)
{
    if (!s_panel_io) {
        return ESP_ERR_INVALID_STATE;
    }
    return esp_lcd_panel_io_tx_param(s_panel_io, 0x36, &value, 1);
}

esp_err_t kk_board_set_brightness(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    /* A linear PWM percentage is harsh at the low end on this small panel.
     * The squared scale keeps fine control for a desk or bedside display. */
    uint32_t duty = (uint32_t)percent * percent * 1023 / 10000;
    if (percent > 0 && duty == 0) {
        duty = 1;
    }
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    if (err == ESP_OK) {
        err = ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    }
    return err;
}

i2c_master_bus_handle_t kk_board_i2c(void)
{
    return s_i2c;
}

esp_lcd_panel_handle_t kk_board_panel(void)
{
    return s_panel;
}

esp_lcd_panel_io_handle_t kk_board_panel_io(void)
{
    return s_panel_io;
}

bool kk_board_temperature(float *celsius)
{
    return s_tsens && celsius && temperature_sensor_get_celsius(s_tsens, celsius) == ESP_OK;
}

void kk_board_set_button_cb(kk_button_cb_t cb)
{
    s_button_cb = cb;
}

void kk_board_ap_suffix(char out[5])
{
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(out, 5, "%02X%02X", mac[4], mac[5]);
}

/* --- buttons ------------------------------------------------------------- */
/* Polling with 20 ms debounce is enough for two keys and avoids ISR/queue
 * plumbing. Long press fires once while the key is still held. */

#define LONG_PRESS_MS 600
#define HOLD_PRESS_MS 3000
#define POLL_MS 10
#define DEBOUNCE_POLLS 2

typedef struct {
    gpio_num_t pin;
    bool stable_down;
    bool candidate_down;
    int candidate_count;
    TickType_t pressed_at;
    bool long_fired;
    bool hold_fired;
} button_state_t;

static button_state_t s_buttons[KK_BTN_COUNT] = {
    [KK_BTN_SIDE] = {.pin = KK_PIN_BTN_SIDE},
    [KK_BTN_FRONT] = {.pin = KK_PIN_BTN_FRONT},
};

static void button_task(void *arg)
{
    (void)arg;
    for (;;) {
        for (int i = 0; i < KK_BTN_COUNT; i++) {
            button_state_t *b = &s_buttons[i];
            bool down = gpio_get_level(b->pin) == 0;

            if (down != b->candidate_down) {
                b->candidate_down = down;
                b->candidate_count = 0;
            } else if (b->candidate_count < DEBOUNCE_POLLS) {
                b->candidate_count++;
            }

            if (b->candidate_count >= DEBOUNCE_POLLS && b->stable_down != b->candidate_down) {
                b->stable_down = b->candidate_down;
                if (b->stable_down) {
                    b->pressed_at = xTaskGetTickCount();
                    b->long_fired = false;
                    b->hold_fired = false;
                } else if (!b->long_fired) {
                    TickType_t held = xTaskGetTickCount() - b->pressed_at;
                    if (held < pdMS_TO_TICKS(LONG_PRESS_MS) && s_button_cb) {
                        s_button_cb((kk_button_id_t)i, KK_BTN_EVENT_SHORT);
                    }
                }
            }

            if (b->stable_down && !b->long_fired) {
                TickType_t held = xTaskGetTickCount() - b->pressed_at;
                if (held >= pdMS_TO_TICKS(LONG_PRESS_MS)) {
                    b->long_fired = true;
                    if (s_button_cb) {
                        s_button_cb((kk_button_id_t)i, KK_BTN_EVENT_LONG);
                    }
                }
            }
            if (b->stable_down && !b->hold_fired) {
                TickType_t held = xTaskGetTickCount() - b->pressed_at;
                if (held >= pdMS_TO_TICKS(HOLD_PRESS_MS)) {
                    b->hold_fired = true;
                    if (s_button_cb) {
                        s_button_cb((kk_button_id_t)i, KK_BTN_EVENT_HOLD);
                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
    }
}

static esp_err_t init_buttons(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << KK_PIN_BTN_FRONT) | (1ULL << KK_PIN_BTN_SIDE),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&cfg), TAG, "gpio config");
    xTaskCreate(button_task, "kk_buttons", 3072, NULL, 5, NULL);
    return ESP_OK;
}

/* The die sensor is only used for diagnostics; a failure is not fatal. */
static void init_temperature(void)
{
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    if (temperature_sensor_install(&cfg, &s_tsens) != ESP_OK ||
        temperature_sensor_enable(s_tsens) != ESP_OK) {
        s_tsens = NULL;
        ESP_LOGW(TAG, "temperature sensor unavailable");
        return;
    }
    ESP_LOGI(TAG, "temperature sensor ready");
}

esp_err_t kk_board_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }
    ESP_RETURN_ON_ERROR(init_i2c(), TAG, "i2c");

    esp_err_t err = kk_board_pmic_init(s_i2c);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "PM1 init failed (%s); display/audio power may stay off", esp_err_to_name(err));
    }

    ESP_RETURN_ON_ERROR(init_lcd(), TAG, "lcd");
    ESP_RETURN_ON_ERROR(init_backlight(), TAG, "backlight");
    ESP_RETURN_ON_ERROR(init_buttons(), TAG, "buttons");
    init_temperature();

    s_ready = true;
    ESP_LOGI(TAG, "board ready: %dx%d landscape", KK_LCD_WIDTH, KK_LCD_HEIGHT);
    return ESP_OK;
}
