#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *id;
    const char *name;
    bool supported;
    uint8_t default_slave;
    uint32_t default_baud;
} inverter_profile_info_t;

size_t inverter_profile_count(void);
const inverter_profile_info_t *inverter_profile_at(size_t index);
const inverter_profile_info_t *inverter_profile_find(const char *id);

/** Poll one cycle for the named profile and publish metrics. */
esp_err_t inverter_profile_poll(const char *id, uint8_t slave);

#ifdef __cplusplus
}
#endif
