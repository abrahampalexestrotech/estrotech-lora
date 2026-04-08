/* shared.js — WebSocket + helpers used by all 4 pages
   Handles BOTH field name formats from firmware:
     lowercase  : node_id, gateway_id, online, sensor_value, timestamp, gw_timestamp
     PascalCase : Node_ID, Gateway_ID, Online, Sensor_Value, Timestamp,  GW_Timestamp
*/

/* ─── Global node state — keyed by integer node id 1..6 ─── */
const nodeState = {
  1: { Online: false, Gateway_ID: 1, Timestamp: null, GW_Timestamp: null, Sensor_Value: null },
  2: { Online: false, Gateway_ID: 1, Timestamp: null, GW_Timestamp: null, Sensor_Value: null },
  3: { Online: false, Gateway_ID: 1, Timestamp: null, GW_Timestamp: null, Sensor_Value: null },
  4: { Online: false, Gateway_ID: 2, Timestamp: null, GW_Timestamp: null, Sensor_Value: null },
  5: { Online: false, Gateway_ID: 2, Timestamp: null, GW_Timestamp: null, Sensor_Value: null },
  6: { Online: false, Gateway_ID: 2, Timestamp: null, GW_Timestamp: null, Sensor_Value: null },
};

/* ─── Helpers used by index.html, nodes.html, gateways.html ─── */
function sType(id) {
  return id === 1 || id === 4 ? 'Temperature'
       : id === 2 || id === 5 ? 'Humidity'
       : 'Light';
}

function sUnit(id) {
  return id === 1 || id === 4 ? '°C'
       : id === 2 || id === 5 ? '%'
       : ' lux';
}

function fmtV(n, id) {
  if (!n || !n.Online || n.Sensor_Value === null || typeof n.Sensor_Value !== 'number' || isNaN(n.Sensor_Value))
    return '—';
  return (id === 3 || id === 6)
    ? `${Math.round(n.Sensor_Value)}${sUnit(id)}`
    : `${n.Sensor_Value.toFixed(1)}${sUnit(id)}`;
}

/* ─── Normalize one node object from firmware ─── */
function applyNode(n) {
  /* Accept both lowercase and PascalCase field names */
  const id  = parseInt(n.Node_ID    ?? n.node_id,    10);
  const gw  = parseInt(n.Gateway_ID ?? n.gateway_id, 10);
  const on  = !!(n.Online     ?? n.online);          /* coerce any truthy/falsy to boolean */
  const ts  =   n.Timestamp   ?? n.timestamp   ?? null;
  const gts =   n.GW_Timestamp ?? n.gw_timestamp ?? null;

  /* Sensor value: accept number OR numeric string, reject anything else */
  const rawSv = n.Sensor_Value ?? n.sensor_value;
  const sv    = rawSv != null ? parseFloat(rawSv) : null;

  if (!isNaN(id) && id >= 1 && id <= 6) {
    nodeState[id] = {
      Online:       on,
      Gateway_ID:   isNaN(gw) ? (id <= 3 ? 1 : 2) : gw,
      Timestamp:    ts,
      GW_Timestamp: gts,
      Sensor_Value: (sv !== null && !isNaN(sv)) ? sv : null,
    };
  }
}

/* ─── WebSocket ─── */
let _ws = null;

function connectWS() {
  /* Avoid stacking connections */
  if (_ws && (_ws.readyState === WebSocket.CONNECTING || _ws.readyState === WebSocket.OPEN)) return;

  _ws = new WebSocket('ws://192.168.4.1/ws');

  _ws.onopen = () => {
    setWsUI(true);
    /* Fetch current snapshot immediately on connect */
    fetch('http://192.168.4.1/api/nodes')
      .then(r => r.json())
      .then(a => {
        if (!Array.isArray(a)) a = [a];
        a.forEach(applyNode);
        if (typeof onDataUpdate === 'function') onDataUpdate();
      })
      .catch(err => console.warn('api/nodes fetch failed:', err));
  };

  _ws.onmessage = e => {
    try {
      const data = JSON.parse(e.data);
      const arr  = Array.isArray(data) ? data : [data];
      arr.forEach(applyNode);
      if (typeof onDataUpdate === 'function') onDataUpdate();
    } catch (err) {
      /* Show raw payload in the debug bar if it exists */
      const dbg = document.getElementById('dbg');
      if (dbg) {
        dbg.style.display = 'block';
        dbg.textContent   = 'WS parse error — raw: ' + e.data.slice(0, 200);
      }
      console.error('WS JSON parse error:', err, '\nRaw:', e.data);
    }
  };

  _ws.onclose = () => {
    setWsUI(false);
    setTimeout(connectWS, 3000);   /* auto-reconnect after 3 s */
  };

  _ws.onerror = () => {
    console.warn('WS error — closing socket');
    _ws.close();
  };
}

/* ─── Update WS status indicator in sidebar ─── */
function setWsUI(ok) {
  const dot = document.getElementById('wsDot');
  const lbl = document.getElementById('wsLbl');
  if (dot) dot.className = 'dot' + (ok ? '' : ' off');
  if (lbl) {
    lbl.className   = 'ws-lbl' + (ok ? '' : ' off');
    lbl.textContent = ok ? 'Connected' : 'Disconnected';
  }
}

/* ─── Kick off connection on page load ─── */
connectWS();