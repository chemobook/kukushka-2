/* Kukushka 2.0 - M5Stack StickS3 board support */
#ifndef KK_BOARD_H
#define KK_BOARD_H

#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

#ifdef __cplusplus
extern "C" {
#endif

/* M5Stack StickS3 pin map (docs.m5stack.com/en/core/StickS3):
 *   LCD  MOSI G39, SCK G40, CS G41, RS(DC) G45, RST G21, BL G38
 *   I2C  SDA G47, SCL G48  (PM1 @0x6E, ES8311 @0x18)
 *   KEY  front G11, side G12 (active low)
 *   PM1  G2 = LCD/audio power, G3 = speaker PA
 */
#define KK_PIN_LCD_MOSI 39
#define KK_PIN_LCD_SCLK 40
#define KK_PIN_LCD_CS 41
#define KK_PIN_LCD_DC 45
#define KK_PIN_LCD_RST 21
#define KK_PIN_LCD_BL 38
#define KK_PIN_I2C_SDA 47
#define KK_PIN_I2C_SCL 48
#define KK_PIN_BTN_FRONT 11
#define KK_PIN_BTN_SIDE 12

#define KK_LCD_WIDTH 240
#define KK_LCD_HEIGHT 135
#define KK_LCD_GAP_X 40
#define KK_LCD_GAP_Y 53

typedef enum {
    KK_BTN_SIDE = 0,  /* short: next screen, long: previous screen */
    KK_BTN_FRONT,     /* short: scroll, long: confirm; during ring: snooze/stop */
    KK_BTN_COUNT
} kk_button_id_t;

typedef enum {
    KK_BTN_EVENT_SHORT = 0,
    KK_BTN_EVENT_LONG,  /* ~0.6 s, the usual long press */
    KK_BTN_EVENT_HOLD,  /* ~3 s, destructive actions */
} kk_button_event_t;

typedef void (*kk_button_cb_t)(kk_button_id_t id, kk_button_event_t event);

esp_err_t kk_board_init(void);

i2c_master_bus_handle_t kk_board_i2c(void);
esp_lcd_panel_handle_t kk_board_panel(void);
esp_lcd_panel_io_handle_t kk_board_panel_io(void);

/* Raw MADCTL (0x36) write; used by the display calibration UI. */
esp_err_t kk_board_write_madctl(uint8_t value);

/* 0..100, PWM on the backlight pin. */
esp_err_t kk_board_set_brightness(uint8_t percent);

void kk_board_set_button_cb(kk_button_cb_t cb);

/* Last two MAC bytes as uppercase hex, e.g. "1A2B". */
void kk_board_ap_suffix(char out[5]);

/* Battery state from the PM1; returns false when unavailable. */
bool kk_board_battery(int *percent, bool *charging);

/* True when the stick runs from its battery (no USB/DC input). Returns false
 * when the PM1 cannot be read, so a fault never blanks the screen. */
bool kk_board_on_battery(void);

/* Speaker amplifier (PM1_G3). Off while no sound plays. */
void kk_board_set_speaker(bool on);

/* CPU die temperature in °C; returns false when the sensor is unavailable. */
bool kk_board_temperature(float *celsius);

/* Implemented in kk_board_pmic.cpp (M5PM1 driver is C++). */
esp_err_t kk_board_pmic_init(i2c_master_bus_handle_t bus);

#ifdef __cplusplus
}
#endif

#endif /* KK_BOARD_H */
