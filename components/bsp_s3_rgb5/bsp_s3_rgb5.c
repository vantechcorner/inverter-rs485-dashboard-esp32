#include "bsp_s3_rgb5.h"
#include "bsp_display.h"

#include <stdlib.h>
#include <string.h>
#include <sys/param.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "bsp_s3_5b";

#define I2C_PORT                 I2C_NUM_0
#define I2C_SDA_GPIO             8
#define I2C_SCL_GPIO             9
#define I2C_HZ                   400000
#define TP_INT_GPIO              4

#define LCD_PCLK_HZ              (16 * 1000 * 1000)
#define LCD_HSYNC                46
#define LCD_VSYNC                3
#define LCD_DE                   5
#define LCD_PCLK                 7

/* CH422G uses a separate I2C address per function. */
#define CH422G_ADDR_MODE         0x24
#define CH422G_ADDR_OUT          0x38
#define CH422G_MODE_IO_OE        0x01
#define CH422G_EXIO_TP_RST       (1u << 1)
#define CH422G_EXIO_LCD_BL       (1u << 2)
#define CH422G_EXIO_LCD_RST      (1u << 3)
#define CH422G_EXIO_SD_CS        (1u << 4)

#define LVGL_DRAW_BUF_LINES      40
#define LVGL_TICK_PERIOD_MS      2
#define LVGL_TASK_MIN_DELAY_MS   2
#define LVGL_TASK_MAX_DELAY_MS   500
#define LVGL_TASK_STACK_SIZE     (10 * 1024)
#define LVGL_TASK_PRIORITY       5

static SemaphoreHandle_t s_lvgl_mux;
static lv_display_t *s_disp;
static esp_lcd_panel_handle_t s_panel;
static i2c_master_bus_handle_t s_i2c;
static i2c_master_dev_handle_t s_ch422_mode;
static i2c_master_dev_handle_t s_ch422_out;
static uint8_t s_exio;
static bool s_ready;

static esp_err_t ch422_write(i2c_master_dev_handle_t dev, uint8_t value)
{
    return i2c_master_transmit(dev, &value, 1, 100);
}

static esp_err_t ch422_apply(void)
{
    return ch422_write(s_ch422_out, s_exio);
}

static esp_err_t ch422_set(uint8_t mask, bool high)
{
    if (high) {
        s_exio |= mask;
    } else {
        s_exio &= (uint8_t)~mask;
    }
    return ch422_apply();
}

static esp_err_t init_i2c_and_expander(void)
{
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_PORT,
        .sda_io_num = I2C_SDA_GPIO,
        .scl_io_num = I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &s_i2c), TAG, "i2c");

    const i2c_device_config_t mode_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CH422G_ADDR_MODE,
        .scl_speed_hz = I2C_HZ,
    };
    const i2c_device_config_t out_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CH422G_ADDR_OUT,
        .scl_speed_hz = I2C_HZ,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_i2c, &mode_cfg, &s_ch422_mode), TAG, "ch422 mode");
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_i2c, &out_cfg, &s_ch422_out), TAG, "ch422 out");
    ESP_RETURN_ON_ERROR(ch422_write(s_ch422_mode, CH422G_MODE_IO_OE), TAG, "ch422 oe");

    /* SD deselected, backlight off, panel and touch held in reset. */
    s_exio = CH422G_EXIO_SD_CS;
    ESP_RETURN_ON_ERROR(ch422_apply(), TAG, "ch422 park");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(ch422_set(CH422G_EXIO_LCD_RST, true), TAG, "lcd rst");
    vTaskDelay(pdMS_TO_TICKS(20));
    return ESP_OK;
}

static esp_err_t reset_touch_controller(void)
{
    /* GT911 latches 0x5D when INT is low on the rising edge of reset. */
    const gpio_config_t int_out = {
        .pin_bit_mask = 1ULL << TP_INT_GPIO,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&int_out), TAG, "tp int");
    ESP_RETURN_ON_ERROR(gpio_set_level(TP_INT_GPIO, 0), TAG, "tp int low");
    ESP_RETURN_ON_ERROR(ch422_set(CH422G_EXIO_TP_RST, false), TAG, "tp rst low");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(ch422_set(CH422G_EXIO_TP_RST, true), TAG, "tp rst high");
    vTaskDelay(pdMS_TO_TICKS(55));
    gpio_reset_pin(TP_INT_GPIO);
    vTaskDelay(pdMS_TO_TICKS(50));
    return ESP_OK;
}

static void lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    esp_lcd_panel_handle_t panel = lv_display_get_user_data(disp);
    esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1, area->x2 + 1, area->y2 + 1, px_map);
    lv_display_flush_ready(disp);
}

static void lvgl_touch_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    esp_lcd_touch_point_data_t points[1] = {0};
    uint8_t cnt = 0;
    esp_lcd_touch_handle_t tp = lv_indev_get_user_data(indev);
    esp_lcd_touch_read_data(tp);
    if (esp_lcd_touch_get_data(tp, points, &cnt, 1) == ESP_OK && cnt > 0) {
        data->point.x = points[0].x;
        data->point.y = points[0].y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static void lvgl_tick_cb(void *arg)
{
    (void)arg;
    lv_tick_inc(LVGL_TICK_PERIOD_MS);
}

static void lvgl_port_task(void *arg)
{
    (void)arg;
    while (1) {
        xSemaphoreTake(s_lvgl_mux, portMAX_DELAY);
        uint32_t delay_ms = lv_timer_handler();
        xSemaphoreGive(s_lvgl_mux);
        delay_ms = MAX(delay_ms, LVGL_TASK_MIN_DELAY_MS);
        delay_ms = MIN(delay_ms, LVGL_TASK_MAX_DELAY_MS);
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}

static esp_err_t init_touch(void)
{
    ESP_RETURN_ON_ERROR(reset_touch_controller(), TAG, "tp reset");

    esp_lcd_panel_io_handle_t tp_io = NULL;
    esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    tp_io_config.scl_speed_hz = I2C_HZ;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(s_i2c, &tp_io_config, &tp_io), TAG, "tp io");

    esp_lcd_touch_config_t tp_cfg = {
        .x_max = BSP_S3_RGB5_H_RES,
        .y_max = BSP_S3_RGB5_V_RES,
        .rst_gpio_num = GPIO_NUM_NC,
        .int_gpio_num = GPIO_NUM_NC,
        .levels = {
            .reset = 0,
            .interrupt = 0,
        },
    };
    esp_lcd_touch_handle_t tp = NULL;
    esp_err_t err = esp_lcd_touch_new_i2c_gt911(tp_io, &tp_cfg, &tp);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "GT911 init failed: %s (UI continues without touch)", esp_err_to_name(err));
        return err;
    }

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(indev, s_disp);
    lv_indev_set_user_data(indev, tp);
    lv_indev_set_read_cb(indev, lvgl_touch_cb);
    ESP_LOGI(TAG, "GT911 touch ready");
    return ESP_OK;
}

esp_err_t bsp_display_lock(uint32_t timeout_ms)
{
    if (!s_lvgl_mux) {
        return ESP_ERR_INVALID_STATE;
    }
    TickType_t ticks = (timeout_ms == UINT32_MAX) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTake(s_lvgl_mux, ticks) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

void bsp_display_unlock(void)
{
    if (s_lvgl_mux) {
        xSemaphoreGive(s_lvgl_mux);
    }
}

lv_display_t *bsp_display_get(void)
{
    return s_ready ? s_disp : NULL;
}

void bsp_display_set_backlight(uint8_t percent)
{
    if (!s_ch422_out) {
        return;
    }
    /* Panel backlight is on/off only. */
    (void)ch422_set(CH422G_EXIO_LCD_BL, percent > 0);
}

esp_err_t bsp_s3_rgb5_init(uint8_t backlight_pct)
{
    s_lvgl_mux = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(s_lvgl_mux, ESP_ERR_NO_MEM, TAG, "lvgl mux");
    ESP_RETURN_ON_ERROR(init_i2c_and_expander(), TAG, "expander");

    esp_lcd_rgb_panel_config_t panel_cfg = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .timings = {
            .pclk_hz = LCD_PCLK_HZ,
            .h_res = BSP_S3_RGB5_H_RES,
            .v_res = BSP_S3_RGB5_V_RES,
            .hsync_pulse_width = 30,
            .hsync_back_porch = 145,
            .hsync_front_porch = 170,
            .vsync_pulse_width = 2,
            .vsync_back_porch = 23,
            .vsync_front_porch = 12,
            .flags = {
                .pclk_active_neg = true,
            },
        },
        .data_width = 16,
        .bits_per_pixel = 16,
        .num_fbs = 1,
        .bounce_buffer_size_px = BSP_S3_RGB5_H_RES * 10,
        .sram_trans_align = 4,
        .psram_trans_align = 64,
        .hsync_gpio_num = LCD_HSYNC,
        .vsync_gpio_num = LCD_VSYNC,
        .de_gpio_num = LCD_DE,
        .pclk_gpio_num = LCD_PCLK,
        .disp_gpio_num = -1,
        .data_gpio_nums = {
            14, 38, 18, 17, 10, 39, 0, 45,
            48, 47, 21, 1, 2, 42, 41, 40,
        },
        .flags = {
            .fb_in_psram = true,
        },
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_rgb_panel(&panel_cfg, &s_panel), TAG, "rgb panel");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "panel reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel), TAG, "panel init");

    lv_init();
    s_disp = lv_display_create(BSP_S3_RGB5_H_RES, BSP_S3_RGB5_V_RES);
    lv_display_set_user_data(s_disp, s_panel);
    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);

    size_t draw_sz = BSP_S3_RGB5_H_RES * LVGL_DRAW_BUF_LINES * sizeof(lv_color16_t);
    /* Draw buffers stay in PSRAM. Internal SRAM is needed later by the RGB
     * bounce buffers and the Wi-Fi driver. */
    void *buf1 = heap_caps_malloc(draw_sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    void *buf2 = heap_caps_malloc(draw_sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    ESP_RETURN_ON_FALSE(buf1 && buf2, ESP_ERR_NO_MEM, TAG, "draw buffers");
    ESP_LOGI(TAG, "LVGL draw buffers in PSRAM, %u bytes each", (unsigned)draw_sz);
    lv_display_set_buffers(s_disp, buf1, buf2, draw_sz, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_disp, lvgl_flush_cb);

    const esp_timer_create_args_t tick_args = {
        .callback = &lvgl_tick_cb,
        .name = "lvgl_tick",
    };
    esp_timer_handle_t tick_timer = NULL;
    ESP_RETURN_ON_ERROR(esp_timer_create(&tick_args, &tick_timer), TAG, "tick");
    ESP_RETURN_ON_ERROR(esp_timer_start_periodic(tick_timer, LVGL_TICK_PERIOD_MS * 1000), TAG, "tick start");

    (void)init_touch();

    BaseType_t ok = xTaskCreate(lvgl_port_task, "lvgl", LVGL_TASK_STACK_SIZE, NULL, LVGL_TASK_PRIORITY, NULL);
    ESP_RETURN_ON_FALSE(ok == pdPASS, ESP_ERR_NO_MEM, TAG, "lvgl task");

    bsp_display_set_backlight(backlight_pct);
    s_ready = true;
    ESP_LOGI(TAG, "RGB %dx%d ready, backlight %s", BSP_S3_RGB5_H_RES, BSP_S3_RGB5_V_RES,
             backlight_pct > 0 ? "on" : "off");
    return ESP_OK;
}

esp_err_t bsp_display_init(uint8_t backlight_pct)
{
    return bsp_s3_rgb5_init(backlight_pct);
}
