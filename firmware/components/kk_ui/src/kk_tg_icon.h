/* Kukushka 2.0 - Telegram paper-plane marker (1-bit alpha, recolored).
 * The plane is stored as set bits; LVGL paints those with the image
 * recolor colour and leaves the clear bits transparent. */
#ifndef KK_TG_ICON_H
#define KK_TG_ICON_H

#include "lvgl.h"

static const uint8_t tg_icon16_map[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x7C, 0x01, 0xFC, 0x07, 0xF8, 0x3F, 0xF8,
    0x1F, 0xF8, 0x00, 0x70, 0x00, 0x70, 0x00, 0x70, 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_img_dsc_t tg_icon16 = {
    .header.cf = LV_IMG_CF_ALPHA_1BIT,
    .header.always_zero = 0,
    .header.reserved = 0,
    .header.w = 16,
    .header.h = 16,
    .data_size = sizeof(tg_icon16_map),
    .data = tg_icon16_map,
};

#endif /* KK_TG_ICON_H */
