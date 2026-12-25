#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t bsp_display_init(uint8_t backlight_pct);
esp_err_t bsp_display_lock(uint32_t timeout_ms);
void bsp_display_unlock(void);
lv_display_t *bsp_display_get(void);
void bsp_display_set_backlight(uint8_t percent);

#ifdef __cplusplus
}
#endif
