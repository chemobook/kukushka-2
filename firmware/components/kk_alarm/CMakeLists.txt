idf_component_register(
    SRCS "src/kk_alarm.c" "src/kk_alarm_logic.c"
    INCLUDE_DIRS "include"
    REQUIRES nvs_flash kk_clock
)
