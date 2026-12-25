idf_component_register(
    SRCS "rs485_modbus.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_driver_uart esp_driver_gpio log freertos
)
