"""
query.py — Database Query Tool
================================
Query the lora_network.db file on your laptop.

COMMANDS:
  python query.py latest          — latest value from each node
  python query.py history <1-6>   — last 20 readings for a node
  python query.py stats           — totals, averages, min/max
  python query.py export          — export all data to CSV file
"""

import sqlite3, csv, sys
from datetime import datetime
from pathlib import Path

DB = 'lora_network.db'

def connect():
    if not Path(DB).exists():
        print(f'Database not found: {DB}\nRun collector.py first.')
        sys.exit(1)
    conn = sqlite3.connect(DB)
    conn.row_factory = sqlite3.Row
    return conn

def table(rows, headers):
    if not rows: print('  (no data)\n'); return
    w = [len(h) for h in headers]
    for r in rows:
        for i,v in enumerate(r): w[i] = max(w[i], len(str(v) if v else 'null'))
    fmt = '  ' + '  '.join(f'{{:<{x}}}' for x in w)
    print(fmt.format(*headers))
    print('  ' + '  '.join('-'*x for x in w))
    for r in rows: print(fmt.format(*[str(v) if v is not None else 'null' for v in r]))
    print()

def latest():
    conn = connect()
    rows = conn.execute("""
        SELECT r.node_id, r.gateway_id,
               CASE r.online WHEN 1 THEN 'ONLINE' ELSE 'OFFLINE' END status,
               r.sensor_type, r.sensor_value, r.unit, r.received_at
        FROM readings r
        JOIN (SELECT node_id, MAX(received_at) m FROM readings GROUP BY node_id) x
          ON r.node_id=x.node_id AND r.received_at=x.m
        ORDER BY r.node_id
    """).fetchall()
    print('\n── Latest readings ───────────────────────')
    table(rows, ['Node','GW','Status','Sensor','Value','Unit','Received At'])

def history(nid, limit=20):
    conn = connect()
    rows = conn.execute("""
        SELECT received_at, CASE online WHEN 1 THEN 'ONLINE' ELSE 'OFFLINE' END,
               sensor_value, unit, node_ts, gw_ts
        FROM readings WHERE node_id=? ORDER BY received_at DESC LIMIT ?
    """, (nid, limit)).fetchall()
    print(f'\n── Node {nid} — last {limit} readings ──────────')
    table(rows, ['Received At','Status','Value','Unit','Node TS (ms)','GW TS (ms)'])

def stats():
    conn = connect()
    total  = conn.execute('SELECT COUNT(*) FROM readings').fetchone()[0]
    pushes = conn.execute('SELECT COUNT(*) FROM push_log').fetchone()[0]
    first  = conn.execute('SELECT MIN(received_at) FROM readings').fetchone()[0]
    last   = conn.execute('SELECT MAX(received_at) FROM readings').fetchone()[0]
    print(f'\n── Statistics ────────────────────────────')
    print(f'  Total readings : {total}')
    print(f'  Total pushes   : {pushes}')
    print(f'  First record   : {first or "none"}')
    print(f'  Last record    : {last  or "none"}')
    print(f'  Database file  : {Path(DB).resolve()}\n')
    rows = conn.execute("""
        SELECT node_id, sensor_type, COUNT(*) total,
               ROUND(AVG(CASE WHEN online=1 THEN sensor_value END),2) avg,
               ROUND(MIN(CASE WHEN online=1 THEN sensor_value END),2) min,
               ROUND(MAX(CASE WHEN online=1 THEN sensor_value END),2) max
        FROM readings GROUP BY node_id ORDER BY node_id
    """).fetchall()
    print('── Per-node summary ──────────────────────')
    table(rows, ['Node','Sensor','Total','Avg','Min','Max'])

def export():
    conn = connect()
    rows = conn.execute(
        'SELECT id,received_at,node_id,gateway_id,CASE online WHEN 1 THEN "true" ELSE "false" END,'
        'sensor_type,sensor_value,unit,node_ts,gw_ts FROM readings ORDER BY received_at,node_id'
    ).fetchall()
    out = f'export_{datetime.now():%Y%m%d_%H%M%S}.csv'
    with open(out,'w',newline='') as f:
        w = csv.writer(f)
        w.writerow(['id','received_at','node_id','gateway_id','online','sensor_type','sensor_value','unit','node_ts_ms','gw_ts_ms'])
        w.writerows(rows)
    print(f'\n✓ Exported {len(rows)} records to {out}\n')

if __name__ == '__main__':
    args = sys.argv[1:]
    if   not args:             print(__doc__)
    elif args[0]=='latest':    latest()
    elif args[0]=='history':   history(int(args[1]) if len(args)>1 else 1)
    elif args[0]=='stats':     stats()
    elif args[0]=='export':    export()
    else:                      print(__doc__)
