#pragma once

#include "esp_http_server.h"
#include "esp_err.h"

// Register all HTTP routes — call once after httpd_start()
esp_err_t http_register_handlers(httpd_handle_t server);
