/* Kukushka 2.0 - hourly chime patterns (pure data, host-testable) */
#ifndef KK_CHIME_H
#define KK_CHIME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    KK_CHIME_SIX_PIPS = 0, /* BBC-style pips: 5 x 100 ms + 500 ms at 1 kHz */
    KK_CHIME_COUNT
} kk_chime_id_t;

typedef struct {
    uint16_t offset_ms;   /* start relative to the beginning of the signal */
    uint16_t duration_ms; /* pip length */
    uint16_t freq_hz;
    uint8_t amplitude;    /* 0..100, relative to the configured chime volume */
} kk_chime_pip_t;

typedef struct {
    const char *id;    /* stable API id, e.g. "six-pips" */
    const char *name;  /* display name, e.g. "Six pips (BBC)" */
    const kk_chime_pip_t *pips;
    size_t count;
    uint16_t total_ms;
} kk_chime_pattern_t;

const kk_chime_pattern_t *kk_chime_pattern(kk_chime_id_t id);

const char *kk_chime_name(kk_chime_id_t id);
const char *kk_chime_slug(kk_chime_id_t id);

/* True while a pip is sounding at `elapsed_ms` after the start of the signal.
 * Fills the pip frequency/amplitude and the pip-local time/duration so the
 * caller can apply an attack/release envelope. */
bool kk_chime_pip_at(const kk_chime_pattern_t *pattern, uint32_t elapsed_ms,
                     uint16_t *freq_hz, uint8_t *amplitude,
                     uint16_t *pip_elapsed_ms, uint16_t *pip_duration_ms);

#ifdef __cplusplus
}
#endif

#endif /* KK_CHIME_H */
