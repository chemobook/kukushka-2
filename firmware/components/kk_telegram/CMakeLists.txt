idf_component_register(
    SRCS "src/kk_telegram.c"
    INCLUDE_DIRS "include"
    REQUIRES
        kk_audio
        kk_clock
        kk_net
        kk_settings
        kk_ui
        esp_http_client
        json
        mbedtls
        heap
)
