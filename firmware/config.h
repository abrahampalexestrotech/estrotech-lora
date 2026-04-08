#pragma once

// ── WiFi Access Point ─────────────────────────────────────
#define WIFI_AP_SSID        "LoRa-Gateway"
#define WIFI_AP_PASS        "estrotech"
#define GATEWAY_IP          "192.168.4.1"
#define GATEWAY_GW          "192.168.4.1"
#define GATEWAY_SUBNET      "255.255.255.0"

// ── HTTP / WebSocket ──────────────────────────────────────
#define HTTP_PORT           80
#define WS_PATH             "/ws"
#define API_NODES_PATH      "/api/nodes"
#define API_EXPORT_PATH     "/api/export"

// ── LoRa Radio SPI pins ───────────────────────────────────
#define LORA_SCK            18
#define LORA_MISO           19
#define LORA_MOSI           23
#define LORA_NSS            5
#define LORA_RST            14
#define LORA_DIO0           26

// ── Radio parameters — must match ALL 9 devices ──────────
#define LORA_FREQ_HZ        866000000UL   // 866.0 MHz Layer 2
#define LORA_SF             7
#define LORA_BW_HZ          125000        // 125 kHz
#define LORA_CR             5             // 4/5
#define LORA_TX_POWER_DBM   14
#define LORA_SYNC_WORD      0x12

// ── Node / Network ────────────────────────────────────────
#define TOTAL_NODES         6
#define TOTAL_LOCAL_GWS     2
#define OFFLINE_MISS_COUNT  3   // mark offline after 3 missed cycles

// ── Layer 2 packet sizes (bytes) ─────────────────────────
#define L2_HEADER_SIZE      7
#define L2_NODEBLOCK_SIZE   9
#define L2_TOTAL_SIZE       (L2_HEADER_SIZE + 3 * L2_NODEBLOCK_SIZE)  // 34 bytes
#define L2_EMPTY_SENTINEL   0xFF

// ── CRC16-CCITT ───────────────────────────────────────────
#define CRC16_POLY          0x1021
#define CRC16_INIT          0xFFFF

// ── Logging tag ───────────────────────────────────────────
#define TAG_MAIN    "MAIN"
#define TAG_LORA    "LORA"
#define TAG_HTTP    "HTTP"
#define TAG_WS      "WS"
#define TAG_STORE   "STORE"
