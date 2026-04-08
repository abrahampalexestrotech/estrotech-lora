#include "websocket_handler.h"
#include "node_store.h"
#include "config.h"

#include <string.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_http_server.h"

// Track connected client fds (max 4 simultaneous browsers)
#define MAX_WS_CLIENTS 4
static int _client_fds[MAX_WS_CLIENTS];
static int _client_count = 0;
static httpd_handle_t _server_handle = NULL;

static void _add_client(int fd) {
    if (_client_count >= MAX_WS_CLIENTS) return;
    _client_fds[_client_count++] = fd;
    ESP_LOGI(TAG_WS, "Client added fd=%d (total=%d)", fd, _client_count);
}

static void _remove_client(int fd) {
    for (int i = 0; i < _client_count; i++) {
        if (_client_fds[i] == fd) {
            _client_fds[i] = _client_fds[--_client_count];
            ESP_LOGI(TAG_WS, "Client removed fd=%d (total=%d)", fd, _client_count);
            return;
        }
    }
}

// ── WebSocket handler ─────────────────────────────────────
static esp_err_t ws_handler(httpd_req_t *req) {
    if (req->method == HTTP_GET) {
        // Handshake — new client connected
        int fd = httpd_req_to_sockfd(req);
        _add_client(fd);
        ESP_LOGI(TAG_WS, "WS handshake fd=%d", fd);

        // Send current snapshot immediately
        char *json = node_store_build_json();
        if (json) {
            httpd_ws_frame_t frame = {
                .type    = HTTPD_WS_TYPE_TEXT,
                .payload = (uint8_t *)json,
                .len     = strlen(json),
            };
            httpd_ws_send_frame(req, &frame);
            free(json);
        }
        return ESP_OK;
    }

    // Receive frame (dashboard sends nothing, but handle gracefully)
    httpd_ws_frame_t frame = { .type = HTTPD_WS_TYPE_TEXT };
    uint8_t buf[16] = {0};
    frame.payload = buf;
    esp_err_t ret = httpd_ws_recv_frame(req, &frame, sizeof(buf) - 1);

    if (ret != ESP_OK) {
        // Client disconnected
        int fd = httpd_req_to_sockfd(req);
        _remove_client(fd);
    }
    return ret;
}

// ── ws_init ───────────────────────────────────────────────
esp_err_t ws_init(httpd_handle_t server) {
    _server_handle = server;
    memset(_client_fds, -1, sizeof(_client_fds));

    httpd_uri_t ws_uri = {
        .uri       = WS_PATH,
        .method    = HTTP_GET,
        .handler   = ws_handler,
        .is_websocket = true,
    };
    esp_err_t ret = httpd_register_uri_handler(server, &ws_uri);
    ESP_LOGI(TAG_WS, "WebSocket registered at %s", WS_PATH);
    return ret;
}

// ── ws_push_all ───────────────────────────────────────────
void ws_push_all(void) {
    if (_client_count == 0 || !_server_handle) return;

    char *json = node_store_build_json();
    if (!json) return;

    httpd_ws_frame_t frame = {
        .type    = HTTPD_WS_TYPE_TEXT,
        .payload = (uint8_t *)json,
        .len     = strlen(json),
    };

    for (int i = 0; i < _client_count; i++) {
        esp_err_t ret = httpd_ws_send_frame_async(_server_handle,
                            _client_fds[i], &frame);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG_WS, "Send failed fd=%d, removing", _client_fds[i]);
            _remove_client(_client_fds[i]);
            i--;
        }
    }

    ESP_LOGI(TAG_WS, "Pushed to %d client(s) — %d bytes",
             _client_count, (int)frame.len);
    free(json);
}

// ── ws_client_count ───────────────────────────────────────
int ws_client_count(void) {
    return _client_count;
}
