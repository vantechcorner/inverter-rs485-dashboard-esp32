#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    RS485_LINK_IDLE = 0,
    RS485_LINK_OK,
    RS485_LINK_TIMEOUT,
    RS485_LINK_CRC,
    RS485_LINK_UNSUPPORTED,
} rs485_link_t;

esp_err_t rs485_modbus_init(uint32_t baud);
esp_err_t rs485_modbus_set_baud(uint32_t baud);
esp_err_t rs485_modbus_read_holding(uint8_t slave, uint16_t addr, uint16_t count, uint16_t *out);
rs485_link_t rs485_modbus_last_link(void);
const char *rs485_link_text(rs485_link_t link);

#ifdef __cplusplus
}
#endif
