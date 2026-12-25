idf_component_register(
    SRCS "inverter_profile.c"
    INCLUDE_DIRS "include"
    REQUIRES rs485_modbus telemetry log
)
