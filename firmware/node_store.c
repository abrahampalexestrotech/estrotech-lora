#include "node_store.h"

#include <stdio.h>     // snprintf
#include <stdlib.h>    // malloc, free
#include <string.h>
#include <math.h>      // isnan, round

#include "esp_log.h"
#include "esp_timer.h" // esp_timer_get_time()
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// ── Internal state ────────────────────────────────────────
static NodeData _nodes[TOTAL_NODES];
static SemaphoreHandle_t _mutex = NULL;

// ── Sensor labels ─────────────────────────────────────────
static const char* sensor_type(uint8_t id) {
    if (id == 1 || id == 4) return "Temperature";
    if (id == 2 || id == 5) return "Humidity";
    if (id == 3 || id == 6) return "Light";
    return "Unknown";
}
static const char* sensor_unit(uint8_t id) {
    if (id == 1 || id == 4) return "C";
    if (id == 2 || id == 5) return "%";
    if (id == 3 || id == 6) return "lux";
    return "";
}

// ── Init ──────────────────────────────────────────────────
void node_store_init(void) {
    _mutex = xSemaphoreCreateMutex();

    for (int i = 0; i < TOTAL_NODES; i++) {
        _nodes[i].node_id       = i + 1;
        _nodes[i].gateway_id    = (i < 3) ? 1 : 2;
        _nodes[i].online        = false;
        _nodes[i].timestamp     = 0;
        _nodes[i].gw_timestamp  = 0;
        _nodes[i].sensor_value  = NAN;
        _nodes[i].missed_cycles = 0;
    }
    ESP_LOGI(TAG_STORE, "NodeStore initialised — %d nodes", TOTAL_NODES);
}

// ── Update ────────────────────────────────────────────────
void node_store_update(uint8_t node_id, uint8_t gateway_id,
                       uint32_t timestamp, uint32_t gw_timestamp,
                       float sensor_value) {
    if (node_id < 1 || node_id > TOTAL_NODES) return;

    xSemaphoreTake(_mutex, portMAX_DELAY);
    NodeData *n     = &_nodes[node_id - 1];
    n->node_id      = node_id;
    n->gateway_id   = gateway_id;
    n->online       = true;
    n->timestamp    = timestamp;
    n->gw_timestamp = gw_timestamp;
    n->sensor_value = sensor_value;
    n->missed_cycles = 0;
    xSemaphoreGive(_mutex);

    ESP_LOGI(TAG_STORE, "Node %d updated — val=%.1f GW=%d", node_id, sensor_value, gateway_id);
}

// ── Tick ──────────────────────────────────────────────────
void node_store_tick_cycle(uint8_t gateway_id) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    for (int i = 0; i < TOTAL_NODES; i++) {
        if (_nodes[i].gateway_id == gateway_id && _nodes[i].online) {
            _nodes[i].missed_cycles++;
            if (_nodes[i].missed_cycles >= OFFLINE_MISS_COUNT) {
                _nodes[i].online       = false;
                _nodes[i].sensor_value = NAN;
                _nodes[i].timestamp    = 0;
                _nodes[i].gw_timestamp = 0;
                ESP_LOGW(TAG_STORE, "Node %d marked OFFLINE (missed %d cycles)",
                         _nodes[i].node_id, _nodes[i].missed_cycles);
            }
        }
    }
    xSemaphoreGive(_mutex);
}

// ── Build JSON ────────────────────────────────────────────
// Returns malloc'd string — caller must free()
char* node_store_build_json(void) {
    // Each node entry max ~120 chars, 6 nodes + brackets = ~750 chars
    char *buf = malloc(900);
    if (!buf) return NULL;

    xSemaphoreTake(_mutex, portMAX_DELAY);

    int pos = 0;
    pos += snprintf(buf + pos, 900 - pos, "[");

    for (int i = 0; i < TOTAL_NODES; i++) {
        NodeData *n = &_nodes[i];
        if (i > 0) pos += snprintf(buf + pos, 900 - pos, ",");

        if (n->online && !isnan(n->sensor_value)) {
            // Format sensor value — lux as integer, others as 1dp float
            char val_str[16];
            if (n->node_id == 3 || n->node_id == 6) {
                snprintf(val_str, sizeof(val_str), "%d", (int)n->sensor_value);
            } else {
                snprintf(val_str, sizeof(val_str), "%.1f", n->sensor_value);
            }
            pos += snprintf(buf + pos, 900 - pos,
                "{\"Node_ID\":%d,\"Gateway_ID\":%d,\"Online\":true,"
                "\"Timestamp\":%lu,\"GW_Timestamp\":%lu,\"Sensor_Value\":%s}",
                n->node_id, n->gateway_id,
                (unsigned long)n->timestamp,
                (unsigned long)n->gw_timestamp,
                val_str);
        } else {
            pos += snprintf(buf + pos, 900 - pos,
                "{\"Node_ID\":%d,\"Gateway_ID\":%d,\"Online\":false,"
                "\"Timestamp\":null,\"GW_Timestamp\":null,\"Sensor_Value\":null}",
                n->node_id, n->gateway_id);
        }
    }

    snprintf(buf + pos, 900 - pos, "]");
    xSemaphoreGive(_mutex);
    return buf;
}

// ── Build CSV ─────────────────────────────────────────────
char* node_store_build_csv(void) {
    char *buf = malloc(1024);
    if (!buf) return NULL;

    xSemaphoreTake(_mutex, portMAX_DELAY);

    int pos = 0;
    pos += snprintf(buf + pos, 1024 - pos,
        "Node_ID,Sensor_Type,Gateway_ID,Online,Sensor_Value,Unit\r\n");

    for (int i = 0; i < TOTAL_NODES; i++) {
        NodeData *n = &_nodes[i];
        if (n->online && !isnan(n->sensor_value)) {
            char val_str[16];
            if (n->node_id == 3 || n->node_id == 6)
                snprintf(val_str, sizeof(val_str), "%d", (int)n->sensor_value);
            else
                snprintf(val_str, sizeof(val_str), "%.1f", n->sensor_value);

            pos += snprintf(buf + pos, 1024 - pos, "%d,%s,%d,true,%s,%s\r\n",
                n->node_id, sensor_type(n->node_id),
                n->gateway_id, val_str, sensor_unit(n->node_id));
        } else {
            pos += snprintf(buf + pos, 1024 - pos, "%d,%s,%d,false,null,%s\r\n",
                n->node_id, sensor_type(n->node_id),
                n->gateway_id, sensor_unit(n->node_id));
        }
    }

    xSemaphoreGive(_mutex);
    return buf;
}

// ── Helpers ───────────────────────────────────────────────
uint8_t node_store_online_count(void) {
    uint8_t count = 0;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    for (int i = 0; i < TOTAL_NODES; i++)
        if (_nodes[i].online) count++;
    xSemaphoreGive(_mutex);
    return count;
}

NodeData node_store_get(uint8_t node_id) {
    NodeData copy = {0};
    if (node_id < 1 || node_id > TOTAL_NODES) return copy;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    copy = _nodes[node_id - 1];
    xSemaphoreGive(_mutex);
    return copy;
}
