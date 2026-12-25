idf_component_register(
    SRCS "bsp_s3_rgb5.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_lcd
        driver
        esp_driver_i2c
        esp_driver_gpio
        freertos
        log
        esp_timer
        heap
        bsp_display
    PRIV_REQUIRES
        lvgl
        esp_lcd_touch
        esp_lcd_touch_gt911
)
