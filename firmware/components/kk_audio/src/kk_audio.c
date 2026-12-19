#include "kk_audio.h"

#include <math.h>
#include <string.h>

#include "audio_codec_ctrl_if.h"
#include "audio_codec_data_if.h"
#include "audio_codec_gpio_if.h"
#include "es8311_codec.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "driver/i2s_std.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kk_board.h"

static const char *TAG = "kk_audio";

#define AUDIO_RATE 24000
#define CHUNK_SAMPLES 480 /* 20 ms */
#define SINE_MAX 10000
/* A failed I2S write is recoverable: reset the channel a few times, then park
 * the audio task and retry slowly. Never abort the device for audio. */
#define KK_I2S_RECOVER_ATTEMPTS 3
#define KK_I2S_RETRY_MS 10000
/* Time for the amplifier to settle before the first samples. */
#define KK_PA_SETTLE_MS 5
/* Longer than the I2S DMA queue (6 x 240 frames at 24 kHz = 60 ms). */
#define KK_DMA_DRAIN_MS 80

static i2s_chan_handle_t s_tx;
static i2s_chan_handle_t s_rx;
static esp_codec_dev_handle_t s_dev;
static volatile bool s_ready;
static volatile bool s_alarm;
static volatile bool s_chime;
static bool s_volume_dirty;
static uint8_t s_volume = 70;
static volatile uint8_t s_chime_volume = 45;
static const kk_chime_pattern_t *s_chime_pattern;
static TickType_t s_chime_start;
static kk_beep_step_t s_beep_steps[4];
static volatile int s_beep_count;
static volatile uint8_t s_beep_volume = 60;
static TickType_t s_beep_start;
static volatile bool s_beep;
static TaskHandle_t s_task;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
/* I2S recovery state, owned by the audio task. */
static bool s_tx_enabled;
static bool s_out_open;
static bool s_rx_enabled;
static int s_write_failures;

/* Release the I2S channels (also used to clean up a partially failed setup). */
static void i2s_teardown(void)
{
    if (s_tx) {
        if (s_tx_enabled) {
            i2s_channel_disable(s_tx);
            s_tx_enabled = false;
        }
        i2s_del_channel(s_tx);
        s_tx = NULL;
    }
    if (s_rx) {
        if (s_rx_enabled) {
            i2s_channel_disable(s_rx);
            s_rx_enabled = false;
        }
        i2s_del_channel(s_rx);
        s_rx = NULL;
    }
}

/* Runtime I2S errors are reported, never asserted: a codec/clock fault must
 * leave the clock (and the rest of the alarm path) running. */
static esp_err_t i2s_setup(void)
{
    if (s_tx && s_rx) {
        return ESP_OK;
    }
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;
    esp_err_t err = i2s_new_channel(&chan_cfg, &s_tx, &s_rx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_new_channel failed: %s", esp_err_to_name(err));
        s_tx = NULL;
        s_rx = NULL;
        return err;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = GPIO_NUM_18,
            .bclk = GPIO_NUM_17,
            .ws = GPIO_NUM_15,
            .dout = GPIO_NUM_14,
            .din = GPIO_NUM_16,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    err = i2s_channel_init_std_mode(s_tx, &std_cfg);
    if (err == ESP_OK) {
        err = i2s_channel_init_std_mode(s_rx, &std_cfg);
    }
    /* The channels stay disabled here. esp_codec_dev_open() enables TX only
     * while a sound plays: an enabled I2S channel keeps its DMA running and
     * holds a power-management lock that pins the CPU and APB clocks at
     * their maximum, which kept the stick warm all day. RX is never used
     * (the ES8311 runs as a DAC only). */
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S setup failed: %s", esp_err_to_name(err));
        i2s_teardown();
        return err;
    }
    return ESP_OK;
}

/* Reset the TX DMA engine without touching the codec configuration. */
static esp_err_t i2s_recover(void)
{
    if (!s_tx) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_tx_enabled) {
        esp_err_t err = i2s_channel_disable(s_tx);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            ESP_LOGW(TAG, "I2S disable failed: %s", esp_err_to_name(err));
        }
        s_tx_enabled = false;
    }
    esp_err_t err = i2s_channel_enable(s_tx);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "I2S re-enable failed: %s", esp_err_to_name(err));
        return err;
    }
    s_tx_enabled = true;
    return ESP_OK;
}

/* esp_codec_dev_open() reconfigures the slot format, which first disables
 * TX. The I2S driver logs an error for disabling a channel that is not
 * enabled, so enable it just before every open. */
static int codec_open_tx(const esp_codec_dev_sample_info_t *fs)
{
    if (i2s_channel_enable(s_tx) != ESP_OK) {
        return -1;
    }
    int ret = esp_codec_dev_open(s_dev, (esp_codec_dev_sample_info_t *)fs);
    if (ret != 0) {
        i2s_channel_disable(s_tx);
    }
    return ret;
}

static esp_err_t codec_setup(void)
{
    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = 0,
        .addr = ES8311_CODEC_DEFAULT_ADDR,
        .bus_handle = kk_board_i2c(),
    };
    const audio_codec_ctrl_if_t *ctrl = audio_codec_new_i2c_ctrl(&i2c_cfg);
    if (!ctrl) {
        return ESP_FAIL;
    }
    audio_codec_i2s_cfg_t i2s_cfg = {
        .port = I2S_NUM_0,
        .rx_handle = s_rx,
        .tx_handle = s_tx,
    };
    const audio_codec_data_if_t *data = audio_codec_new_i2s_data(&i2s_cfg);
    if (!data) {
        return ESP_FAIL;
    }

    es8311_codec_cfg_t es_cfg = {
        .ctrl_if = ctrl,
        .gpio_if = audio_codec_new_gpio(),
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = -1, /* PA is enabled through PM1_G3 */
        .pa_reverted = false,
        .master_mode = false,
        .use_mclk = true,
        .digital_mic = false,
        .invert_mclk = false,
        .invert_sclk = false,
        .hw_gain = {0},
        .mclk_div = 256,
    };
    const audio_codec_if_t *codec = es8311_codec_new(&es_cfg);
    if (!codec) {
        return ESP_FAIL;
    }
    esp_codec_dev_cfg_t dev_cfg = {
        .codec_if = codec,
        .data_if = data,
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
    };
    s_dev = esp_codec_dev_new(&dev_cfg);
    if (!s_dev) {
        return ESP_FAIL;
    }
    esp_codec_dev_sample_info_t fs = {
        .bits_per_sample = 16,
        .channel = 1,
        .sample_rate = AUDIO_RATE,
        .mclk_multiple = 256,
    };
    esp_codec_set_disable_when_closed(s_dev, true);
    /* Open once to prove the codec answers, then power it down until the
     * first sound. */
    if (codec_open_tx(&fs) != 0) {
        return ESP_FAIL;
    }
    esp_codec_dev_close(s_dev);
    return ESP_OK;
}

/* Power the output path up for playback: codec DAC, I2S TX and the speaker
 * amplifier, in that order so the amplifier never hears the clocks start. */
static bool output_open(void)
{
    if (s_out_open) {
        return true;
    }
    esp_codec_dev_sample_info_t fs = {
        .bits_per_sample = 16,
        .channel = 1,
        .sample_rate = AUDIO_RATE,
        .mclk_multiple = 256,
    };
    if (codec_open_tx(&fs) != 0) {
        ESP_LOGW(TAG, "codec open failed");
        return false;
    }
    esp_codec_dev_set_out_vol(s_dev, s_volume);
    s_tx_enabled = true;
    s_out_open = true;
    kk_board_set_speaker(true);
    vTaskDelay(pdMS_TO_TICKS(KK_PA_SETTLE_MS));
    return true;
}

/* Power the output path down once the sound has ended. */
static void output_close(void)
{
    if (!s_out_open) {
        return;
    }
    /* Let the DMA play out what is already queued before the clocks stop. */
    vTaskDelay(pdMS_TO_TICKS(KK_DMA_DRAIN_MS));
    kk_board_set_speaker(false);
    /* Also disables I2S TX, which releases the power-management lock. */
    esp_codec_dev_close(s_dev);
    s_tx_enabled = false;
    s_out_open = false;
}

esp_err_t kk_audio_init(void)
{
    esp_err_t err = i2s_setup();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S init failed (%s); alarm will be silent", esp_err_to_name(err));
        return err;
    }
    err = codec_setup();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ES8311 init failed (%s); alarm will be silent", esp_err_to_name(err));
        return err;
    }
    s_ready = true;
    s_write_failures = 0;
    ESP_LOGI(TAG, "ES8311 ready @ %d Hz, volume %u", AUDIO_RATE, s_volume);
    return ESP_OK;
}

bool kk_audio_ready(void)
{
    return s_ready;
}

esp_err_t kk_audio_set_volume(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    s_volume = percent;
    if (s_dev) {
        esp_codec_dev_set_out_vol(s_dev, percent);
    }
    return ESP_OK;
}

/* --- sine synthesis -------------------------------------------------------
 *
 * All tones are fixed-frequency sines, so the write path must not call libm
 * sin() per sample: on the ESP32-S3 doubles are software emulated and the old
 * code spent a large slice of the audio task budget inside sin(). A
 * 1024-entry table (one full cycle, int16 in flash) is read with linear
 * interpolation; the interpolation error is far below the 16-bit output step,
 * so the tones keep their character and envelope. Phase is kept as a table
 * position in [0, SINE_LUT_SIZE) instead of radians, so only one multiply-add
 * per sample remains.
 *
 * NOTE: this must stay in sync with tools/gen_chime_previews.py, which models
 * the same waveforms in Python and does not use this table. */
#define SINE_LUT_BITS 10
#define SINE_LUT_SIZE (1 << SINE_LUT_BITS)      /* 1024 entries per cycle */
#define SINE_LUT_MASK (SINE_LUT_SIZE - 1)
#define SINE_LUT_SCALE (1.0f / 32767.0f)

/* round(32767 * sin(2*pi*i/1024)) for i = 0..1024. The extra guard entry keeps
 * linear interpolation across the cycle wrap branch-free. */
static const int16_t SINE_LUT[SINE_LUT_SIZE + 1] = {
         0,    201,    402,    603,    804,   1005,   1206,   1407,   1608,   1809,   2009,   2210,
      2410,   2611,   2811,   3012,   3212,   3412,   3612,   3811,   4011,   4210,   4410,   4609,
      4808,   5007,   5205,   5404,   5602,   5800,   5998,   6195,   6393,   6590,   6786,   6983,
      7179,   7375,   7571,   7767,   7962,   8157,   8351,   8545,   8739,   8933,   9126,   9319,
      9512,   9704,   9896,  10087,  10278,  10469,  10659,  10849,  11039,  11228,  11417,  11605,
     11793,  11980,  12167,  12353,  12539,  12725,  12910,  13094,  13279,  13462,  13645,  13828,
     14010,  14191,  14372,  14553,  14732,  14912,  15090,  15269,  15446,  15623,  15800,  15976,
     16151,  16325,  16499,  16673,  16846,  17018,  17189,  17360,  17530,  17700,  17869,  18037,
     18204,  18371,  18537,  18703,  18868,  19032,  19195,  19357,  19519,  19680,  19841,  20000,
     20159,  20317,  20475,  20631,  20787,  20942,  21096,  21250,  21403,  21554,  21705,  21856,
     22005,  22154,  22301,  22448,  22594,  22739,  22884,  23027,  23170,  23311,  23452,  23592,
     23731,  23870,  24007,  24143,  24279,  24413,  24547,  24680,  24811,  24942,  25072,  25201,
     25329,  25456,  25582,  25708,  25832,  25955,  26077,  26198,  26319,  26438,  26556,  26674,
     26790,  26905,  27019,  27133,  27245,  27356,  27466,  27575,  27683,  27790,  27896,  28001,
     28105,  28208,  28310,  28411,  28510,  28609,  28706,  28803,  28898,  28992,  29085,  29177,
     29268,  29358,  29447,  29534,  29621,  29706,  29791,  29874,  29956,  30037,  30117,  30195,
     30273,  30349,  30424,  30498,  30571,  30643,  30714,  30783,  30852,  30919,  30985,  31050,
     31113,  31176,  31237,  31297,  31356,  31414,  31470,  31526,  31580,  31633,  31685,  31736,
     31785,  31833,  31880,  31926,  31971,  32014,  32057,  32098,  32137,  32176,  32213,  32250,
     32285,  32318,  32351,  32382,  32412,  32441,  32469,  32495,  32521,  32545,  32567,  32589,
     32609,  32628,  32646,  32663,  32678,  32692,  32705,  32717,  32728,  32737,  32745,  32752,
     32757,  32761,  32765,  32766,  32767,  32766,  32765,  32761,  32757,  32752,  32745,  32737,
     32728,  32717,  32705,  32692,  32678,  32663,  32646,  32628,  32609,  32589,  32567,  32545,
     32521,  32495,  32469,  32441,  32412,  32382,  32351,  32318,  32285,  32250,  32213,  32176,
     32137,  32098,  32057,  32014,  31971,  31926,  31880,  31833,  31785,  31736,  31685,  31633,
     31580,  31526,  31470,  31414,  31356,  31297,  31237,  31176,  31113,  31050,  30985,  30919,
     30852,  30783,  30714,  30643,  30571,  30498,  30424,  30349,  30273,  30195,  30117,  30037,
     29956,  29874,  29791,  29706,  29621,  29534,  29447,  29358,  29268,  29177,  29085,  28992,
     28898,  28803,  28706,  28609,  28510,  28411,  28310,  28208,  28105,  28001,  27896,  27790,
     27683,  27575,  27466,  27356,  27245,  27133,  27019,  26905,  26790,  26674,  26556,  26438,
     26319,  26198,  26077,  25955,  25832,  25708,  25582,  25456,  25329,  25201,  25072,  24942,
     24811,  24680,  24547,  24413,  24279,  24143,  24007,  23870,  23731,  23592,  23452,  23311,
     23170,  23027,  22884,  22739,  22594,  22448,  22301,  22154,  22005,  21856,  21705,  21554,
     21403,  21250,  21096,  20942,  20787,  20631,  20475,  20317,  20159,  20000,  19841,  19680,
     19519,  19357,  19195,  19032,  18868,  18703,  18537,  18371,  18204,  18037,  17869,  17700,
     17530,  17360,  17189,  17018,  16846,  16673,  16499,  16325,  16151,  15976,  15800,  15623,
     15446,  15269,  15090,  14912,  14732,  14553,  14372,  14191,  14010,  13828,  13645,  13462,
     13279,  13094,  12910,  12725,  12539,  12353,  12167,  11980,  11793,  11605,  11417,  11228,
     11039,  10849,  10659,  10469,  10278,  10087,   9896,   9704,   9512,   9319,   9126,   8933,
      8739,   8545,   8351,   8157,   7962,   7767,   7571,   7375,   7179,   6983,   6786,   6590,
      6393,   6195,   5998,   5800,   5602,   5404,   5205,   5007,   4808,   4609,   4410,   4210,
      4011,   3811,   3612,   3412,   3212,   3012,   2811,   2611,   2410,   2210,   2009,   1809,
      1608,   1407,   1206,   1005,    804,    603,    402,    201,      0,   -201,   -402,   -603,
      -804,  -1005,  -1206,  -1407,  -1608,  -1809,  -2009,  -2210,  -2410,  -2611,  -2811,  -3012,
     -3212,  -3412,  -3612,  -3811,  -4011,  -4210,  -4410,  -4609,  -4808,  -5007,  -5205,  -5404,
     -5602,  -5800,  -5998,  -6195,  -6393,  -6590,  -6786,  -6983,  -7179,  -7375,  -7571,  -7767,
     -7962,  -8157,  -8351,  -8545,  -8739,  -8933,  -9126,  -9319,  -9512,  -9704,  -9896, -10087,
    -10278, -10469, -10659, -10849, -11039, -11228, -11417, -11605, -11793, -11980, -12167, -12353,
    -12539, -12725, -12910, -13094, -13279, -13462, -13645, -13828, -14010, -14191, -14372, -14553,
    -14732, -14912, -15090, -15269, -15446, -15623, -15800, -15976, -16151, -16325, -16499, -16673,
    -16846, -17018, -17189, -17360, -17530, -17700, -17869, -18037, -18204, -18371, -18537, -18703,
    -18868, -19032, -19195, -19357, -19519, -19680, -19841, -20000, -20159, -20317, -20475, -20631,
    -20787, -20942, -21096, -21250, -21403, -21554, -21705, -21856, -22005, -22154, -22301, -22448,
    -22594, -22739, -22884, -23027, -23170, -23311, -23452, -23592, -23731, -23870, -24007, -24143,
    -24279, -24413, -24547, -24680, -24811, -24942, -25072, -25201, -25329, -25456, -25582, -25708,
    -25832, -25955, -26077, -26198, -26319, -26438, -26556, -26674, -26790, -26905, -27019, -27133,
    -27245, -27356, -27466, -27575, -27683, -27790, -27896, -28001, -28105, -28208, -28310, -28411,
    -28510, -28609, -28706, -28803, -28898, -28992, -29085, -29177, -29268, -29358, -29447, -29534,
    -29621, -29706, -29791, -29874, -29956, -30037, -30117, -30195, -30273, -30349, -30424, -30498,
    -30571, -30643, -30714, -30783, -30852, -30919, -30985, -31050, -31113, -31176, -31237, -31297,
    -31356, -31414, -31470, -31526, -31580, -31633, -31685, -31736, -31785, -31833, -31880, -31926,
    -31971, -32014, -32057, -32098, -32137, -32176, -32213, -32250, -32285, -32318, -32351, -32382,
    -32412, -32441, -32469, -32495, -32521, -32545, -32567, -32589, -32609, -32628, -32646, -32663,
    -32678, -32692, -32705, -32717, -32728, -32737, -32745, -32752, -32757, -32761, -32765, -32766,
    -32767, -32766, -32765, -32761, -32757, -32752, -32745, -32737, -32728, -32717, -32705, -32692,
    -32678, -32663, -32646, -32628, -32609, -32589, -32567, -32545, -32521, -32495, -32469, -32441,
    -32412, -32382, -32351, -32318, -32285, -32250, -32213, -32176, -32137, -32098, -32057, -32014,
    -31971, -31926, -31880, -31833, -31785, -31736, -31685, -31633, -31580, -31526, -31470, -31414,
    -31356, -31297, -31237, -31176, -31113, -31050, -30985, -30919, -30852, -30783, -30714, -30643,
    -30571, -30498, -30424, -30349, -30273, -30195, -30117, -30037, -29956, -29874, -29791, -29706,
    -29621, -29534, -29447, -29358, -29268, -29177, -29085, -28992, -28898, -28803, -28706, -28609,
    -28510, -28411, -28310, -28208, -28105, -28001, -27896, -27790, -27683, -27575, -27466, -27356,
    -27245, -27133, -27019, -26905, -26790, -26674, -26556, -26438, -26319, -26198, -26077, -25955,
    -25832, -25708, -25582, -25456, -25329, -25201, -25072, -24942, -24811, -24680, -24547, -24413,
    -24279, -24143, -24007, -23870, -23731, -23592, -23452, -23311, -23170, -23027, -22884, -22739,
    -22594, -22448, -22301, -22154, -22005, -21856, -21705, -21554, -21403, -21250, -21096, -20942,
    -20787, -20631, -20475, -20317, -20159, -20000, -19841, -19680, -19519, -19357, -19195, -19032,
    -18868, -18703, -18537, -18371, -18204, -18037, -17869, -17700, -17530, -17360, -17189, -17018,
    -16846, -16673, -16499, -16325, -16151, -15976, -15800, -15623, -15446, -15269, -15090, -14912,
    -14732, -14553, -14372, -14191, -14010, -13828, -13645, -13462, -13279, -13094, -12910, -12725,
    -12539, -12353, -12167, -11980, -11793, -11605, -11417, -11228, -11039, -10849, -10659, -10469,
    -10278, -10087,  -9896,  -9704,  -9512,  -9319,  -9126,  -8933,  -8739,  -8545,  -8351,  -8157,
     -7962,  -7767,  -7571,  -7375,  -7179,  -6983,  -6786,  -6590,  -6393,  -6195,  -5998,  -5800,
     -5602,  -5404,  -5205,  -5007,  -4808,  -4609,  -4410,  -4210,  -4011,  -3811,  -3612,  -3412,
     -3212,  -3012,  -2811,  -2611,  -2410,  -2210,  -2009,  -1809,  -1608,  -1407,  -1206,  -1005,
      -804,   -603,   -402,   -201,      0,};


/* sin(2*pi*position/SINE_LUT_SIZE) with linear interpolation between table
 * entries. position is a phase in table units, always in [0, SINE_LUT_SIZE). */
static inline float sine_lut(double position)
{
    unsigned idx = (unsigned)position & SINE_LUT_MASK;
    float frac = (float)(position - (double)(unsigned)position);
    float a = (float)SINE_LUT[idx];
    float b = (float)SINE_LUT[idx + 1];
    return (a + (b - a) * frac) * SINE_LUT_SCALE;
}

/* Advances a table-position phase by step, keeping it inside one cycle. */
static inline void phase_advance(double *phase, double step)
{
    *phase += step;
    if (*phase >= (double)SINE_LUT_SIZE) {
        *phase -= (double)SINE_LUT_SIZE;
    }
}

static void fill_tone(int16_t *buf, int samples, double *phase, double freq, float amp)
{
    const double step = freq * (double)SINE_LUT_SIZE / (double)AUDIO_RATE;
    for (int i = 0; i < samples; i++) {
        buf[i] = (int16_t)(sine_lut(*phase) * amp);
        phase_advance(phase, step);
    }
}

static void fill_chime_chunk(int16_t *buf, int samples, uint32_t start_ms,
                             const kk_chime_pattern_t *pattern, uint8_t volume,
                             double *phase)
{
    const uint32_t edge_ms = 5;
    const double gain = (double)(volume > 100 ? 100 : volume) / 100.0;

    for (int i = 0; i < samples; i++) {
        uint32_t elapsed = start_ms + (uint32_t)((uint64_t)i * 1000 / AUDIO_RATE);
        uint16_t freq = 0;
        uint16_t pip_elapsed = 0;
        uint16_t pip_duration = 0;
        uint8_t amp = 0;
        if (!kk_chime_pip_at(pattern, elapsed, &freq, &amp, &pip_elapsed, &pip_duration)) {
            buf[i] = 0;
            *phase = 0;
            continue;
        }

        double env = 1.0;
        if (pip_elapsed < edge_ms) {
            env = (double)pip_elapsed / (double)edge_ms;
        }
        uint32_t remaining = pip_duration > pip_elapsed ? pip_duration - pip_elapsed : 0;
        if (remaining < edge_ms) {
            double release = (double)remaining / (double)edge_ms;
            if (release < env) {
                env = release;
            }
        }

        double amplitude = (double)SINE_MAX * ((double)amp / 100.0) * gain;
        buf[i] = (int16_t)(sine_lut(*phase) * amplitude * env);
        phase_advance(phase, (double)freq * (double)SINE_LUT_SIZE / (double)AUDIO_RATE);
    }
}

static void fill_beep_chunk(int16_t *buf, int samples, uint32_t start_ms,
                            const kk_beep_step_t *steps, int count, uint8_t volume,
                            double *phase)
{
    const uint32_t edge_ms = 5;
    const double gain = (double)(volume > 100 ? 100 : volume) / 100.0;
    const double amplitude = (double)SINE_MAX * 0.5 * gain;
    for (int i = 0; i < samples; i++) {
        uint32_t t = start_ms + (uint32_t)((uint64_t)i * 1000 / AUDIO_RATE);
        uint32_t offset = 0;
        uint32_t local = 0;
        uint16_t freq = 0;
        uint16_t duration = 0;
        for (int k = 0; k < count; k++) {
            uint32_t span = (uint32_t)steps[k].duration_ms + steps[k].gap_ms;
            if (t < offset + span) {
                if (t < offset + steps[k].duration_ms) {
                    freq = steps[k].freq_hz;
                    duration = steps[k].duration_ms;
                    local = t - offset;
                }
                break;
            }
            offset += span;
        }
        if (freq == 0 || duration == 0) {
            buf[i] = 0;
            *phase = 0;
            continue;
        }
        double env = 1.0;
        if (local < edge_ms) {
            env = (double)local / (double)edge_ms;
        }
        uint32_t remaining = duration > local ? duration - local : 0;
        if (remaining < edge_ms) {
            double release = (double)remaining / (double)edge_ms;
            if (release < env) {
                env = release;
            }
        }
        buf[i] = (int16_t)(sine_lut(*phase) * amplitude * env);
        phase_advance(phase, (double)freq * (double)SINE_LUT_SIZE / (double)AUDIO_RATE);
    }
}

static void audio_task(void *arg)
{
    (void)arg;
    int16_t buf[CHUNK_SAMPLES];
    double phase = 0;
    TickType_t alarm_start = 0;
    bool was_alarm = false;

    for (;;) {
        if (!s_ready) {
            /* Parked after repeated I2S write failures: silence the output,
             * retry the channel slowly and keep the task alive. Never spin. */
            taskENTER_CRITICAL(&s_lock);
            s_alarm = false;
            s_chime = false;
            s_beep = false;
            taskEXIT_CRITICAL(&s_lock);
            output_close();
            vTaskDelay(pdMS_TO_TICKS(KK_I2S_RETRY_MS));
            /* The next sound reopens the codec and the channel from scratch;
             * a write failure then parks the output again. */
            s_write_failures = 0;
            s_ready = true;
            ESP_LOGI(TAG, "audio output re-armed");
            continue;
        }
        if (!s_alarm && !s_chime && !s_beep) {
            output_close();
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            phase = 0;
            was_alarm = false;
            continue;
        }
        if (!output_open()) {
            s_write_failures = 0;
            s_ready = false;
            continue;
        }
        if (s_volume_dirty) {
            s_volume_dirty = false;
            esp_codec_dev_set_out_vol(s_dev, s_volume);
        }
        if (!s_alarm) {
            was_alarm = false;
        }

        if (s_alarm) {
            if (!was_alarm) {
                alarm_start = xTaskGetTickCount();
                was_alarm = true;
                phase = 0;
            }
            uint32_t elapsed_ms = (uint32_t)((xTaskGetTickCount() - alarm_start) * portTICK_PERIOD_MS);
            /* melody: 880 Hz 300 ms, 640 Hz 300 ms, pause 500 ms */
            uint32_t t = elapsed_ms % 1100;
            double freq = 0;
            if (t < 300) {
                freq = 880;
            } else if (t < 600) {
                freq = 640;
            }

            /* ramp 35% -> 100% over 25 s */
            float amp = 0.35f + 0.65f * (elapsed_ms > 25000 ? 1.0f : (float)elapsed_ms / 25000.0f);
            if (s_volume < 100) {
                amp *= (float)s_volume / 100.0f;
            }
            if (freq > 0) {
                fill_tone(buf, CHUNK_SAMPLES, &phase, freq, amp * SINE_MAX);
            } else {
                memset(buf, 0, sizeof(buf));
                phase = 0;
            }
        } else if (s_beep) {
            taskENTER_CRITICAL(&s_lock);
            int count = s_beep_count;
            uint8_t beep_volume = s_beep_volume;
            TickType_t beep_started = s_beep_start;
            kk_beep_step_t steps[4];
            memcpy(steps, (const void *)s_beep_steps, sizeof(steps));
            taskEXIT_CRITICAL(&s_lock);

            uint32_t total_ms = 0;
            for (int i = 0; i < count; i++) {
                total_ms += (uint32_t)steps[i].duration_ms + steps[i].gap_ms;
            }
            uint32_t elapsed_ms =
                (uint32_t)((xTaskGetTickCount() - beep_started) * portTICK_PERIOD_MS);
            if (elapsed_ms >= total_ms) {
                taskENTER_CRITICAL(&s_lock);
                s_beep = false;
                taskEXIT_CRITICAL(&s_lock);
                memset(buf, 0, sizeof(buf));
            } else {
                fill_beep_chunk(buf, CHUNK_SAMPLES, elapsed_ms, steps, count, beep_volume, &phase);
            }
        } else {
            taskENTER_CRITICAL(&s_lock);
            const kk_chime_pattern_t *pattern = s_chime_pattern;
            uint8_t volume = s_chime_volume;
            TickType_t started = s_chime_start;
            taskEXIT_CRITICAL(&s_lock);
            uint32_t elapsed_ms = (uint32_t)((xTaskGetTickCount() - started) * portTICK_PERIOD_MS);
            if (!pattern || elapsed_ms >= pattern->total_ms) {
                taskENTER_CRITICAL(&s_lock);
                s_chime = false;
                taskEXIT_CRITICAL(&s_lock);
                memset(buf, 0, sizeof(buf));
            } else {
                fill_chime_chunk(buf, CHUNK_SAMPLES, elapsed_ms, pattern, volume, &phase);
            }
        }
        int wr = esp_codec_dev_write(s_dev, buf, sizeof(buf));
        if (wr == ESP_CODEC_DEV_OK) {
            s_write_failures = 0;
            continue;
        }
        /* I2S underrun/timeout or a codec state error is recoverable: reset the
         * channel a few times, then park. A failed write can block for ~1 s
         * inside the codec driver, so this path never spins at 100% CPU. */
        if (s_write_failures < KK_I2S_RECOVER_ATTEMPTS) {
            s_write_failures++;
            ESP_LOGW(TAG, "I2S write failed (%d), recovery %d/%d", wr, s_write_failures,
                     KK_I2S_RECOVER_ATTEMPTS);
            if (i2s_recover() != ESP_OK) {
                s_write_failures = KK_I2S_RECOVER_ATTEMPTS;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        s_write_failures = 0;
        s_ready = false;
        ESP_LOGE(TAG, "I2S output keeps failing; audio parked, the clock keeps running");
    }
}

static bool ensure_task(void)
{
    if (s_task) {
        return true;
    }
    if (xTaskCreatePinnedToCore(audio_task, "kk_audio", 4096, NULL, 4, &s_task, 0) != pdPASS) {
        ESP_LOGE(TAG, "cannot create audio task");
        s_task = NULL;
        return false;
    }
    return true;
}

void kk_audio_alarm_start(void)
{
    if (!s_ready) {
        return;
    }
    taskENTER_CRITICAL(&s_lock);
    s_chime = false;
    s_alarm = true;
    taskEXIT_CRITICAL(&s_lock);
    if (!ensure_task()) {
        taskENTER_CRITICAL(&s_lock);
        s_alarm = false;
        taskEXIT_CRITICAL(&s_lock);
        return;
    }
    xTaskNotifyGive(s_task);
}

void kk_audio_alarm_stop(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_alarm = false;
    taskEXIT_CRITICAL(&s_lock);
}

bool kk_audio_chime_start(kk_chime_id_t id, uint8_t volume)
{
    if (!s_ready) {
        return false;
    }
    const kk_chime_pattern_t *pattern = kk_chime_pattern(id);
    if (!pattern) {
        return false;
    }
    taskENTER_CRITICAL(&s_lock);
    if (s_alarm || s_chime) {
        taskEXIT_CRITICAL(&s_lock);
        return false;
    }
    s_chime_pattern = pattern;
    s_chime_volume = volume > 100 ? 100 : volume;
    s_chime_start = xTaskGetTickCount();
    s_chime = true;
    taskEXIT_CRITICAL(&s_lock);
    if (!ensure_task()) {
        taskENTER_CRITICAL(&s_lock);
        s_chime = false;
        taskEXIT_CRITICAL(&s_lock);
        return false;
    }
    xTaskNotifyGive(s_task);
    return true;
}

void kk_audio_chime_stop(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_chime = false;
    taskEXIT_CRITICAL(&s_lock);
}

void kk_audio_beep(uint16_t freq_hz, uint16_t duration_ms)
{
    kk_audio_beep_vol(freq_hz, duration_ms, 100);
}

void kk_audio_beep_seq(const kk_beep_step_t *steps, int count, uint8_t volume)
{
    if (!s_ready || !steps || count <= 0 || volume == 0) {
        return;
    }
    if (count > (int)(sizeof(s_beep_steps) / sizeof(s_beep_steps[0]))) {
        count = (int)(sizeof(s_beep_steps) / sizeof(s_beep_steps[0]));
    }
    taskENTER_CRITICAL(&s_lock);
    if (s_alarm || s_chime || s_beep) {
        taskEXIT_CRITICAL(&s_lock);
        return;
    }
    for (int i = 0; i < count; i++) {
        s_beep_steps[i] = steps[i];
    }
    s_beep_count = count;
    s_beep_volume = volume > 100 ? 100 : volume;
    s_beep_start = xTaskGetTickCount();
    s_beep = true;
    taskEXIT_CRITICAL(&s_lock);
    if (!ensure_task()) {
        taskENTER_CRITICAL(&s_lock);
        s_beep = false;
        taskEXIT_CRITICAL(&s_lock);
        return;
    }
    xTaskNotifyGive(s_task);
}

void kk_audio_beep_vol(uint16_t freq_hz, uint16_t duration_ms, uint8_t volume)
{
    const kk_beep_step_t step = {.freq_hz = freq_hz, .duration_ms = duration_ms, .gap_ms = 0};
    kk_audio_beep_seq(&step, 1, volume);
}
