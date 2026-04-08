#pragma once

#include <stdint.h>
#include "esp_http_server.h"

// Start WebSocket server and register /ws handler
esp_err_t ws_init(httpd_handle_t server);

// Push current nodeStore JSON to all connected WS clients
void ws_push_all(void);

// Number of active WS clients
int ws_client_count(void);
