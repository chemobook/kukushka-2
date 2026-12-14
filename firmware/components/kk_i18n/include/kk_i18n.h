/* Kukushka 2.0 - on-device string catalog */
#ifndef KK_I18N_H
#define KK_I18N_H

#include <stdbool.h>
#include "kk_i18n_keys.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KK_LANG_COUNT 6
#define KK_STR_MAX 96

typedef struct {
    const char *code;
    const char *name;
} kk_lang_info_t;

extern const kk_lang_info_t kk_lang_info[];
extern const int kk_lang_info_count;
extern const char *const kk_i18n_table[KK_LANG_COUNT][KK_STR_COUNT];

/* Reset to the default language (English). */
void kk_i18n_init(void);

/* Returns true when the code is known and becomes active. */
bool kk_i18n_set_lang(const char *code);

const char *kk_i18n_lang(void);
int kk_i18n_lang_index(void);
const char *kk_i18n_code_at(int index);
const char *kk_i18n_name_at(int index);
int kk_i18n_find(const char *code);

/* English fallback is applied per-key. */
const char *kk_i18n_get(kk_str_t key);

/* Returns the weekday (0=Sun) short name in the active language. */
const char *kk_i18n_weekday(int wday);
const char *kk_i18n_month(int mon);

#ifdef __cplusplus
}
#endif

#endif /* KK_I18N_H */
