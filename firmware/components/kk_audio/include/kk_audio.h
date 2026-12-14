/* Kukushka 2.0 - ES8311 speaker output and alarm tone */
#ifndef KK_AUDIO_H
#define KK_AUDIO_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "kk_chime.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Bring up I2S and the ES8311 codec. Returns an error instead of aborting:
 * the caller logs it and the clock keeps running without sound. */
esp_err_t kk_audio_init(void);

/* True while the codec is usable. It drops to false while the audio task is
 * parked after repeated I2S write failures and becomes true again after the
 * channel recovers; every kk_audio_* start call is a safe no-op meanwhile. */
bool kk_audio_ready(void);

esp_err_t kk_audio_set_volume(uint8_t percent);

/* Alarm melody with a volume ramp; safe to call repeatedly. */
void kk_audio_alarm_start(void);
void kk_audio_alarm_stop(void);

/* Short confirmation beep (non-alarm). */
void kk_audio_beep(uint16_t freq_hz, uint16_t duration_ms);

/* A short tone step for notifications: a frequency, its length and a pause. */
typedef struct {
    uint16_t freq_hz;
    uint16_t duration_ms;
    uint16_t gap_ms;
} kk_beep_step_t;

/* Plays up to four tone steps through the audio task (the same path as the
 * alarm, so the I2S stream stays continuous). Skipped while an alarm or the
 * hourly signal is running. */
void kk_audio_beep_seq(const kk_beep_step_t *steps, int count, uint8_t volume);

/* One-step convenience wrapper. */
void kk_audio_beep_vol(uint16_t freq_hz, uint16_t duration_ms, uint8_t volume);

/* Non-blocking hourly signal. Returns false when audio is not ready, the
 * pattern is unknown, or an alarm is already ringing. An alarm preempts it. */
bool kk_audio_chime_start(kk_chime_id_t id, uint8_t volume);
void kk_audio_chime_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* KK_AUDIO_H */
