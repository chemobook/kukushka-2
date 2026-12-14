idf_component_register(
    SRCS "src/kk_net.c"
    INCLUDE_DIRS "include"
    REQUIRES
        kk_board
        kk_clock
        kk_settings
        esp_wifi
        esp_netif
        esp_event
        esp_timer
        mdns
        lwip
)
