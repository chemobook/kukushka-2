idf_component_register(
    SRCS "src/kk_board.c" "src/kk_board_pmic.cpp"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_lcd
        esp_driver_spi
        esp_driver_i2c
        esp_driver_ledc
        esp_driver_gpio
        esp_driver_tsens
        esp_hw_support
        m5stack__m5pm1
)
