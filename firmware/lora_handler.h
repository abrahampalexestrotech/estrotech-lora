#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "config.h"

// Initialise SX1276 via SPI, set frequency/SF/BW/sync word
// Returns true on success
bool lora_init(void);

// Poll for incoming Layer 2 packet — call from main loop task
// Parses packet, updates node_store, triggers WS push if valid
void lora_update(void);
