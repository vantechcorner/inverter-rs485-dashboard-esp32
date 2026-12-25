#include "deye_sg05_sg06.h"

/*
 * Deye SG05/SG06 Modbus RTU holding registers (FC03 read, FC16 write).
 * Slave 1, 9600 8N1. Addresses are zero-based.
 *
 * Scales below are field-verified on SG06. Charge today is register 70;
 * discharge today is register 71.
 *
 * To add a dashboard metric: append one row here. Polling reads every row.
 */

const modbus_read_reg_t deye_sg05_read_regs[] = {
    /* Inverter */
    {.addr = 59,  .metric = METRIC_STATUS,            .scale = 1.0f,  .offset = 0.0f,    .name = "operating_status",     .unit = ""},
    {.addr = 91,  .metric = METRIC_INV_T,             .scale = 0.1f,  .offset = -100.0f, .name = "inverter_temp",        .unit = "C"},
    {.addr = 175, .metric = METRIC_INV_P,             .scale = 1.0f,  .offset = 0.0f,    .name = "inverter_power",       .unit = "W"},
    {.addr = 193, .metric = METRIC_INV_HZ,            .scale = 0.01f, .offset = 0.0f,    .name = "inverter_freq",        .unit = "Hz"},

    /* Battery */
    {.addr = 70,  .metric = METRIC_BATT_CHG_TODAY,    .scale = 0.1f,  .offset = 0.0f,    .name = "batt_charge_today",    .unit = "kWh"},
    {.addr = 71,  .metric = METRIC_BATT_DIS_TODAY,    .scale = 0.1f,  .offset = 0.0f,    .name = "batt_discharge_today", .unit = "kWh"},
    {.addr = 182, .metric = METRIC_BATT_T,            .scale = 0.1f,  .offset = -100.0f, .name = "batt_temp",            .unit = "C"},
    {.addr = 183, .metric = METRIC_BATT_V,            .scale = 0.01f, .offset = 0.0f,    .name = "batt_voltage",         .unit = "V"},
    {.addr = 184, .metric = METRIC_BATT_SOC,          .scale = 1.0f,  .offset = 0.0f,    .name = "batt_soc",             .unit = "%"},
    {.addr = 190, .metric = METRIC_BATT_P,            .scale = 1.0f,  .offset = 0.0f,    .name = "batt_power",           .unit = "W"},
    {.addr = 191, .metric = METRIC_BATT_I,            .scale = 0.01f, .offset = 0.0f,    .name = "batt_current",         .unit = "A"},

    /* PV */
    {.addr = 108, .metric = METRIC_PV_ENERGY_TODAY,   .scale = 0.1f,  .offset = 0.0f,    .name = "pv_energy_today",      .unit = "kWh"},
    {.addr = 109, .metric = METRIC_PV1_V,             .scale = 0.1f,  .offset = 0.0f,    .name = "pv1_voltage",          .unit = "V"},
    {.addr = 110, .metric = METRIC_PV1_I,             .scale = 0.1f,  .offset = 0.0f,    .name = "pv1_current",          .unit = "A"},
    {.addr = 111, .metric = METRIC_PV2_V,             .scale = 0.1f,  .offset = 0.0f,    .name = "pv2_voltage",          .unit = "V"},
    {.addr = 112, .metric = METRIC_PV2_I,             .scale = 0.1f,  .offset = 0.0f,    .name = "pv2_current",          .unit = "A"},
    {.addr = 186, .metric = METRIC_PV1_P,             .scale = 1.0f,  .offset = 0.0f,    .name = "pv1_power",            .unit = "W"},
    {.addr = 187, .metric = METRIC_PV2_P,             .scale = 1.0f,  .offset = 0.0f,    .name = "pv2_power",            .unit = "W"},

    /* Grid */
    {.addr = 76,  .metric = METRIC_GRID_BUY_TODAY,    .scale = 0.1f,  .offset = 0.0f,    .name = "grid_buy_today",       .unit = "kWh"},
    {.addr = 77,  .metric = METRIC_GRID_SELL_TODAY,   .scale = 0.1f,  .offset = 0.0f,    .name = "grid_sell_today",      .unit = "kWh"},
    {.addr = 79,  .metric = METRIC_GRID_HZ,           .scale = 0.01f, .offset = 0.0f,    .name = "grid_freq",            .unit = "Hz"},
    {.addr = 150, .metric = METRIC_GRID_V,            .scale = 0.1f,  .offset = 0.0f,    .name = "grid_voltage",         .unit = "V"},
    {.addr = 160, .metric = METRIC_GRID_I,            .scale = 0.01f, .offset = 0.0f,    .name = "grid_current",         .unit = "A"},
    {.addr = 172, .metric = METRIC_GRID_P_CT,         .scale = 1.0f,  .offset = 0.0f,    .name = "grid_power_ct",        .unit = "W"},

    /* Load */
    {.addr = 84,  .metric = METRIC_LOAD_ENERGY_TODAY, .scale = 0.1f,  .offset = 0.0f,    .name = "load_energy_today",    .unit = "kWh"},
    {.addr = 178, .metric = METRIC_LOAD_P,            .scale = 1.0f,  .offset = 0.0f,    .name = "load_power",           .unit = "W"},
    {.addr = 179, .metric = METRIC_LOAD_I,            .scale = 0.01f, .offset = 0.0f,    .name = "load_current",         .unit = "A"},
};

const size_t deye_sg05_read_reg_count =
    sizeof(deye_sg05_read_regs) / sizeof(deye_sg05_read_regs[0]);

/*
 * Write map. This dashboard is read-only today.
 * Add a verified writable holding register here before any FC16 helper uses it.
 * Confirm the address on the exact inverter model; Deye maps differ by family.
 */
const modbus_write_reg_t *deye_sg05_write_regs = NULL;
const size_t deye_sg05_write_reg_count = 0;
