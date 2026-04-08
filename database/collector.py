"""
collector.py — Laptop Database Collector
=========================================
Connects to ESP32 WebSocket → saves every push to SQLite.

HOW TO RUN:
  1. Connect laptop to "LoRa-Gateway" WiFi hotspot
  2. Open terminal in this folder
  3. pip install websockets
  4. python collector.py

WHERE DATA IS STORED:
  File: lora_network.db  (created automatically in this folder)
  Table: readings        (one row per node per push)
  Table: push_log        (one row per full push event)

STOP:  Ctrl+C
"""

import asyncio, json, sqlite3, logging
from datetime import datetime
import websockets

WS_URL    = 'ws://192.168.4.1/ws'   # ESP32 WebSocket
DB_FILE   = 'lora_network.db'        # SQLite file saved on YOUR LAPTOP

SENSOR_TYPE = {1:'Temperature',2:'Humidity',3:'Light',4:'Temperature',5:'Humidity',6:'Light'}
SENSOR_UNIT = {1:'°C',2:'%',3:'lux',4:'°C',5:'%',6:'lux'}

logging.basicConfig(level=logging.INFO,
    format='%(asctime)s  %(message)s', datefmt='%H:%M:%S')
log = logging.getLogger()

# ── Database setup ────────────────────────────────────────
def init_db():
    conn = sqlite3.connect(DB_FILE)
    conn.executescript("""
        CREATE TABLE IF NOT EXISTS readings (
            id           INTEGER PRIMARY KEY AUTOINCREMENT,
            received_at  TEXT    NOT NULL,
            node_id      INTEGER NOT NULL,
            gateway_id   INTEGER NOT NULL,
            online       INTEGER NOT NULL,
            sensor_type  TEXT,
            sensor_value REAL,
            unit         TEXT,
            node_ts      INTEGER,
            gw_ts        INTEGER
        );
        CREATE TABLE IF NOT EXISTS push_log (
            id          INTEGER PRIMARY KEY AUTOINCREMENT,
            received_at TEXT NOT NULL,
            online_cnt  INTEGER,
            raw_json    TEXT
        );
        CREATE INDEX IF NOT EXISTS idx_node ON readings(node_id, received_at);
    """)
    conn.commit()
    return conn

def save_push(conn, nodes, raw):
    now = datetime.now().isoformat(timespec='seconds')
    online = sum(1 for n in nodes if n.get('Online'))
    conn.execute('INSERT INTO push_log(received_at,online_cnt,raw_json) VALUES(?,?,?)',
                 (now, online, raw))
    for n in nodes:
        nid = n.get('Node_ID')
        conn.execute(
            'INSERT INTO readings(received_at,node_id,gateway_id,online,sensor_type,sensor_value,unit,node_ts,gw_ts) VALUES(?,?,?,?,?,?,?,?,?)',
            (now, nid, n.get('Gateway_ID'), int(n.get('Online',False)),
             SENSOR_TYPE.get(nid,''), n.get('Sensor_Value'),
             SENSOR_UNIT.get(nid,''), n.get('Timestamp'), n.get('GW_Timestamp'))
        )
    conn.commit()
    return now, online

# ── Main loop ─────────────────────────────────────────────
async def run():
    conn = init_db()
    log.info(f'Database: {DB_FILE}')
    log.info(f'Connecting to ESP32: {WS_URL}')
    push_count = 0

    while True:
        try:
            async with websockets.connect(WS_URL, ping_interval=20) as ws:
                log.info('✓ Connected to ESP32 WebSocket')
                async for msg in ws:
                    data = json.loads(msg)
                    nodes = data if isinstance(data, list) else [data]
                    t, online = save_push(conn, nodes, msg)
                    push_count += 1
                    log.info(f'Push #{push_count:04d} | {t} | {online}/6 online | saved to DB')
        except Exception as e:
            log.warning(f'Disconnected: {e} — retrying in 5s')
            await asyncio.sleep(5)

if __name__ == '__main__':
    asyncio.run(run())
