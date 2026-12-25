#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char wifi_ssid[33];
    char wifi_pass[65];
    char profile[16];
    uint8_t slave_id;
    uint32_t baud;
    uint32_t stale_timeout_s;
    uint8_t backlight_pct;
    char tz[32];
    bool provisioned;
} app_config_t;

esp_err_t app_config_init(void);
const app_config_t *app_config_get(void);
bool app_config_wifi_ready(void);
esp_err_t app_config_save(const app_config_t *cfg);
esp_err_t app_config_request_setup(void);
bool app_config_setup_requested(void);

#ifdef __cplusplus
}
#endif
