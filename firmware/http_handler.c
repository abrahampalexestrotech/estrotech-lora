#include "http_handler.h"
#include "node_store.h"
#include "config.h"

#include <string.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_spiffs.h"

// ── GET / — serve index.html from SPIFFS ─────────────────
static esp_err_t handle_root(httpd_req_t *req) {
    FILE *f = fopen("/spiffs/index.html", "r");
    if (!f) {
        ESP_LOGE(TAG_HTTP, "index.html not found in SPIFFS");
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND,
            "index.html not found. Upload SPIFFS image first.");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/html");

    char chunk[512];
    size_t bytes;
    while ((bytes = fread(chunk, 1, sizeof(chunk), f)) > 0) {
        httpd_resp_send_chunk(req, chunk, bytes);
    }
    fclose(f);
    httpd_resp_send_chunk(req, NULL, 0);  // End response

    ESP_LOGI(TAG_HTTP, "Served index.html");
    return ESP_OK;
}

// ── GET /api/nodes — JSON snapshot ───────────────────────
static esp_err_t handle_api_nodes(httpd_req_t *req) {
    char *json = node_store_build_json();
    if (!json) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Memory error");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_send(req, json, strlen(json));

    ESP_LOGI(TAG_HTTP, "/api/nodes — %d bytes, %d online",
             (int)strlen(json), node_store_online_count());
    free(json);
    return ESP_OK;
}

// ── GET /api/export — CSV download ───────────────────────
static esp_err_t handle_api_export(httpd_req_t *req) {
    char *csv = node_store_build_csv();
    if (!csv) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Memory error");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/csv");
    httpd_resp_set_hdr(req, "Content-Disposition",
                       "attachment; filename=\"lora_nodes.csv\"");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_send(req, csv, strlen(csv));

    ESP_LOGI(TAG_HTTP, "/api/export served");
    free(csv);
    return ESP_OK;
}

// ── 404 ───────────────────────────────────────────────────
static esp_err_t handle_404(httpd_req_t *req, httpd_err_code_t err) {
    httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Not found");
    return ESP_FAIL;
}

// ── Register all handlers ─────────────────────────────────
esp_err_t http_register_handlers(httpd_handle_t server) {
    httpd_uri_t root = {
        .uri     = "/",
        .method  = HTTP_GET,
        .handler = handle_root,
    };
    httpd_uri_t api_nodes = {
        .uri     = API_NODES_PATH,
        .method  = HTTP_GET,
        .handler = handle_api_nodes,
    };
    httpd_uri_t api_export = {
        .uri     = API_EXPORT_PATH,
        .method  = HTTP_GET,
        .handler = handle_api_export,
    };

    httpd_register_uri_handler(server, &root);
    httpd_register_uri_handler(server, &api_nodes);
    httpd_register_uri_handler(server, &api_export);
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, handle_404);

    ESP_LOGI(TAG_HTTP, "Routes registered: /  /api/nodes  /api/export  /ws");
    return ESP_OK;
}
