/* Kukushka 2.0 - generated 4bpp LVGL fonts */
#ifndef KK_FONTS_H
#define KK_FONTS_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Call once after lv_init(). Installs the CJK fallback on the UI fonts. */
void kk_fonts_init(void);

const lv_font_t *kk_fonts_clock88(void);  /* PT Sans Narrow 700, 88 px */
/* 0 = PT Sans Narrow, 1 = PT Sans Bold, 2 = Roboto Condensed SemiBold */
const lv_font_t *kk_fonts_clock88_variant(int variant);
/* 64 px variants for the optional HH:MM:SS mode. */
const lv_font_t *kk_fonts_clock64_variant(int variant);
const lv_font_t *kk_fonts_brand33(void);  /* PT Sans Narrow 700, 33 px */
const lv_font_t *kk_fonts_ui12(void);
const lv_font_t *kk_fonts_ui16(void);
const lv_font_t *kk_fonts_ui23(void);
const lv_font_t *kk_fonts_ticker36(void);
const lv_font_t *kk_fonts_news_cjk(void);
const lv_font_t *kk_fonts_message48(void);
const lv_font_t *kk_fonts_message64(void);
const lv_font_t *kk_fonts_temp48(void);
const lv_font_t *kk_fonts_ui10(void);     /* Roboto Condensed 400, 10 px */

#ifdef __cplusplus
}
#endif

#endif /* KK_FONTS_H */
