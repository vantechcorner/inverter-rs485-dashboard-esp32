#include "inverter_profile.h"

#include <string.h>

#include "esp_log.h"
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

static esp_err_t read_one(uint8_t slave, uint16_t addr, uint16_t *raw)
{
    return rs485_modbus_read_holding(slave, addr, 1, raw);
}

static void publish(metric_id_t id, float value)
{
    telemetry_set_metric(id, value);
}

static esp_err_t poll_deye(uint8_t slave)
{
    uint16_t raw = 0;
    int ok = 0;
    int fail = 0;

#define POLL(addr, metric, scale, offset)                                      \
    do {                                                                       \
        if (read_one(slave, (addr), &raw) == ESP_OK) {                         \
            publish((metric), s16(raw) * (scale) + (offset));                  \
            ok++;                                                              \
        } else {                                                               \
            fail++;                                                            \
        }                                                                      \
    } while (0)

    POLL(59, METRIC_STATUS, 1.0f, 0.0f);
    POLL(70, METRIC_BATT_CHG_TODAY, 0.1f, 0.0f);
    POLL(71, METRIC_BATT_DIS_TODAY, 0.1f, 0.0f);
    POLL(182, METRIC_BATT_T, 0.1f, -100.0f);
    POLL(184, METRIC_BATT_SOC, 1.0f, 0.0f);
    POLL(183, METRIC_BATT_V, 0.01f, 0.0f);
    POLL(190, METRIC_BATT_P, 1.0f, 0.0f);
    POLL(191, METRIC_BATT_I, 0.01f, 0.0f);
    POLL(109, METRIC_PV1_V, 0.1f, 0.0f);
    POLL(110, METRIC_PV1_I, 0.1f, 0.0f);
    POLL(186, METRIC_PV1_P, 1.0f, 0.0f);
    POLL(111, METRIC_PV2_V, 0.1f, 0.0f);
    POLL(112, METRIC_PV2_I, 0.1f, 0.0f);
    POLL(187, METRIC_PV2_P, 1.0f, 0.0f);
    POLL(108, METRIC_PV_ENERGY_TODAY, 0.1f, 0.0f);
    POLL(79, METRIC_GRID_HZ, 0.01f, 0.0f);
    POLL(150, METRIC_GRID_V, 0.1f, 0.0f);
    POLL(160, METRIC_GRID_I, 0.01f, 0.0f);
    POLL(172, METRIC_GRID_P_CT, 1.0f, 0.0f);
    POLL(76, METRIC_GRID_BUY_TODAY, 0.1f, 0.0f);
    POLL(77, METRIC_GRID_SELL_TODAY, 0.1f, 0.0f);
    POLL(91, METRIC_INV_T, 0.1f, -100.0f);
    POLL(175, METRIC_INV_P, 1.0f, 0.0f);
    POLL(193, METRIC_INV_HZ, 0.01f, 0.0f);
    POLL(178, METRIC_LOAD_P, 1.0f, 0.0f);
    POLL(179, METRIC_LOAD_I, 0.01f, 0.0f);
    POLL(84, METRIC_LOAD_ENERGY_TODAY, 0.1f, 0.0f);

#undef POLL

    if (ok == 0) {
        ESP_LOGW(TAG, "Deye poll failed, link=%s", rs485_link_text(rs485_modbus_last_link()));
        return ESP_FAIL;
    }
    if (fail) {
        ESP_LOGW(TAG, "Deye poll partial ok=%d fail=%d", ok, fail);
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
        return poll_deye(slave);
    }
    return ESP_ERR_NOT_SUPPORTED;
}
