#include "app_config.h"
#include "bsp_display.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "inverter_profile.h"
#include "nvs_flash.h"
#include "ntp_sync.h"
#include "rs485_modbus.h"
#include "telemetry.h"
#include "ui.h"
#include "wifi_prov.h"
#include "wifi_sta.h"

#include <stdbool.h>
#include <stdint.h>

static const char *TAG = "app";
static bool s_display_ok;

static void on_ui_request_setup(void)
{
    ESP_LOGW(TAG, "Setup requested — rebooting");
    app_config_request_setup();
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_restart();
}

static void on_prov_ready(const char *ap_ssid, const char *portal_url)
{
    if (!s_display_ok) {
        return;
    }
    if (bsp_display_lock(UINT32_MAX) == ESP_OK) {
        ui_show_provisioning(ap_ssid, portal_url);
        bsp_display_unlock();
    }
}

static void poll_task(void *arg)
{
    (void)arg;
    const app_config_t *cfg = app_config_get();
    const inverter_profile_info_t *profile = inverter_profile_find(cfg->profile);
    if (!profile || !profile->supported) {
        telemetry_set_rs485(false, "N/A");
        ESP_LOGW(TAG, "Profile %s is not supported yet", cfg->profile);
        vTaskDelete(NULL);
        return;
    }

    while (1) {
        esp_err_t err = inverter_profile_poll(cfg->profile, cfg->slave_id);
        rs485_link_t link = rs485_modbus_last_link();
        bool ok = (err == ESP_OK && link == RS485_LINK_OK);
        telemetry_set_rs485(ok, rs485_link_text(ok ? RS485_LINK_OK : link));
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

static void ntp_task(void *arg)
{
    (void)arg;
    while (!wifi_sta_is_connected()) {
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    ntp_sync_start();
    vTaskDelete(NULL);
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(app_config_init());

    const app_config_t *cfg = app_config_get();
    telemetry_init(cfg->stale_timeout_s);

    s_display_ok = false;
    err = bsp_display_init(cfg->backlight_pct);
    if (err == ESP_OK) {
        s_display_ok = true;
        ESP_ERROR_CHECK(bsp_display_lock(UINT32_MAX));
        ui_init();
        ui_set_setup_request_cb(on_ui_request_setup);
        bsp_display_unlock();
        ESP_LOGI(TAG, "UI started");
    } else {
        ESP_LOGW(TAG, "Display not ready (%s)", esp_err_to_name(err));
    }

    ESP_ERROR_CHECK(rs485_modbus_init(cfg->baud));
    xTaskCreate(poll_task, "rs485_poll", 6144, NULL, 6, NULL);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    if (!app_config_wifi_ready()) {
        ESP_LOGI(TAG, "Entering SoftAP provisioning");
        err = wifi_prov_start(on_prov_ready);
        if (err == ESP_OK) {
            esp_restart();
        }
        ESP_LOGE(TAG, "Provisioning failed: %s", esp_err_to_name(err));
        return;
    }

    err = wifi_sta_start();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "WiFi STA not started");
        return;
    }
    xTaskCreate(ntp_task, "ntp_wait", 3072, NULL, 3, NULL);
}
