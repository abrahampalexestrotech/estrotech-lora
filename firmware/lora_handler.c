#include "lora_handler.h"
#include "node_store.h"
#include "websocket_handler.h"

#include <string.h>
#include <stdint.h>

#include "esp_log.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// ── SX1276 register addresses ────────────────────────────
#define REG_FIFO                0x00
#define REG_OP_MODE             0x01
#define REG_FRF_MSB             0x06
#define REG_FRF_MID             0x07
#define REG_FRF_LSB             0x08
#define REG_PA_CONFIG           0x09
#define REG_LNA                 0x0C
#define REG_FIFO_ADDR_PTR       0x0D
#define REG_FIFO_RX_BASE_ADDR   0x0F
#define REG_IRQ_FLAGS           0x12
#define REG_RX_NB_BYTES         0x13
#define REG_FIFO_RX_CURRENT_ADDR 0x10
#define REG_MODEM_CONFIG_1      0x1D
#define REG_MODEM_CONFIG_2      0x1E
#define REG_SYNC_WORD           0x39
#define REG_VERSION             0x42

// ── OP modes ──────────────────────────────────────────────
#define MODE_LONG_RANGE_MODE    0x80
#define MODE_SLEEP              0x00
#define MODE_STDBY              0x01
#define MODE_RX_CONTINUOUS      0x05

// ── IRQ flags ─────────────────────────────────────────────
#define IRQ_RX_DONE_MASK        0x40
#define IRQ_CRC_ERROR_MASK      0x20

// ── SPI handle ───────────────────────────────────────────
static spi_device_handle_t _spi = NULL;

// ── SPI read/write helpers ────────────────────────────────
static uint8_t spi_read_reg(uint8_t reg) {
    spi_transaction_t t = {
        .flags   = SPI_TRANS_USE_RXDATA | SPI_TRANS_USE_TXDATA,
        .length  = 16,
        .tx_data = { reg & 0x7F, 0x00 },
    };
    spi_device_transmit(_spi, &t);
    return t.rx_data[1];
}

static void spi_write_reg(uint8_t reg, uint8_t val) {
    spi_transaction_t t = {
        .flags   = SPI_TRANS_USE_TXDATA,
        .length  = 16,
        .tx_data = { reg | 0x80, val },
    };
    spi_device_transmit(_spi, &t);
}

static void spi_read_burst(uint8_t reg, uint8_t *buf, size_t len) {
    uint8_t tx[len + 1];
    uint8_t rx[len + 1];
    memset(tx, 0, len + 1);
    tx[0] = reg & 0x7F;
    spi_transaction_t t = {
        .length    = (len + 1) * 8,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    spi_device_transmit(_spi, &t);
    memcpy(buf, rx + 1, len);
}

// ── CRC16-CCITT ───────────────────────────────────────────
static uint16_t crc16(const uint8_t *data, size_t len) {
    uint16_t crc = CRC16_INIT;
    for (size_t i = 0; i < len; i++) {
        crc ^= ((uint16_t)data[i] << 8);
        for (int j = 0; j < 8; j++)
            crc = (crc & 0x8000) ? (crc << 1) ^ CRC16_POLY : (crc << 1);
    }
    return crc;
}

// ── GW timestamp tracking for cycle detection ────────────
static uint32_t _last_gw1_ts = 0;
static uint32_t _last_gw2_ts = 0;

// ── Parse Layer 2 packet ──────────────────────────────────
static bool parse_l2_packet(const uint8_t *buf, size_t len) {
    if (len < L2_TOTAL_SIZE) {
        ESP_LOGW(TAG_LORA, "Packet too short: %d bytes (need %d)", len, L2_TOTAL_SIZE);
        return false;
    }

    uint8_t  gw_id        = buf[0];
    uint16_t packet_id    = ((uint16_t)buf[1] << 8) | buf[2];
    uint32_t gw_timestamp = ((uint32_t)buf[3] << 24) | ((uint32_t)buf[4] << 16)
                          | ((uint32_t)buf[5] << 8)  |  (uint32_t)buf[6];

    if (gw_id < 1 || gw_id > TOTAL_LOCAL_GWS) {
        ESP_LOGW(TAG_LORA, "Invalid GW_ID: %d", gw_id);
        return false;
    }

    ESP_LOGI(TAG_LORA, "GW%d | Pkt#%d | GW_TS=%lu ms", gw_id, packet_id,
             (unsigned long)gw_timestamp);

    // Detect new push cycle
    bool new_cycle = false;
    if (gw_id == 1 && gw_timestamp != _last_gw1_ts) {
        _last_gw1_ts = gw_timestamp; new_cycle = true;
    } else if (gw_id == 2 && gw_timestamp != _last_gw2_ts) {
        _last_gw2_ts = gw_timestamp; new_cycle = true;
    }

    bool any_valid = false;

    for (int b = 0; b < 3; b++) {
        const uint8_t *blk = buf + L2_HEADER_SIZE + b * L2_NODEBLOCK_SIZE;
        uint8_t node_id = blk[0];

        if (node_id == L2_EMPTY_SENTINEL || node_id == 0) continue;
        if (node_id < 1 || node_id > TOTAL_NODES) {
            ESP_LOGW(TAG_LORA, "Block %d: invalid Node_ID %d", b, node_id);
            continue;
        }

        uint16_t recv_crc = ((uint16_t)blk[7] << 8) | blk[8];
        uint16_t calc_crc = crc16(blk, 7);
        if (recv_crc != calc_crc) {
            ESP_LOGW(TAG_LORA, "Block %d Node %d: CRC FAIL (got 0x%04X want 0x%04X)",
                     b, node_id, recv_crc, calc_crc);
            continue;
        }

        uint32_t timestamp = ((uint32_t)blk[1] << 24) | ((uint32_t)blk[2] << 16)
                           | ((uint32_t)blk[3] << 8)  |  (uint32_t)blk[4];
        int16_t  raw       = ((int16_t)blk[5] << 8) | blk[6];
        float    value;

        // Lux nodes (3, 6): raw uint16, no division
        // Temp/Humidity nodes: int16 / 10.0
        if (node_id == 3 || node_id == 6)
            value = (float)(uint16_t)raw;
        else
            value = raw / 10.0f;

        ESP_LOGI(TAG_LORA, "  Node %d | TS=%lu | val=%.1f | CRC OK",
                 node_id, (unsigned long)timestamp, value);

        node_store_update(node_id, gw_id, timestamp, gw_timestamp, value);
        any_valid = true;
    }

    if (new_cycle) node_store_tick_cycle(gw_id);
    return any_valid;
}

// ── lora_init ─────────────────────────────────────────────
bool lora_init(void) {
    // SPI bus config
    spi_bus_config_t buscfg = {
        .miso_io_num   = LORA_MISO,
        .mosi_io_num   = LORA_MOSI,
        .sclk_io_num   = LORA_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 1000000,   // 1 MHz
        .mode           = 0,
        .spics_io_num   = LORA_NSS,
        .queue_size     = 7,
    };

    ESP_ERROR_CHECK(spi_bus_initialize(VSPI_HOST, &buscfg, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(spi_bus_add_device(VSPI_HOST, &devcfg, &_spi));

    // Reset
    gpio_set_direction(LORA_RST, GPIO_MODE_OUTPUT);
    gpio_set_level(LORA_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(LORA_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));

    // Check version
    uint8_t ver = spi_read_reg(REG_VERSION);
    if (ver != 0x12) {
        ESP_LOGE(TAG_LORA, "SX1276 not found (version=0x%02X)", ver);
        return false;
    }

    // Sleep mode → set LoRa mode
    spi_write_reg(REG_OP_MODE, MODE_LONG_RANGE_MODE | MODE_SLEEP);
    vTaskDelay(pdMS_TO_TICKS(10));

    // Frequency: 866.0 MHz
    uint64_t frf = ((uint64_t)LORA_FREQ_HZ << 19) / 32000000UL;
    spi_write_reg(REG_FRF_MSB, (frf >> 16) & 0xFF);
    spi_write_reg(REG_FRF_MID, (frf >>  8) & 0xFF);
    spi_write_reg(REG_FRF_LSB, (frf      ) & 0xFF);

    // TX power 14 dBm
    spi_write_reg(REG_PA_CONFIG, 0x8F);

    // Modem config: BW 125kHz, CR 4/5, explicit header
    spi_write_reg(REG_MODEM_CONFIG_1, 0x72);
    // SF7, CRC on
    spi_write_reg(REG_MODEM_CONFIG_2, 0x74);

    // Sync word
    spi_write_reg(REG_SYNC_WORD, LORA_SYNC_WORD);

    // RX base address
    spi_write_reg(REG_FIFO_RX_BASE_ADDR, 0x00);
    spi_write_reg(REG_FIFO_ADDR_PTR,     0x00);

    // LNA boost
    spi_write_reg(REG_LNA, spi_read_reg(REG_LNA) | 0x03);

    // Continuous RX mode
    spi_write_reg(REG_OP_MODE, MODE_LONG_RANGE_MODE | MODE_RX_CONTINUOUS);

    ESP_LOGI(TAG_LORA, "Ready — 866 MHz, SF7, 125 kHz, sync 0x%02X", LORA_SYNC_WORD);
    return true;
}

// ── lora_update ───────────────────────────────────────────
void lora_update(void) {
    uint8_t irq = spi_read_reg(REG_IRQ_FLAGS);
    if (!(irq & IRQ_RX_DONE_MASK)) return;

    // Clear IRQ flags
    spi_write_reg(REG_IRQ_FLAGS, irq);

    if (irq & IRQ_CRC_ERROR_MASK) {
        ESP_LOGW(TAG_LORA, "CRC error in radio layer");
        return;
    }

    uint8_t len = spi_read_reg(REG_RX_NB_BYTES);
    if (len == 0 || len > L2_TOTAL_SIZE + 4) return;

    uint8_t rx_addr = spi_read_reg(REG_FIFO_RX_CURRENT_ADDR);
    spi_write_reg(REG_FIFO_ADDR_PTR, rx_addr);

    uint8_t buf[L2_TOTAL_SIZE + 4];
    spi_read_burst(REG_FIFO, buf, len);

    ESP_LOGI(TAG_LORA, "Received %d bytes", len);

    if (parse_l2_packet(buf, len)) {
        ws_push_all();
    }
}
