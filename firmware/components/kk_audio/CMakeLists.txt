idf_component_register(
    SRCS "src/kk_audio.c"
    INCLUDE_DIRS "include"
    REQUIRES
        kk_board
        kk_chime
        esp_driver_i2s
        espressif__esp_codec_dev
)
