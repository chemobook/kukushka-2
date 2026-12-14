idf_component_register(
    SRCS "src/kk_content.c" "src/kk_content_backoff.c" "src/kk_rss.c" "src/kk_weather_code.c"
    INCLUDE_DIRS "include"
    REQUIRES
        kk_net
        kk_settings
        kk_clock
        esp_http_client
        json
        nvs_flash
        mbedtls
        heap
)
