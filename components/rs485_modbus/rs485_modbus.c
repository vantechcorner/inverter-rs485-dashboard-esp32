#include "rs485_modbus.h"

#include <string.h>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "rs485";

/* Waveshare ESP32-S3-Touch-LCD-5B: SP3485, auto direction. */
#define RS485_UART      UART_NUM_1
#define RS485_TX_GPIO   44
#define RS485_RX_GPIO   43
#define RS485_BUF       256
#define RS485_TIMEOUT_MS 800

static rs485_link_t s_link = RS485_LINK_IDLE;
static bool s_ready;

static uint16_t crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            if (crc & 1) {
                crc = (crc >> 1) ^ 0xA001;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

const char *rs485_link_text(rs485_link_t link)
{
    switch (link) {
    case RS485_LINK_OK:
        return "OK";
    case RS485_LINK_TIMEOUT:
        return "TO";
    case RS485_LINK_CRC:
        return "CRC";
    case RS485_LINK_UNSUPPORTED:
        return "N/A";
    default:
        return "--";
    }
}

rs485_link_t rs485_modbus_last_link(void)
{
    return s_link;
}

esp_err_t rs485_modbus_init(uint32_t baud)
{
    if (baud < 1200) {
        baud = 9600;
    }
    uart_config_t cfg = {
        .baud_rate = (int)baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(RS485_UART, RS485_BUF * 2, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(RS485_UART, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(RS485_UART, RS485_TX_GPIO, RS485_RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    s_ready = true;
    s_link = RS485_LINK_IDLE;
    ESP_LOGI(TAG, "UART1 RS485 TX=%d RX=%d baud=%u", RS485_TX_GPIO, RS485_RX_GPIO, (unsigned)baud);
    return ESP_OK;
}

esp_err_t rs485_modbus_set_baud(uint32_t baud)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    return uart_set_baudrate(RS485_UART, baud);
}

esp_err_t rs485_modbus_read_holding(uint8_t slave, uint16_t addr, uint16_t count, uint16_t *out)
{
    if (!s_ready || !out || count == 0 || count > 64) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t req[8];
    req[0] = slave;
    req[1] = 0x03;
    req[2] = (uint8_t)(addr >> 8);
    req[3] = (uint8_t)(addr & 0xFF);
    req[4] = (uint8_t)(count >> 8);
    req[5] = (uint8_t)(count & 0xFF);
    uint16_t crc = crc16(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);
    req[7] = (uint8_t)(crc >> 8);

    uart_flush_input(RS485_UART);
    int written = uart_write_bytes(RS485_UART, req, sizeof(req));
    if (written != (int)sizeof(req)) {
        s_link = RS485_LINK_TIMEOUT;
        return ESP_FAIL;
    }
    uart_wait_tx_done(RS485_UART, pdMS_TO_TICKS(100));

    uint8_t resp[5 + 64 * 2];
    const int expect = 5 + (int)count * 2;
    int got = 0;
    TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(RS485_TIMEOUT_MS);
    while (got < expect) {
        TickType_t now = xTaskGetTickCount();
        if (now >= deadline) {
            break;
        }
        int n = uart_read_bytes(RS485_UART, resp + got, expect - got, deadline - now);
        if (n > 0) {
            got += n;
        }
    }
    if (got < 5) {
        s_link = RS485_LINK_TIMEOUT;
        return ESP_ERR_TIMEOUT;
    }
    if (resp[0] != slave || resp[1] != 0x03 || resp[2] != (uint8_t)(count * 2) || got < expect) {
        s_link = (got < expect) ? RS485_LINK_TIMEOUT : RS485_LINK_CRC;
        return ESP_ERR_INVALID_RESPONSE;
    }
    uint16_t got_crc = (uint16_t)resp[expect - 2] | ((uint16_t)resp[expect - 1] << 8);
    if (crc16(resp, (size_t)expect - 2) != got_crc) {
        s_link = RS485_LINK_CRC;
        return ESP_ERR_INVALID_CRC;
    }
    for (uint16_t i = 0; i < count; i++) {
        out[i] = ((uint16_t)resp[3 + i * 2] << 8) | resp[4 + i * 2];
    }
    s_link = RS485_LINK_OK;
    return ESP_OK;
}
