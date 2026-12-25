#include "app_config.h"

#include <string.h>

#include "esp_log.h"
#include "inverter_profile.h"
#include "nvs.h"
#include "sdkconfig.h"

static const char *TAG = "cfg";
static const char *NVS_NS = "inv_cfg";

static app_config_t s_cfg;
static bool s_setup_requested;

static void apply_defaults(void)
{
    memset(&s_cfg, 0, sizeof(s_cfg));
    strlcpy(s_cfg.profile, "deye", sizeof(s_cfg.profile));
    s_cfg.slave_id = 1;
    s_cfg.baud = 9600;
    s_cfg.stale_timeout_s = CONFIG_INV_STALE_TIMEOUT_S;
    s_cfg.backlight_pct = (uint8_t)CONFIG_INV_BACKLIGHT_PCT;
    strlcpy(s_cfg.tz, CONFIG_INV_TZ, sizeof(s_cfg.tz));
}

esp_err_t app_config_init(void)
{
    apply_defaults();
    s_setup_requested = false;

    nvs_handle_t nvs;
    if (nvs_open(NVS_NS, NVS_READONLY, &nvs) != ESP_OK) {
        ESP_LOGI(TAG, "No saved config — RS485 defaults, SoftAP if WiFi is empty");
        return ESP_OK;
    }

    size_t len = sizeof(s_cfg.wifi_ssid);
    if (nvs_get_str(nvs, "wifi_ssid", s_cfg.wifi_ssid, &len) == ESP_OK && s_cfg.wifi_ssid[0]) {
        s_cfg.provisioned = true;
    }
    len = sizeof(s_cfg.wifi_pass);
    nvs_get_str(nvs, "wifi_pass", s_cfg.wifi_pass, &len);
    len = sizeof(s_cfg.profile);
    if (nvs_get_str(nvs, "profile", s_cfg.profile, &len) != ESP_OK || !inverter_profile_find(s_cfg.profile)) {
        strlcpy(s_cfg.profile, "deye", sizeof(s_cfg.profile));
    }
    uint8_t slave = 0;
    if (nvs_get_u8(nvs, "slave", &slave) == ESP_OK && slave >= 1 && slave <= 247) {
        s_cfg.slave_id = slave;
    }
    uint32_t baud = 0;
    if (nvs_get_u32(nvs, "baud", &baud) == ESP_OK && baud >= 1200) {
        s_cfg.baud = baud;
    }
    uint8_t force = 0;
    if (nvs_get_u8(nvs, "force_setup", &force) == ESP_OK && force) {
        s_setup_requested = true;
        s_cfg.provisioned = false;
    }
    nvs_close(nvs);

    ESP_LOGI(TAG, "profile=%s slave=%u baud=%u wifi=%s",
             s_cfg.profile, s_cfg.slave_id, (unsigned)s_cfg.baud,
             s_cfg.provisioned ? s_cfg.wifi_ssid : "(setup)");
    return ESP_OK;
}

const app_config_t *app_config_get(void)
{
    return &s_cfg;
}

bool app_config_wifi_ready(void)
{
    return s_cfg.provisioned && s_cfg.wifi_ssid[0] != '\0' && !s_setup_requested;
}

esp_err_t app_config_save(const app_config_t *cfg)
{
    if (!cfg || cfg->wifi_ssid[0] == '\0' || cfg->slave_id < 1 || cfg->slave_id > 247 || cfg->baud < 1200) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!inverter_profile_find(cfg->profile)) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(nvs, "wifi_ssid", cfg->wifi_ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(nvs, "wifi_pass", cfg->wifi_pass);
    }
    if (err == ESP_OK) {
        err = nvs_set_str(nvs, "profile", cfg->profile);
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(nvs, "slave", cfg->slave_id);
    }
    if (err == ESP_OK) {
        err = nvs_set_u32(nvs, "baud", cfg->baud);
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(nvs, "force_setup", 0);
    }
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    if (err == ESP_OK) {
        s_cfg = *cfg;
        s_cfg.provisioned = true;
        s_setup_requested = false;
    }
    return err;
}

esp_err_t app_config_request_setup(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_u8(nvs, "force_setup", 1);
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    s_setup_requested = true;
    s_cfg.provisioned = false;
    return err;
}

bool app_config_setup_requested(void)
{
    return s_setup_requested;
}
