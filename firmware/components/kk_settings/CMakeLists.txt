idf_component_register(
    SRCS "src/kk_settings.c" "src/kk_feed_presets.c"
    INCLUDE_DIRS "include"
    REQUIRES nvs_flash esp_hw_support kk_i18n kk_clock
)
