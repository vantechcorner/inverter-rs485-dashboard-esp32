idf_component_register(
    SRCS "app_main.c"
    INCLUDE_DIRS "."
    REQUIRES
        nvs_flash
        esp_event
        esp_netif
        portal
        bsp_s3_rgb5
        bsp_display
        telemetry
        ui
        inverter_profiles
        rs485_modbus
)
