#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_S3_RGB5_H_RES 1024
#define BSP_S3_RGB5_V_RES 600

/** CH422G reset/backlight, RGB 1024x600, LVGL, GT911. */
esp_err_t bsp_s3_rgb5_init(uint8_t backlight_pct);

#ifdef __cplusplus
}
#endif
