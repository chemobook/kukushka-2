idf_component_register(
    SRCS "app_main.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_pm
        kk_alarm
        kk_audio
        kk_board
        kk_chime
        kk_clock
        kk_content
        kk_display
        kk_i18n
        kk_net
        kk_settings
        kk_ui
        kk_version
        kk_web
)
