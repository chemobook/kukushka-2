#include "kk_display.h"

#include <string.h>

#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_commands.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "kk_board.h"
#include "kk_fonts.h"

static const char *TAG = "kk_display";

#define LCD_W KK_LCD_WIDTH
#define LCD_H KK_LCD_HEIGHT
#define BAND_LINES 20
#define FB_PIXELS (LCD_W * LCD_H)

static lv_disp_draw_buf_t s_draw_buf;
static lv_disp_drv_t s_disp_drv;
static lv_disp_t *s_disp;

static uint16_t *s_buf1;
static uint16_t *s_panel_buf;
static uint16_t *s_shadow;

static SemaphoreHandle_t s_lvgl_mtx;

#define TUNE_MAGIC 0x4B44544Eu /* "KDTN" */
#define TUNE_VERSION 2

typedef struct {
    uint32_t magic;
    uint16_t version;
    kk_display_tune_t tune;
} tune_blob_t;

static kk_display_tune_t s_tune;
static bool s_byte_swap = true;
static nvs_handle_t s_tune_nvs;
static bool s_tune_nvs_ok;
static SemaphoreHandle_t s_tune_mtx;

/* Send one LVGL strip synchronously. The previous queued SPI path hit
 * an interrupt watchdog while RSS cache writes accessed flash. */
static esp_err_t write_strip(int x, int y, int width, int height, const void *pixels)
{
    const uint16_t left = x + s_tune.gap_x;
    const uint16_t top = y + s_tune.gap_y;
    const uint16_t right = left + width - 1;
    const uint16_t bottom = top + height - 1;
    const uint8_t cols[] = {left >> 8, left & 0xff, right >> 8, right & 0xff};
    const uint8_t rows[] = {top >> 8, top & 0xff, bottom >> 8, bottom & 0xff};
    esp_lcd_panel_io_handle_t io = kk_board_panel_io();

    esp_err_t err = esp_lcd_panel_io_tx_param(io, LCD_CMD_CASET, cols, sizeof(cols));
    if (err == ESP_OK) {
        err = esp_lcd_panel_io_tx_param(io, LCD_CMD_RASET, rows, sizeof(rows));
    }
    if (err == ESP_OK) {
        err = esp_lcd_panel_io_tx_param(io, LCD_CMD_RAMWR, pixels,
                                      (size_t)width * height * sizeof(uint16_t));
    }
    return err;
}

/* The SPI DMA path transfers complete 32-bit words. Expand dirty
 * rectangles horizontally so odd glyph columns never leave a partial word. */
static void round_lcd_area(lv_disp_drv_t *drv, lv_area_t *area)
{
    (void)drv;
    if (area->x1 & 1) {
        area->x1--;
    }
    area->x2 |= 1;
}

static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
    int x1 = area->x1;
    int y1 = area->y1;
    int w = area->x2 - area->x1 + 1;
    int h = area->y2 - area->y1 + 1;

    if (x1 < 0 || y1 < 0 || x1 + w > LCD_W || y1 + h > LCD_H) {
        lv_disp_flush_ready(drv);
        return;
    }

    const uint16_t *src = (const uint16_t *)color_p;
    const uint16_t *panel_px = src;
    /* Keep the LVGL and preview buffers in native RGB565. Only the DMA
     * staging buffer uses the panel's byte order. */
    if (s_byte_swap) {
        size_t count = (size_t)w * h;
        for (size_t i = 0; i < count; i++) {
            s_panel_buf[i] = (uint16_t)((src[i] >> 8) | (src[i] << 8));
        }
        panel_px = s_panel_buf;
    }

    esp_err_t err = write_strip(x1, y1, w, h, panel_px);
    if (err == ESP_OK) {
        for (int y = 0; y < h; y++) {
            memcpy(s_shadow + (size_t)(y1 + y) * LCD_W + x1, src + (size_t)y * w, (size_t)w * sizeof(uint16_t));
        }
    } else {
        ESP_LOGW(TAG, "LCD write at y=%d: %s", y1, esp_err_to_name(err));
    }
    lv_disp_flush_ready(drv);
}

static void ui_task(void *arg)
{
    (void)arg;
    uint32_t last_ms = (uint32_t)(esp_timer_get_time() / 1000);
    for (;;) {
        uint32_t delay_ms = 10;
        if (kk_display_lock(20)) {
            uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
            lv_tick_inc(now_ms - last_ms);
            last_ms = now_ms;
            delay_ms = lv_timer_handler();
            kk_display_unlock();
        }
        /* Also bound the wait for invalidations from other tasks. */
        if (delay_ms > 15) {
            delay_ms = 15;
        } else if (delay_ms == 0) {
            delay_ms = 1;
        }
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}

bool kk_display_lock(uint32_t timeout_ms)
{
    return xSemaphoreTakeRecursive(s_lvgl_mtx, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void kk_display_unlock(void)
{
    xSemaphoreGiveRecursive(s_lvgl_mtx);
}

bool kk_display_copy_framebuffer(uint16_t *dst, size_t pixels)
{
    if (!dst || !s_shadow || pixels > FB_PIXELS || !kk_display_lock(50)) {
        return false;
    }
    memcpy(dst, s_shadow, pixels * sizeof(uint16_t));
    kk_display_unlock();
    return true;
}

lv_disp_t *kk_display_get(void)
{
    return s_disp;
}

/* Written under the LVGL lock or before the UI task starts. */
static uint8_t s_brightness = 40;
static bool s_dark;

esp_err_t kk_display_set_brightness(uint8_t percent)
{
    s_brightness = percent > 100 ? 100 : percent;
    /* While the screen sleeps only remember the level; waking applies it. */
    return s_dark ? ESP_OK : kk_board_set_brightness(s_brightness);
}

void kk_display_set_dark(bool dark)
{
    if (dark == s_dark) {
        return;
    }
    s_dark = dark;
    esp_lcd_panel_handle_t panel = kk_board_panel();
    if (dark) {
        kk_board_set_brightness(0);
        if (panel) {
            /* SLPIN keeps the frame memory and drops the panel to µA. */
            esp_lcd_panel_disp_sleep(panel, true);
        }
    } else {
        if (panel) {
            esp_lcd_panel_disp_sleep(panel, false);
        }
        kk_board_set_brightness(s_brightness);
    }
    ESP_LOGI(TAG, "screen %s", dark ? "off (battery saver)" : "on");
}

bool kk_display_is_dark(void)
{
    return s_dark;
}


void kk_display_tune_defaults(kk_display_tune_t *out)
{
    if (!out) {
        return;
    }
    out->mode = 0; /* MV + MX: StickS3 landscape */
    out->invert = true;
    out->bgr = false;
    out->byte_swap = true;
    out->gap_x = KK_LCD_GAP_X;
    /* MV + MX mirrors the 52-pixel native inset on the 240-row axis:
     * 240 - 52 - 135 = 53. Starting at 52 leaves the final visible row unwritten. */
    out->gap_y = KK_LCD_GAP_Y;
}

void kk_display_tune_get(kk_display_tune_t *out)
{
    if (!out) {
        return;
    }
    xSemaphoreTakeRecursive(s_tune_mtx, portMAX_DELAY);
    *out = s_tune;
    xSemaphoreGiveRecursive(s_tune_mtx);
}

esp_err_t kk_display_tune_apply(const kk_display_tune_t *tune, bool persist)
{
    if (!tune) {
        return ESP_ERR_INVALID_ARG;
    }
    static const uint8_t base[4] = {0x60, 0xA0, 0x20, 0xE0}; /* MV+MX, MV+MY, MV, MV+MX+MY */
    uint8_t mode = tune->mode & 0x03;
    uint8_t madctl = base[mode] | (tune->bgr ? 0x08 : 0x00);

    xSemaphoreTakeRecursive(s_tune_mtx, portMAX_DELAY);
    if (!kk_display_lock(200)) {
        xSemaphoreGiveRecursive(s_tune_mtx);
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t err = kk_board_write_madctl(madctl);
    if (err == ESP_OK) {
        err = esp_lcd_panel_invert_color(kk_board_panel(), tune->invert);
        if (err != ESP_OK) {
            uint8_t previous = base[s_tune.mode & 0x03] | (s_tune.bgr ? 0x08 : 0x00);
            kk_board_write_madctl(previous);
        }
    }
    if (err != ESP_OK) {
        kk_display_unlock();
        xSemaphoreGiveRecursive(s_tune_mtx);
        return err;
    }
    s_byte_swap = tune->byte_swap;
    s_tune = *tune;
    s_tune.mode = mode;
    lv_obj_invalidate(lv_scr_act());
    kk_display_unlock();

    if (persist) {
        if (!s_tune_nvs_ok) {
            err = ESP_ERR_INVALID_STATE;
        } else {
            tune_blob_t blob = {.magic = TUNE_MAGIC, .version = TUNE_VERSION, .tune = s_tune};
            err = nvs_set_blob(s_tune_nvs, "tune", &blob, sizeof(blob));
            if (err == ESP_OK) {
                err = nvs_commit(s_tune_nvs);
            }
        }
    }
    xSemaphoreGiveRecursive(s_tune_mtx);

    ESP_LOGI(TAG, "display tune: mode=%u madctl=0x%02x invert=%d bgr=%d swap=%d gap=%u/%u", mode, madctl,
             tune->invert, tune->bgr, tune->byte_swap, tune->gap_x, tune->gap_y);
    return err;
}

esp_err_t kk_display_init(void)
{
    s_lvgl_mtx = xSemaphoreCreateRecursiveMutex();
    s_tune_mtx = xSemaphoreCreateRecursiveMutex();
    if (!s_tune_mtx) {
        return ESP_ERR_NO_MEM;
    }
    kk_display_tune_defaults(&s_tune);
    if (nvs_open("kk_disp", NVS_READWRITE, &s_tune_nvs) == ESP_OK) {
        s_tune_nvs_ok = true;
    }
    if (!s_lvgl_mtx) {
        return ESP_ERR_NO_MEM;
    }

    const size_t band_px = LCD_W * BAND_LINES;
    s_buf1 = heap_caps_malloc(band_px * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_panel_buf = heap_caps_malloc(band_px * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_shadow = heap_caps_malloc(FB_PIXELS * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_shadow) {
        s_shadow = heap_caps_malloc(FB_PIXELS * sizeof(uint16_t), MALLOC_CAP_8BIT);
    }
    if (!s_buf1 || !s_panel_buf || !s_shadow) {
        ESP_LOGE(TAG, "out of memory for draw buffers");
        return ESP_ERR_NO_MEM;
    }
    memset(s_shadow, 0, FB_PIXELS * sizeof(uint16_t));

    lv_init();
    kk_fonts_init();

    lv_disp_draw_buf_init(&s_draw_buf, s_buf1, NULL, band_px);
    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res = LCD_W;
    s_disp_drv.ver_res = LCD_H;
    s_disp_drv.flush_cb = flush_cb;
    s_disp_drv.rounder_cb = round_lcd_area;
    s_disp_drv.draw_buf = &s_draw_buf;
    s_disp = lv_disp_drv_register(&s_disp_drv);
    if (!s_disp) {
        return ESP_FAIL;
    }

    if (s_tune_nvs_ok) {
        tune_blob_t blob;
        size_t len = sizeof(blob);
        if (nvs_get_blob(s_tune_nvs, "tune", &blob, &len) == ESP_OK && len == sizeof(blob) &&
            blob.magic == TUNE_MAGIC && (blob.version == 1 || blob.version == TUNE_VERSION)) {
            s_tune = blob.tune;
            /* Translate the old landscape window while preserving other calibrations. */
            if (blob.version == 1 && s_tune.mode == 0 && s_tune.gap_x == KK_LCD_GAP_X && s_tune.gap_y == 52) {
                s_tune.gap_y = KK_LCD_GAP_Y;
            }
        }
    }
    kk_display_tune_apply(&s_tune, false);

    /* 30 ms keeps the marquee smooth while halving the redraw work (heat). */
    lv_timer_set_period(_lv_disp_get_refr_timer(s_disp), 30);

    if (xTaskCreatePinnedToCore(ui_task, "kk_ui", 8192, NULL, 5, NULL, 0) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "LVGL %d.%d ready, %dx%d, bands %dpx", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LCD_W, LCD_H,
             BAND_LINES);
    return ESP_OK;
}
