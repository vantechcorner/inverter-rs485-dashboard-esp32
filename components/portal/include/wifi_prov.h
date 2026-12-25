#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

const char *wifi_prov_ap_ssid(void);
void wifi_prov_make_ap_ssid(char *buf, size_t buf_len);
const char *wifi_prov_portal_url(void);
bool wifi_prov_is_active(void);

typedef void (*wifi_prov_ready_cb_t)(const char *ap_ssid, const char *portal_url);

esp_err_t wifi_prov_start(wifi_prov_ready_cb_t on_ready);

#ifdef __cplusplus
}
#endif
