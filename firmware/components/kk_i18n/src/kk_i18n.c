#include "kk_i18n.h"

#include <string.h>

static int s_lang = 0;

void kk_i18n_init(void)
{
    s_lang = 0;
}

int kk_i18n_find(const char *code)
{
    if (!code) {
        return -1;
    }
    for (int i = 0; i < kk_lang_info_count; i++) {
        if (strcmp(kk_lang_info[i].code, code) == 0) {
            return i;
        }
    }
    return -1;
}

bool kk_i18n_set_lang(const char *code)
{
    int idx = kk_i18n_find(code);
    if (idx < 0) {
        return false;
    }
    s_lang = idx;
    return true;
}

const char *kk_i18n_lang(void)
{
    return kk_lang_info[s_lang].code;
}

int kk_i18n_lang_index(void)
{
    return s_lang;
}

const char *kk_i18n_code_at(int index)
{
    if (index < 0 || index >= kk_lang_info_count) {
        return kk_lang_info[0].code;
    }
    return kk_lang_info[index].code;
}

const char *kk_i18n_name_at(int index)
{
    if (index < 0 || index >= kk_lang_info_count) {
        return kk_lang_info[0].name;
    }
    return kk_lang_info[index].name;
}

const char *kk_i18n_get(kk_str_t key)
{
    if (key < 0 || key >= KK_STR_COUNT) {
        return "";
    }
    const char *s = kk_i18n_table[s_lang][key];
    if (!s || !s[0]) {
        s = kk_i18n_table[0][key];
    }
    return s ? s : "";
}

const char *kk_i18n_weekday(int wday)
{
    static const kk_str_t keys[7] = {
        KK_STR_WEEKDAY_SHORT_0, KK_STR_WEEKDAY_SHORT_1, KK_STR_WEEKDAY_SHORT_2,
        KK_STR_WEEKDAY_SHORT_3, KK_STR_WEEKDAY_SHORT_4, KK_STR_WEEKDAY_SHORT_5,
        KK_STR_WEEKDAY_SHORT_6,
    };
    if (wday < 0 || wday > 6) {
        wday = 0;
    }
    return kk_i18n_get(keys[wday]);
}

const char *kk_i18n_month(int mon)
{
    static const kk_str_t keys[12] = {
        KK_STR_MONTH_SHORT_0,  KK_STR_MONTH_SHORT_1,  KK_STR_MONTH_SHORT_2,
        KK_STR_MONTH_SHORT_3,  KK_STR_MONTH_SHORT_4,  KK_STR_MONTH_SHORT_5,
        KK_STR_MONTH_SHORT_6,  KK_STR_MONTH_SHORT_7,  KK_STR_MONTH_SHORT_8,
        KK_STR_MONTH_SHORT_9,  KK_STR_MONTH_SHORT_10, KK_STR_MONTH_SHORT_11,
    };
    if (mon < 0 || mon > 11) {
        mon = 0;
    }
    return kk_i18n_get(keys[mon]);
}
