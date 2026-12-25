idf_component_register(
    SRCS "inverter_profile.c" "maps/deye_sg05_sg06.c"
    INCLUDE_DIRS "include" "maps"
    REQUIRES rs485_modbus telemetry log
)
