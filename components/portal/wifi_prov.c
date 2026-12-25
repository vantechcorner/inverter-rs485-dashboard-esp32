#include "wifi_prov.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "inverter_profile.h"
#include "lwip/sockets.h"
#include "sdkconfig.h"
#include <unistd.h>

static const char *TAG = "wifi_prov";
#define WIFI_PROV_DONE_BIT BIT0
#define DNS_PORT 53

static char s_ap_ssid[32];
static const char *s_portal_url = "http://192.168.4.1";
static EventGroupHandle_t s_events;
static httpd_handle_t s_httpd;
static bool s_active;
static TaskHandle_t s_dns_task;

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static void url_decode(char *dst, size_t dst_len, const char *src, size_t src_len)
{
    size_t di = 0;
    for (size_t i = 0; i < src_len && di + 1 < dst_len; i++) {
        char c = src[i];
        if (c == '+') {
            dst[di++] = ' ';
        } else if (c == '%' && i + 2 < src_len) {
            int hi = hex_nibble(src[i + 1]);
            int lo = hex_nibble(src[i + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[di++] = (char)((hi << 4) | lo);
                i += 2;
            } else {
                dst[di++] = c;
            }
        } else {
            dst[di++] = c;
        }
    }
    dst[di] = '\0';
}

static bool form_get(const char *body, size_t body_len, const char *key, char *out, size_t out_len)
{
    size_t key_len = strlen(key);
    const char *p = body;
    const char *end = body + body_len;
    while (p < end) {
        const char *amp = memchr(p, '&', (size_t)(end - p));
        size_t pair_len = amp ? (size_t)(amp - p) : (size_t)(end - p);
        const char *eq = memchr(p, '=', pair_len);
        if (eq) {
            size_t klen = (size_t)(eq - p);
            if (klen == key_len && strncmp(p, key, key_len) == 0) {
                url_decode(out, out_len, eq + 1, pair_len - klen - 1);
                return true;
            }
        }
        p = amp ? amp + 1 : end;
    }
    if (out_len) {
        out[0] = '\0';
    }
    return false;
}

static esp_err_t root_get(httpd_req_t *req)
{
    const app_config_t *cfg = app_config_get();
    char *page = malloc(4096);
    if (!page) {
        return ESP_ERR_NO_MEM;
    }
    int n = snprintf(page, 4096,
                     "<!DOCTYPE html><html><head><meta charset=utf-8>"
                     "<meta name=viewport content=\"width=device-width,initial-scale=1\">"
                     "<title>%s</title><style>"
                     "body{font-family:system-ui,sans-serif;margin:0;background:#12161c;color:#e6edf3}"
                     "main{max-width:420px;margin:0 auto;padding:20px}"
                     "label{display:block;margin:14px 0 6px;color:#8b949e}"
                     "input,select{width:100%%;box-sizing:border-box;padding:12px;border-radius:10px;"
                     "border:1px solid #2a303a;background:#1a1f27;color:#e6edf3}"
                     "button{width:100%%;margin-top:22px;padding:14px;border:0;border-radius:10px;"
                     "background:#58a6ff;color:#0d1117;font-weight:600}"
                     "</style></head><body><main><h1>%s</h1>"
                     "<p>WiFi and inverter RS485 profile. Save reboots the board.</p>"
                     "<form method=POST action=/save>"
                     "<label>Wi-Fi SSID</label><input name=wifi_ssid required maxlength=32 value=\"%s\">"
                     "<label>Wi-Fi password</label><input name=wifi_pass type=password maxlength=64>"
                     "<label>Inverter profile</label><select name=profile>",
                     CONFIG_INV_SETUP_TITLE, CONFIG_INV_SETUP_TITLE, cfg->wifi_ssid);
    for (size_t i = 0; i < inverter_profile_count() && n > 0 && n < 3600; i++) {
        const inverter_profile_info_t *p = inverter_profile_at(i);
        n += snprintf(page + n, 4096 - n, "<option value=\"%s\"%s%s>%s%s</option>",
                      p->id,
                      strcmp(cfg->profile, p->id) == 0 ? " selected" : "",
                      p->supported ? "" : " disabled",
                      p->name,
                      p->supported ? "" : " (not supported yet)");
    }
    if (n > 0 && n < 4000) {
        snprintf(page + n, 4096 - n,
                 "</select>"
                 "<label>RS485 slave ID</label><input name=slave type=number min=1 max=247 value=\"%u\">"
                 "<label>RS485 baud</label><input name=baud type=number min=1200 max=115200 value=\"%u\">"
                 "<button type=submit>Save and reboot</button></form>"
                 "<p>Portal %s — AP %s</p></main></body></html>",
                 cfg->slave_id, (unsigned)cfg->baud, s_portal_url, s_ap_ssid);
    }
    httpd_resp_set_type(req, "text/html");
    esp_err_t err = httpd_resp_send(req, page, HTTPD_RESP_USE_STRLEN);
    free(page);
    return err;
}

static esp_err_t captive_get(httpd_req_t *req)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t save_post(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len > 1024) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Bad body");
        return ESP_FAIL;
    }
    char *body = calloc(1, req->content_len + 1);
    if (!body) {
        return ESP_ERR_NO_MEM;
    }
    int received = 0;
    while (received < req->content_len) {
        int r = httpd_req_recv(req, body + received, req->content_len - received);
        if (r <= 0) {
            free(body);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Recv failed");
            return ESP_FAIL;
        }
        received += r;
    }

    app_config_t cfg = *app_config_get();
    char slave_buf[8] = {0};
    char baud_buf[16] = {0};
    form_get(body, (size_t)received, "wifi_ssid", cfg.wifi_ssid, sizeof(cfg.wifi_ssid));
    form_get(body, (size_t)received, "wifi_pass", cfg.wifi_pass, sizeof(cfg.wifi_pass));
    form_get(body, (size_t)received, "profile", cfg.profile, sizeof(cfg.profile));
    if (form_get(body, (size_t)received, "slave", slave_buf, sizeof(slave_buf))) {
        int slave = atoi(slave_buf);
        if (slave >= 1 && slave <= 247) {
            cfg.slave_id = (uint8_t)slave;
        }
    }
    if (form_get(body, (size_t)received, "baud", baud_buf, sizeof(baud_buf))) {
        int baud = atoi(baud_buf);
        if (baud >= 1200 && baud <= 115200) {
            cfg.baud = (uint32_t)baud;
        }
    }
    free(body);

    const inverter_profile_info_t *profile = inverter_profile_find(cfg.profile);
    if (cfg.wifi_ssid[0] == '\0' || !profile || !profile->supported) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID and a supported profile are required");
        return ESP_FAIL;
    }
    if (app_config_save(&cfg) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "NVS save failed");
        return ESP_FAIL;
    }

    const char *ok = "<html><body style=\"font-family:sans-serif;background:#12161c;color:#e6edf3;padding:24px\">"
                     "<h1>Saved</h1><p>Rebooting...</p></body></html>";
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, ok, HTTPD_RESP_USE_STRLEN);
    if (s_events) {
        xEventGroupSetBits(s_events, WIFI_PROV_DONE_BIT);
    }
    return ESP_OK;
}

static void dns_task(void *arg)
{
    (void)arg;
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        vTaskDelete(NULL);
        return;
    }
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(DNS_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(sock);
        vTaskDelete(NULL);
        return;
    }
    uint8_t buf[512];
    while (s_active) {
        struct sockaddr_in from;
        socklen_t fromlen = sizeof(from);
        int len = recvfrom(sock, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fromlen);
        if (len < 12 || (size_t)len + 16 > sizeof(buf)) {
            continue;
        }
        uint8_t resp[512];
        memcpy(resp, buf, (size_t)len);
        resp[2] = 0x81;
        resp[3] = 0x80;
        resp[6] = buf[4];
        resp[7] = buf[5];
        int pos = len;
        resp[pos++] = 0xC0;
        resp[pos++] = 0x0C;
        resp[pos++] = 0x00;
        resp[pos++] = 0x01;
        resp[pos++] = 0x00;
        resp[pos++] = 0x01;
        resp[pos++] = 0x00;
        resp[pos++] = 0x00;
        resp[pos++] = 0x00;
        resp[pos++] = 0x1E;
        resp[pos++] = 0x00;
        resp[pos++] = 0x04;
        resp[pos++] = 192;
        resp[pos++] = 168;
        resp[pos++] = 4;
        resp[pos++] = 1;
        sendto(sock, resp, pos, 0, (struct sockaddr *)&from, fromlen);
    }
    close(sock);
    s_dns_task = NULL;
    vTaskDelete(NULL);
}

static bool mac_nonzero(const uint8_t mac[6])
{
    return (mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5]) != 0;
}

void wifi_prov_make_ap_ssid(char *buf, size_t buf_len)
{
    if (!buf || buf_len == 0) {
        return;
    }
    uint8_t mac[6] = {0};
    if (esp_wifi_get_mac(WIFI_IF_AP, mac) != ESP_OK || !mac_nonzero(mac)) {
        esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    }
    snprintf(buf, buf_len, "%s-%02X%02X", CONFIG_INV_AP_PREFIX, mac[4], mac[5]);
}

const char *wifi_prov_ap_ssid(void)
{
    return s_ap_ssid[0] ? s_ap_ssid : CONFIG_INV_AP_PREFIX;
}

const char *wifi_prov_portal_url(void)
{
    return s_portal_url;
}

bool wifi_prov_is_active(void)
{
    return s_active;
}

esp_err_t wifi_prov_start(wifi_prov_ready_cb_t on_ready)
{
    s_events = xEventGroupCreate();
    if (!s_events) {
        return ESP_ERR_NO_MEM;
    }
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&init_cfg);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_wifi_set_mode(WIFI_MODE_AP);
    if (err != ESP_OK) {
        return err;
    }
    wifi_prov_make_ap_ssid(s_ap_ssid, sizeof(s_ap_ssid));

    wifi_config_t wifi_config = {0};
    strlcpy((char *)wifi_config.ap.ssid, s_ap_ssid, sizeof(wifi_config.ap.ssid));
    wifi_config.ap.ssid_len = strlen(s_ap_ssid);
    wifi_config.ap.channel = 1;
    wifi_config.ap.max_connection = 4;
    wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    err = esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_wifi_start();
    if (err != ESP_OK) {
        return err;
    }

    s_active = true;
    xTaskCreate(dns_task, "prov_dns", 3072, NULL, 5, &s_dns_task);

    httpd_config_t http_cfg = HTTPD_DEFAULT_CONFIG();
    http_cfg.server_port = 80;
    http_cfg.max_uri_handlers = 8;
    http_cfg.lru_purge_enable = true;
    err = httpd_start(&s_httpd, &http_cfg);
    if (err != ESP_OK) {
        return err;
    }
    const httpd_uri_t uri_root = {.uri = "/", .method = HTTP_GET, .handler = root_get};
    const httpd_uri_t uri_save = {.uri = "/save", .method = HTTP_POST, .handler = save_post};
    const httpd_uri_t uri_gen = {.uri = "/generate_204", .method = HTTP_GET, .handler = captive_get};
    const httpd_uri_t uri_hotspot = {.uri = "/hotspot-detect.html", .method = HTTP_GET, .handler = captive_get};
    const httpd_uri_t uri_ncsi = {.uri = "/ncsi.txt", .method = HTTP_GET, .handler = captive_get};
    httpd_register_uri_handler(s_httpd, &uri_root);
    httpd_register_uri_handler(s_httpd, &uri_save);
    httpd_register_uri_handler(s_httpd, &uri_gen);
    httpd_register_uri_handler(s_httpd, &uri_hotspot);
    httpd_register_uri_handler(s_httpd, &uri_ncsi);

    ESP_LOGI(TAG, "SoftAP \"%s\" open — %s", s_ap_ssid, s_portal_url);
    if (on_ready) {
        on_ready(s_ap_ssid, s_portal_url);
    }
    xEventGroupWaitBits(s_events, WIFI_PROV_DONE_BIT, pdTRUE, pdFALSE, portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(800));
    s_active = false;
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
    return ESP_OK;
}
