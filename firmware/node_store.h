#pragma once

#include <stdint.h>    // uint8_t, uint16_t, uint32_t
#include <stdbool.h>   // bool, true, false
#include <math.h>      // NAN, isnan()
#include <string.h>    // memset
#include "config.h"

// ── Node data struct ──────────────────────────────────────
typedef struct {
    uint8_t  node_id;          // 1–6
    uint8_t  gateway_id;       // 1 or 2
    bool     online;
    uint32_t timestamp;        // ms since node boot
    uint32_t gw_timestamp;     // ms since local GW boot
    float    sensor_value;     // °C / % / lux — NAN if offline
    uint8_t  missed_cycles;    // internal counter
} NodeData;

// ── Init ──────────────────────────────────────────────────
void node_store_init(void);

// ── Update a node when a valid packet arrives ─────────────
void node_store_update(uint8_t node_id,
                       uint8_t gateway_id,
                       uint32_t timestamp,
                       uint32_t gw_timestamp,
                       float    sensor_value);

// ── Tick missed-cycle counter for a gateway's nodes ───────
void node_store_tick_cycle(uint8_t gateway_id);

// ── Build JSON string — caller must free() the result ─────
// Returns malloc'd string:
// [{"Node_ID":1,"Gateway_ID":1,"Online":true,...}, ...]
char* node_store_build_json(void);

// ── Build CSV string — caller must free() the result ──────
char* node_store_build_csv(void);

// ── Helpers ───────────────────────────────────────────────
uint8_t node_store_online_count(void);
NodeData node_store_get(uint8_t node_id);   // returns copy
