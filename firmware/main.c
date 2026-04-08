/*
 * main.c
 * Estrotech — LoRa Sensor Network — Main Gateway
 * ESP-IDF v5.x
 *
 * This is the main entry point. app_main() replaces Arduino's setup()+loop().
 *
 * Libraries / components needed in idf_component.yml or CMakeLists.txt:
 *   - esp_wifi        (built-in ESP-IDF)
 *   - esp_http_server (built-in ESP-IDF)
 *   - nvs_flash       (built-in ESP-IDF)
 *   - spiffs          (built-in ESP-IDF)
 *   - driver/spi_master (built-in ESP-IDF)
 */

#include <string.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "esp_spiffs.h"

#include "config.h"
#include "node_store.h"
#include "http_handler.h"
#include "websocket_handler.h"
#include "lora_handler.h"

// ── WiFi AP setup ─────────────────────────────────────────
static void wifi_init_ap(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t ap_config = {
        .ap = {
            .ssid            = WIFI_AP_SSID,
            .password        = WIFI_AP_PASS,
            .ssid_len        = strlen(WIFI_AP_SSID),
            .channel         = 6,
            .authmode        = WIFI_AUTH_WPA2_PSK,
            .max_connection  = 4,
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG_MAIN, "WiFi AP started — SSID: %s  IP: %s",
             WIFI_AP_SSID, GATEWAY_IP);
}

// ── SPIFFS init ───────────────────────────────────────────
static void spiffs_init(void) {
    esp_vfs_spiffs_conf_t conf = {
        .base_path              = "/spiffs",
        .partition_label        = NULL,
        .max_files              = 5,
        .format_if_mount_failed = false,
    };
    esp_err_t ret = esp_vfs_spiffs_register(&conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG_MAIN, "SPIFFS mount failed: %s — upload SPIFFS image",
                 esp_err_to_name(ret));
        return;
    }
    size_t total = 0, used = 0;
    esp_spiffs_info(NULL, &total, &used);
    ESP_LOGI(TAG_MAIN, "SPIFFS mounted — %d/%d bytes used", used, total);
}

// ── HTTP + WS server start ────────────────────────────────
static httpd_handle_t start_server(void) {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port         = HTTP_PORT;
    config.max_open_sockets    = 7;
    config.lru_purge_enable    = true;

    httpd_handle_t server = NULL;
    ESP_ERROR_CHECK(httpd_start(&server, &config));

    http_register_handlers(server);
    ws_init(server);

    ESP_LOGI(TAG_MAIN, "HTTP + WebSocket server running on port %d", HTTP_PORT);
    return server;
}

// ── LoRa polling task ─────────────────────────────────────
// Runs in its own FreeRTOS task — polls radio continuously
static void lora_task(void *pvParameters) {
    ESP_LOGI(TAG_MAIN, "LoRa poll task started");
    while (1) {
        lora_update();
        vTaskDelay(pdMS_TO_TICKS(10));  // poll every 10 ms
    }
}

// ── app_main ──────────────────────────────────────────────
// This is the ESP-IDF equivalent of Arduino's setup() + loop()
void app_main(void) {
    ESP_LOGI(TAG_MAIN, "=== Estrotech Main Gateway — ESP-IDF ===");

    // 1. NVS flash (required for WiFi)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    // 2. SPIFFS — serves index.html
    spiffs_init();

    // 3. Node store
    node_store_init();

    // 4. WiFi AP
    wifi_init_ap();

    // 5. HTTP + WebSocket server
    start_server();

    // 6. LoRa radio
    if (!lora_init()) {
        ESP_LOGE(TAG_MAIN, "LoRa init failed — check SPI wiring");
    }

    // 7. Start LoRa polling in background task
    xTaskCreate(lora_task, "lora_task", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG_MAIN, "=== Setup complete — dashboard at http://%s ===", GATEWAY_IP);
    // app_main returns — FreeRTOS scheduler takes over
}
