#include "kk_chime.h"

/* The BBC / Greenwich Time Signal is six 1 kHz pips one second apart; the
 * last pip is longer and marks the hour. Kukushka starts the sequence at
 * :00:00 (not at :59:55 like the broadcast) so the signal coincides with the
 * clock's hourly transition. */
static const kk_chime_pip_t SIX_PIPS[] = {
    {0, 100, 1000, 70},
    {1000, 100, 1000, 70},
    {2000, 100, 1000, 70},
    {3000, 100, 1000, 70},
    {4000, 100, 1000, 70},
    {5000, 500, 1000, 70},
};

static const kk_chime_pattern_t PATTERNS[KK_CHIME_COUNT] = {
    [KK_CHIME_SIX_PIPS] = {
        .id = "six-pips",
        .name = "Six pips (BBC)",
        .pips = SIX_PIPS,
        .count = sizeof(SIX_PIPS) / sizeof(SIX_PIPS[0]),
        .total_ms = 5500,
    },
};

const kk_chime_pattern_t *kk_chime_pattern(kk_chime_id_t id)
{
    if (id < 0 || id >= KK_CHIME_COUNT) {
        return NULL;
    }
    return &PATTERNS[id];
}

const char *kk_chime_name(kk_chime_id_t id)
{
    const kk_chime_pattern_t *pattern = kk_chime_pattern(id);
    return pattern ? pattern->name : "?";
}

const char *kk_chime_slug(kk_chime_id_t id)
{
    const kk_chime_pattern_t *pattern = kk_chime_pattern(id);
    return pattern ? pattern->id : "";
}

bool kk_chime_pip_at(const kk_chime_pattern_t *pattern, uint32_t elapsed_ms,
                     uint16_t *freq_hz, uint8_t *amplitude,
                     uint16_t *pip_elapsed_ms, uint16_t *pip_duration_ms)
{
    if (!pattern) {
        return false;
    }
    for (size_t i = 0; i < pattern->count; i++) {
        const kk_chime_pip_t *pip = &pattern->pips[i];
        uint32_t end = (uint32_t)pip->offset_ms + pip->duration_ms;
        if (elapsed_ms >= pip->offset_ms && elapsed_ms < end) {
            if (freq_hz) {
                *freq_hz = pip->freq_hz;
            }
            if (amplitude) {
                *amplitude = pip->amplitude;
            }
            if (pip_elapsed_ms) {
                *pip_elapsed_ms = (uint16_t)(elapsed_ms - pip->offset_ms);
            }
            if (pip_duration_ms) {
                *pip_duration_ms = pip->duration_ms;
            }
            return true;
        }
    }
    return false;
}
