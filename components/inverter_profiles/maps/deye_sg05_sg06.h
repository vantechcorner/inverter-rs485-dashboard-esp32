#pragma once

#include "modbus_map.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Deye SG05/SG06 holding registers. See maps/README.md and deye_sg05_sg06.c. */
extern const modbus_read_reg_t deye_sg05_read_regs[];
extern const size_t deye_sg05_read_reg_count;

extern const modbus_write_reg_t *deye_sg05_write_regs;
extern const size_t deye_sg05_write_reg_count;

#ifdef __cplusplus
}
#endif
