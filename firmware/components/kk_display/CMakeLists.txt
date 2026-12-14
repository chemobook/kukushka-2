idf_component_register(
    SRCS "src/kk_display.c"
    INCLUDE_DIRS "include"
    REQUIRES kk_board kk_fonts lvgl__lvgl esp_lcd esp_timer nvs_flash heap
)
