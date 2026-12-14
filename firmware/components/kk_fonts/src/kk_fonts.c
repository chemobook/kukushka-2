#include "kk_fonts.h"

extern const lv_font_t kk_font_clock_88;
extern const lv_font_t kk_font_clock_88_barlow;
extern const lv_font_t kk_font_clock_64_barlow;
extern const lv_font_t kk_font_clock_88_ptsans;
extern const lv_font_t kk_font_clock_88_roboto;
extern const lv_font_t kk_font_clock_64;
extern const lv_font_t kk_font_clock_64_ptsans;
extern const lv_font_t kk_font_clock_64_roboto;
extern const lv_font_t kk_font_brand_33;
extern const lv_font_t kk_font_ui_12;
extern const lv_font_t kk_font_ui_16;
extern const lv_font_t kk_font_ticker_23;
extern const lv_font_t kk_font_ticker_36;
extern const lv_font_t kk_font_news_cjk;
extern const lv_font_t kk_font_message_48;
extern const lv_font_t kk_font_message_64;
extern const lv_font_t kk_font_emoji_24;
extern const lv_font_t kk_font_temp_48;
extern const lv_font_t kk_font_ui_10;
extern const lv_font_t kk_font_ui_12_cjk;
extern const lv_font_t kk_font_ui_10_cjk;

/* The generated fonts live in flash (const). LVGL's fallback pointer has to be
 * mutable, so we keep RAM copies of the UI fonts. Glyph data is still
 * shared and stays in flash. */
static lv_font_t s_ui12;
static lv_font_t s_ui16;
static lv_font_t s_ui23;
static lv_font_t s_ticker36;
static lv_font_t s_news_cjk;
static lv_font_t s_message48;
static lv_font_t s_message64;
static lv_font_t s_cjk12;
static lv_font_t s_cjk10;
static lv_font_t s_ui10;
static bool s_ready;

void kk_fonts_init(void)
{
    if (s_ready) {
        return;
    }
    s_ui12 = kk_font_ui_12;
    s_ui16 = kk_font_ui_16;
    s_ui16.fallback = &s_cjk12;
    s_ui23 = kk_font_ticker_23;
    s_ui23.fallback = &s_cjk12;
    /* 12 px CJK + a monochrome emoji face for everything that falls back to it. */
    s_cjk12 = kk_font_ui_12_cjk;
    s_cjk12.fallback = &kk_font_emoji_24;
    s_cjk10 = kk_font_ui_10_cjk;
    s_cjk10.fallback = &kk_font_emoji_24;

    s_news_cjk = kk_font_ticker_23;
    s_news_cjk.fallback = &kk_font_news_cjk;
    s_ticker36 = kk_font_ticker_36;
    s_ticker36.fallback = &s_cjk12;
    s_message48 = kk_font_message_48;
    s_message48.fallback = &s_cjk12;
    s_message64 = kk_font_message_64;
    s_message64.fallback = &s_cjk12;
    s_ui10 = kk_font_ui_10;
    s_ui12.fallback = &s_cjk12;
    s_ui10.fallback = &s_cjk10;
    s_ready = true;
}

const lv_font_t *kk_fonts_clock88(void)
{
    return &kk_font_clock_88;
}

const lv_font_t *kk_fonts_clock88_variant(int variant)
{
    switch (variant) {
    case 1:
        return &kk_font_clock_88_ptsans;
    case 2:
        return &kk_font_clock_88_roboto;
    case 3:
        return &kk_font_clock_88_barlow;
    case 0:
    default:
        return &kk_font_clock_88;
    }
}

const lv_font_t *kk_fonts_clock64_variant(int variant)
{
    switch (variant) {
    case 1:
        return &kk_font_clock_64_ptsans;
    case 2:
        return &kk_font_clock_64_roboto;
    case 3:
        return &kk_font_clock_64_barlow;
    case 0:
    default:
        return &kk_font_clock_64;
    }
}

const lv_font_t *kk_fonts_brand33(void)
{
    return &kk_font_brand_33;
}

const lv_font_t *kk_fonts_ui12(void)
{
    return s_ready ? &s_ui12 : &kk_font_ui_12;
}

const lv_font_t *kk_fonts_ui10(void)
{
    return s_ready ? &s_ui10 : &kk_font_ui_10;
}

const lv_font_t *kk_fonts_ui16(void)
{
    return s_ready ? &s_ui16 : &kk_font_ui_16;
}

const lv_font_t *kk_fonts_ui23(void)
{
    return s_ready ? &s_ui23 : &kk_font_ticker_23;
}

const lv_font_t *kk_fonts_ticker36(void)
{
    return s_ready ? &s_ticker36 : &kk_font_ticker_36;
}

const lv_font_t *kk_fonts_message48(void)
{
    return s_ready ? &s_message48 : &kk_font_message_48;
}

const lv_font_t *kk_fonts_message64(void)
{
    return s_ready ? &s_message64 : &kk_font_message_64;
}

const lv_font_t *kk_fonts_temp48(void)
{
    return &kk_font_temp_48;
}

const lv_font_t *kk_fonts_news_cjk(void)
{
    return s_ready ? &s_news_cjk : &kk_font_news_cjk;
}
