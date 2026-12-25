#pragma once

#include <stddef.h>
#include <stdint.h>

#include "telemetry.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Holding-register map for one inverter profile.
 *
 * Read value:
 *   engineering = (int16_t)raw * scale + offset
 *
 * Add a new inverter by copying maps/deye_sg05_sg06.c, then wiring the
 * tables in inverter_profile.c. Keep addresses, scales, and write notes
 * in the map file so poll logic stays generic.
 */

typedef struct {
    uint16_t addr;
    metric_id_t metric;
    float scale;
    float offset;
    const char *name;
    const char *unit;
} modbus_read_reg_t;

typedef struct {
    uint16_t addr;
    const char *name;
    const char *note;
} modbus_write_reg_t;

#ifdef __cplusplus
}
#endif
