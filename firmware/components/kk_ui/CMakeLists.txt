idf_component_register(
    SRCS "src/kk_ui.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_timer
    REQUIRES
        kk_board
        kk_display
        kk_fonts
        kk_i18n
        kk_clock
        kk_content
        kk_alarm
        kk_settings
        kk_net
        kk_version
        lvgl__lvgl
)
