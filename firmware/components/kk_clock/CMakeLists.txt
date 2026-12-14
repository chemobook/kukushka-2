idf_component_register(
    SRCS "src/kk_clock.c"
    INCLUDE_DIRS "include"
    REQUIRES kk_i18n nvs_flash esp_netif
)
