#include "inverter_profile.h"

#include <string.h>

#include "deye_sg05_sg06.h"
#include "esp_log.h"
#include "modbus_map.h"
#include "rs485_modbus.h"
#include "telemetry.h"

static const char *TAG = "profile";

static const inverter_profile_info_t k_profiles[] = {
    {.id = "deye", .name = "Deye SG05/SG06", .supported = true, .default_slave = 1, .default_baud = 9600},
    {.id = "luxpower", .name = "LuxPower", .supported = false, .default_slave = 1, .default_baud = 9600},
    {.id = "powmr", .name = "PowMr", .supported = false, .default_slave = 1, .default_baud = 2400},
};

size_t inverter_profile_count(void)
{
    return sizeof(k_profiles) / sizeof(k_profiles[0]);
}

const inverter_profile_info_t *inverter_profile_at(size_t index)
{
    if (index >= inverter_profile_count()) {
        return NULL;
    }
    return &k_profiles[index];
}

const inverter_profile_info_t *inverter_profile_find(const char *id)
{
    if (!id) {
        return NULL;
    }
    for (size_t i = 0; i < inverter_profile_count(); i++) {
        if (strcmp(k_profiles[i].id, id) == 0) {
            return &k_profiles[i];
        }
    }
    return NULL;
}

static float s16(uint16_t raw)
{
    return (float)(int16_t)raw;
}

static esp_err_t poll_read_map(uint8_t slave, const char *profile_name,
                               const modbus_read_reg_t *regs, size_t count)
{
    int ok = 0;
    int fail = 0;

    for (size_t i = 0; i < count; i++) {
        uint16_t raw = 0;
        if (rs485_modbus_read_holding(slave, regs[i].addr, 1, &raw) == ESP_OK) {
            telemetry_set_metric(regs[i].metric, s16(raw) * regs[i].scale + regs[i].offset);
            ok++;
        } else {
            fail++;
        }
    }

    if (ok == 0) {
        ESP_LOGW(TAG, "%s poll failed, link=%s", profile_name,
                 rs485_link_text(rs485_modbus_last_link()));
        return ESP_FAIL;
    }
    if (fail) {
        ESP_LOGW(TAG, "%s poll partial ok=%d fail=%d", profile_name, ok, fail);
    }
    return ESP_OK;
}

esp_err_t inverter_profile_poll(const char *id, uint8_t slave)
{
    const inverter_profile_info_t *profile = inverter_profile_find(id);
    if (!profile || !profile->supported) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (strcmp(profile->id, "deye") == 0) {
        return poll_read_map(slave, "Deye", deye_sg05_read_regs, deye_sg05_read_reg_count);
    }
    return ESP_ERR_NOT_SUPPORTED;
}
