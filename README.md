# Estrotech LoRa Dashboard

## Project Structure
```
estrotech-final/
├── data/               → Upload to ESP32 SPIFFS
│   ├── index.html      → Dashboard (stat cards, chart, node list, health donut)
│   ├── nodes.html      → Live nodes table
│   ├── gateways.html   → GW1, GW2, Main Gateway status
│   ├── ble.html        → BLE node configuration
│   └── shared.js       → WebSocket + shared helpers
│
├── firmware/           → Flash to Main Gateway ESP32 (ESP-IDF)
│   ├── main.c
│   ├── config.h
│   ├── node_store.h/c
│   ├── lora_handler.h/c
│   ├── websocket_handler.h/c
│   ├── http_handler.h/c
│   └── CMakeLists.txt
│
└── database/           → Run on laptop
    ├── collector.py    → Saves WS data to SQLite
    └── query.py        → Query the database
```

---

## How to Connect
1. Flash firmware to Main Gateway ESP32
2. Upload `data/` folder to ESP32 SPIFFS
3. Connect laptop WiFi to **LoRa-Gateway** (password: `estrotech`)
4. Open Chrome → `http://192.168.4.1`

---

## WebSocket
- URL: `ws://192.168.4.1/ws`
- Pushes JSON every ~25 s automatically
- shared.js handles connection, reconnect, and field normalization
- Supports both lowercase and PascalCase field names from firmware

---

## JSON Format
```json
[
  {"node_id":1,"gateway_id":1,"online":true,"timestamp":140,"gw_timestamp":385718,"sensor_value":26},
  {"node_id":2,"gateway_id":1,"online":false,"timestamp":null,"gw_timestamp":null,"sensor_value":null}
]
```

---

## Node Assignments
| Node | Sensor | Gateway |
|------|--------|---------|
| 1 | Temperature | GW1 |
| 2 | Humidity | GW1 |
| 3 | Light | GW1 |
| 4 | Temperature | GW2 |
| 5 | Humidity | GW2 |
| 6 | Light | GW2 |

---

## BLE Config (Chrome / Edge only)
1. Open `ble.html` → Click **Scan**
2. Select `LORA_NODE_XX` from browser picker
3. Click **CONNECT**
4. Enter Node ID (1–6) and Gateway ID (1 or 2)
5. Click **CONFIGURE NODE** — both values sent, node restarts

Duplicate IDs are blocked — same ID cannot be given to two different nodes.

---

## Database (Laptop)
```bash
pip install websockets
python collector.py     # start recording
python query.py latest  # view latest readings
python query.py stats   # totals and averages
python query.py export  # export to CSV
```
Database file: `database/lora_network.db`