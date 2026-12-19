/* Kukushka 2.0 - LVGL port on top of the StickS3 panel */
#ifndef KK_DISPLAY_H
#define KK_DISPLAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t kk_display_init(void);

lv_disp_t *kk_display_get(void);

/* LVGL is not thread safe: any task other than the UI task must hold the lock
 * while touching lv_* objects. */
bool kk_display_lock(uint32_t timeout_ms);
void kk_display_unlock(void);

/* Copies the current frame (240x135 RGB565) into dst. */
bool kk_display_copy_framebuffer(uint16_t *dst, size_t pixels);

esp_err_t kk_display_set_brightness(uint8_t percent);

/* Battery saver: backlight off and the panel in sleep mode. The brightness
 * set while dark is applied on wake. Call with the LVGL lock held. */
void kk_display_set_dark(bool dark);
bool kk_display_is_dark(void);

/* Live panel calibration: four landscape MADCTL presets plus colour order,
 * inversion, byte order and window gap. Applied immediately, persisted in NVS. */
typedef struct {
    uint8_t mode; /* 0..3 */
    bool invert;
    bool bgr;
    bool byte_swap;
    uint8_t gap_x;
    uint8_t gap_y;
} kk_display_tune_t;

void kk_display_tune_defaults(kk_display_tune_t *out);
void kk_display_tune_get(kk_display_tune_t *out);
esp_err_t kk_display_tune_apply(const kk_display_tune_t *tune, bool persist);

#ifdef __cplusplus
}
#endif

#endif /* KK_DISPLAY_H */
