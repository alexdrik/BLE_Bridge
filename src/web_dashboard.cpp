#include "config.h"
#include "modules.h"
#include "system_data.h"
#include <Arduino.h>
#include <WebServer.h>
#include <cstdarg>

extern volatile int32_t isrEncoderCount;
static WebServer server(80);

// ==============================================================================
// RINGPUFFER FÜR SCHNELLES WLAN-DEBUGGING MIT ZEITSTEMPEL
// ==============================================================================
#define LOG_BUFFER_SIZE 100
#define LOG_LINE_LEN 96

static char logBuffer[LOG_BUFFER_SIZE][LOG_LINE_LEN];
static volatile uint32_t logWriteIdx = 0;
static volatile uint32_t logReadIdx = 0;
static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;

void webLog(const char *format, ...)
{
  char msg[LOG_LINE_LEN];
  va_list args;
  va_start(args, format);
  vsnprintf(msg, sizeof(msg), format, args);
  va_end(args);

  size_t len = strlen(msg);
  while (len > 0 && (msg[len - 1] == 10 || msg[len - 1] == 13))
    {
      msg[--len] = 0;
    }

  uint32_t ms = millis();
  char fullLine[LOG_LINE_LEN + 16];
  snprintf(fullLine, sizeof(fullLine), "[%lu.%03lus] %s", ms / 1000, ms % 1000, msg);

  Serial.println(fullLine);

  portENTER_CRITICAL(&logMux);
  uint32_t idx = logWriteIdx % LOG_BUFFER_SIZE;
  strncpy(logBuffer[idx], fullLine, LOG_LINE_LEN - 1);
  logBuffer[idx][LOG_LINE_LEN - 1] = 0;
  logWriteIdx = logWriteIdx + 1;
  if (logWriteIdx - logReadIdx > LOG_BUFFER_SIZE)
    {
      logReadIdx = logWriteIdx - LOG_BUFFER_SIZE;
    }
  portEXIT_CRITICAL(&logMux);
}

// ==============================================================================
// SEITE 1: GPIO-DIAGNOSE (/)
// ==============================================================================
// clang-format off
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="de">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>DIY-Smartbike Diagnose</title>
  <style>
    :root {
      --bg: #0f172a; --card: #1e293b; --border: #334155;
      --text: #f8fafc; --muted: #94a3b8; --accent: #38bdf8;
      --green: #22c55e; --red: #ef4444;
    }
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
      background: var(--bg); color: var(--text);
      padding: 16px; max-width: 720px; margin: 0 auto;
    }
    header {
      display: flex; justify-content: space-between; align-items: center;
      margin-bottom: 16px; padding-bottom: 12px; border-bottom: 1px solid var(--border);
    }
    header h1 { font-size: 1.25rem; font-weight: 700; color: var(--accent); }
    .nav-group { display: flex; align-items: center; gap: 8px; }
    .nav-link {
      background: var(--accent); color: #0f172a; text-decoration: none;
      padding: 5px 12px; border-radius: 8px; font-size: 0.85rem; font-weight: 700;
    }
    .mode-badge {
      background: var(--card); border: 1px solid var(--border);
      padding: 4px 12px; border-radius: 999px; font-size: 0.85rem;
      font-weight: 700; color: var(--accent);
    }
    .mode-grid {
      display: grid; grid-template-columns: repeat(4, 1fr);
      gap: 8px; margin-bottom: 16px;
    }
    .mode-btn {
      padding: 12px 8px; border-radius: 8px; border: 1px solid var(--border);
      background: var(--card); color: var(--text); font-size: 0.95rem;
      font-weight: 700; cursor: pointer;
    }
    .mode-btn.active { background: var(--accent); color: #0f172a; border-color: var(--accent); }
    .mode-btn:disabled { opacity: 0.35; cursor: not-allowed; }
    .card {
      background: var(--card); border: 1px solid var(--border);
      border-radius: 12px; padding: 16px; margin-bottom: 16px;
    }
    .card-header {
      display: flex; justify-content: space-between; align-items: center;
      margin-bottom: 12px;
    }
    .card h2 {
      font-size: 0.85rem; text-transform: uppercase;
      letter-spacing: 0.05em; color: var(--muted);
    }
    .gpio-row {
      display: flex; justify-content: space-between; align-items: center;
      padding: 11px 12px; background: rgba(15, 23, 42, 0.55);
      border: 1px solid var(--border); border-radius: 8px; margin-bottom: 8px; gap: 10px;
    }
    .gpio-row:last-child { margin-bottom: 0; }
    .gpio-name { font-weight: 600; font-size: 0.95rem; }
    .gpio-right { display: flex; align-items: center; gap: 10px; text-align: right; }
    .gpio-extra { font-size: 0.85rem; color: var(--accent); font-weight: 600; }
    .pill {
      padding: 3px 12px; border-radius: 999px; font-weight: 700;
      font-size: 0.85rem; min-width: 58px; text-align: center;
    }
    .pill.on { background: rgba(34, 197, 94, 0.2); color: var(--green); border: 1px solid var(--green); }
    .pill.off { background: rgba(239, 68, 68, 0.15); color: var(--red); border: 1px solid var(--red); }
    .log-box {
      background: #090d16; border: 1px solid var(--border); border-radius: 8px;
      padding: 10px; height: 220px; overflow-y: auto;
      font-family: "Consolas", "Courier New", monospace; font-size: 0.8rem;
      line-height: 1.45; color: #cbd5e1;
    }
    .log-line { border-bottom: 1px solid rgba(51, 65, 85, 0.3); padding: 2px 0; }
    .log-ts { color: var(--accent); margin-right: 6px; }
    .clear-btn {
      background: transparent; border: 1px solid var(--border); color: var(--muted);
      padding: 3px 10px; border-radius: 6px; font-size: 0.75rem; cursor: pointer;
    }
    .clear-btn:hover { color: var(--text); border-color: var(--muted); }
  </style>
</head>
<body>

  <header>
    <h1>DIY-Smartbike</h1>
    <div class="nav-group">
      <a href="/physik" class="nav-link">Physik &rarr;</a>
      <span class="mode-badge" id="hdr-mode">LISTEN</span>
    </div>
  </header>

  <div class="mode-grid">
    <button class="mode-btn active" id="btn-listen" onclick="setMode('listen')">Listen</button>
    <button class="mode-btn" id="btn-manual" disabled>Manual</button>
    <button class="mode-btn" id="btn-puls" disabled>Puls</button>
    <button class="mode-btn" id="btn-simu" onclick="resetPos()">Pos = 0</button>
  </div>

  <div class="card">
    <div class="card-header"><h2>GPIO Live-Status &amp; Signale</h2></div>

    <div class="gpio-row">
      <span class="gpio-name">Motor positiv (GPIO 1)</span>
      <div class="gpio-right"><span class="pill off" id="g1">Aus</span></div>
    </div>
    <div class="gpio-row">
      <span class="gpio-name">Motor negativ (GPIO 2)</span>
      <div class="gpio-right"><span class="pill off" id="g2">Aus</span></div>
    </div>
    <div class="gpio-row">
      <span class="gpio-name">Motor fährt negativ (GPIO 3)</span>
      <div class="gpio-right"><span class="pill off" id="g3">Aus</span></div>
    </div>
    <div class="gpio-row">
      <span class="gpio-name">Inkremental (GPIO 10)</span>
      <div class="gpio-right">
        <span class="gpio-extra" id="val-pos">Pos: 0</span>
        <span class="pill off" id="g10">Aus</span>
      </div>
    </div>
    <div class="gpio-row">
      <span class="gpio-name">Kadenz (GPIO 11)</span>
      <div class="gpio-right">
        <span class="gpio-extra" id="val-cad">0 rpm</span>
        <span class="pill off" id="g11">Aus</span>
      </div>
    </div>
    <div class="gpio-row">
      <span class="gpio-name">Referenzschalter (GPIO 12)</span>
      <div class="gpio-right"><span class="pill off" id="g12">Aus</span></div>
    </div>
    <div class="gpio-row">
      <span class="gpio-name">Encoder-Versorgung (GPIO 13)</span>
      <div class="gpio-right"><span class="pill off" id="g13">Aus</span></div>
    </div>
  </div>

  <div class="card">
    <div class="card-header">
      <h2>Debug-Log (Zeitstempel ESP32)</h2>
      <button class="clear-btn" onclick="document.getElementById('log-box').innerHTML=''">Leeren</button>
    </div>
    <div class="log-box" id="log-box"></div>
  </div>

  <script>
    function setMode(mode) { fetch('/mode?set=' + mode); }
    function resetPos() { fetch('/resetpos').then(() => fetchData()); }

    function setPill(id, isOn) {
      const el = document.getElementById(id);
      el.textContent = isOn ? 'Ein' : 'Aus';
      el.className = 'pill ' + (isOn ? 'on' : 'off');
    }

    function appendLogs(lines) {
      if (!lines || lines.length === 0) return;
      const box = document.getElementById('log-box');
      const isAtBottom = box.scrollHeight - box.clientHeight <= box.scrollTop + 20;

      lines.forEach(line => {
        const div = document.createElement('div');
        div.className = 'log-line';
        const splitIdx = line.indexOf('] ');
        if (splitIdx !== -1) {
          const ts = line.substring(0, splitIdx + 1);
          const txt = line.substring(splitIdx + 2);
          div.innerHTML = `<span class="log-ts">${ts}</span>${txt}`;
        } else {
          div.textContent = line;
        }
        box.appendChild(div);
      });

      while (box.children.length > 150) {
        box.removeChild(box.firstChild);
      }
      if (isAtBottom) box.scrollTop = box.scrollHeight;
    }

    async function fetchData() {
      try {
        const res = await fetch('/data');
        const d = await res.json();

        document.getElementById('hdr-mode').textContent = d.mode;
        document.getElementById('btn-listen').classList.toggle('active', d.mode === 'LISTEN');

        setPill('g1', d.g1);
        setPill('g2', d.g2);
        setPill('g3', d.g3);
        setPill('g10', d.g10);
        setPill('g11', d.g11);
        setPill('g12', d.g12);
        setPill('g13', d.g13);

        document.getElementById('val-cad').textContent = d.cadence + ' rpm';
        document.getElementById('val-pos').textContent = 'Pos: ' + d.posAct;

        appendLogs(d.logs);
      } catch (e) {}
    }

    setInterval(fetchData, 200);
    fetchData();
  </script>
</body>
</html>
)rawliteral";

// ==============================================================================
// SEITE 2: FAHRPHYSIK & STUFENEMPFEHLUNG (/physik)
// ==============================================================================
// clang-format off
const char PHYSIK_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="de">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>DIY-Smartbike Fahrphysik</title>
  <style>
    :root {
      --bg: #0f172a; --card: #1e293b; --border: #334155;
      --text: #f8fafc; --muted: #94a3b8; --accent: #38bdf8;
      --green: #22c55e;
    }
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
      background: var(--bg); color: var(--text);
      padding: 16px; max-width: 720px; margin: 0 auto;
    }
    header {
      display: flex; justify-content: space-between; align-items: center;
      margin-bottom: 16px; padding-bottom: 12px; border-bottom: 1px solid var(--border);
    }
    header h1 { font-size: 1.25rem; font-weight: 700; color: var(--accent); }
    .nav-group { display: flex; align-items: center; gap: 8px; }
    .nav-link {
      background: var(--card); color: var(--accent); text-decoration: none;
      border: 1px solid var(--border); padding: 5px 12px; border-radius: 8px;
      font-size: 0.85rem; font-weight: 700;
    }
    .mode-badge {
      background: var(--card); border: 1px solid var(--border);
      padding: 4px 12px; border-radius: 999px; font-size: 0.85rem;
      font-weight: 700; color: var(--green);
    }
    .rec-box {
      display: flex; justify-content: space-between; align-items: center;
      background: rgba(56, 189, 248, 0.12); border: 1px solid var(--accent);
      border-radius: 12px; padding: 16px; margin-bottom: 16px;
    }
    .rec-label { font-size: 0.9rem; font-weight: 600; color: var(--text); }
    .rec-sub { font-size: 0.8rem; color: var(--accent); margin-top: 4px; }
    .rec-val { font-size: 1.85rem; font-weight: 800; color: var(--accent); }
    .card {
      background: var(--card); border: 1px solid var(--border);
      border-radius: 12px; padding: 16px; margin-bottom: 16px;
    }
    .card h2 {
      font-size: 0.85rem; text-transform: uppercase;
      letter-spacing: 0.05em; color: var(--muted); margin-bottom: 12px;
    }
    .kpi-grid {
      display: grid; grid-template-columns: repeat(2, 1fr); gap: 10px;
    }
    .kpi {
      background: rgba(15, 23, 42, 0.55); border: 1px solid var(--border);
      border-radius: 8px; padding: 10px 12px;
    }
    .kpi-title { font-size: 0.78rem; color: var(--muted); }
    .kpi-num { font-size: 1.25rem; font-weight: 700; margin-top: 2px; }
    .kpi-num span { font-size: 0.85rem; font-weight: 400; color: var(--muted); }
    .slider-block {
      background: rgba(15, 23, 42, 0.55); border: 1px solid var(--border);
      border-radius: 8px; padding: 12px; margin-bottom: 12px;
    }
    .slider-header {
      display: flex; justify-content: space-between;
      font-weight: 600; font-size: 0.95rem; margin-bottom: 8px;
    }
    .slider-val { color: var(--accent); font-weight: 700; }
    input[type="range"] {
      width: 100%; accent-color: var(--accent); height: 6px; cursor: pointer;
    }
    .input-grid {
      display: grid; grid-template-columns: repeat(2, 1fr); gap: 10px;
    }
    .field {
      background: rgba(15, 23, 42, 0.55); border: 1px solid var(--border);
      border-radius: 8px; padding: 10px;
    }
    .field label {
      display: block; font-size: 0.78rem; color: var(--muted); margin-bottom: 5px;
    }
    .field input {
      width: 100%; background: var(--bg); border: 1px solid var(--border);
      color: var(--text); padding: 7px 9px; border-radius: 6px;
      font-size: 0.95rem; font-weight: 600;
    }
    .field input:disabled { opacity: 0.6; }
    .apply-btn {
      width: 100%; margin-top: 12px; padding: 12px; border-radius: 8px;
      border: none; background: var(--accent); color: #0f172a;
      font-size: 0.95rem; font-weight: 700; cursor: pointer;
    }
  </style>
</head>
<body>

  <header>
    <h1>Fahrphysik</h1>
    <div class="nav-group">
      <a href="/" class="nav-link">&larr; GPIOs</a>
      <span class="mode-badge" id="hdr-mode">LISTEN</span>
    </div>
  </header>

  <div class="rec-box">
    <div>
      <div class="rec-label">ESP-Empfehlung Schwerestufe</div>
      <div class="rec-sub" id="rec-steps">Soll-Inkr: 0 | ET6-Inkr: 270</div>
    </div>
    <div class="rec-val" id="rec-level">Stufe 1</div>
  </div>

  <div class="card">
    <h2>Live-Telemetrie</h2>
    <div class="kpi-grid">
      <div class="kpi">
        <div class="kpi-title">Geschwindigkeit (v_act)</div>
        <div class="kpi-num" id="val-speed">0.0 <span>km/h</span></div>
      </div>
      <div class="kpi">
        <div class="kpi-title">Kadenz (GPIO 11)</div>
        <div class="kpi-num" id="val-cad">0 <span>rpm</span></div>
      </div>
      <div class="kpi">
        <div class="kpi-title">Ist-Leistung (Pe aus ET6)</div>
        <div class="kpi-num" id="val-pwr-act">0 <span>W</span></div>
      </div>
      <div class="kpi">
        <div class="kpi-title">Soll-Leistung (Strecke)</div>
        <div class="kpi-num" id="val-pwr-tgt">0 <span>W</span></div>
      </div>
      <div class="kpi">
        <div class="kpi-title">Kurbelmoment (Mk)</div>
        <div class="kpi-num" id="val-torque">0.0 <span>Nm</span></div>
      </div>
      <div class="kpi">
        <div class="kpi-title">Gesamtwiderstand (Fges)</div>
        <div class="kpi-num" id="val-force">0.0 <span>N</span></div>
      </div>
    </div>
  </div>

  <div class="card">
    <h2>Strecken- &amp; Fahrzeugparameter</h2>

    <div class="slider-block">
      <div class="slider-header">
        <span>Steigung (s)</span>
        <span class="slider-val" id="lbl-slope">0.0 %</span>
      </div>
      <input type="range" id="in-slope" min="-10" max="20" step="0.5" value="0"
             oninput="onSlopeSlide(this.value)">
    </div>

    <div class="input-grid">
      <div class="field">
        <label for="in-inkr">Aktuelle ET6-Stufe (1 - 24)</label>
        <input type="number" id="in-inkr" step="1" min="1" max="24" value="7" onchange="sendParams()">
      </div>
      <div class="field">
        <label for="in-weight">Systemgewicht m (kg)</label>
        <input type="number" id="in-weight" step="1" min="40" max="250" value="120" onchange="sendParams()">
      </div>
      <div class="field">
        <label for="in-cr">Rollwiderstand (cr)</label>
        <input type="number" id="in-cr" step="0.0005" min="0.001" max="0.05" value="0.007" onchange="sendParams()">
      </div>
      <div class="field">
        <label for="in-cw">Luftwiderstand (cw * A)</label>
        <input type="number" id="in-cw" step="0.01" min="0.05" max="1.5" value="0.26" onchange="sendParams()">
      </div>
      <div class="field">
        <label for="in-wind">Windgeschwindigkeit (m/s)</label>
        <input type="number" id="in-wind" step="0.5" min="-30" max="30" value="0" onchange="sendParams()">
      </div>
      <div class="field">
        <label>Radumfang (fix)</label>
        <input type="text" value="2200 mm" disabled>
      </div>
    </div>

    <button class="apply-btn" onclick="sendParams()">Werte uebernehmen</button>
  </div>

  <script>
    let initialized = false;

    function onSlopeSlide(val) {
      document.getElementById('lbl-slope').textContent = parseFloat(val).toFixed(1) + ' %';
      sendParams();
    }

    function sendParams() {
      const s = document.getElementById('in-slope').value;
      const cr = document.getElementById('in-cr').value;
      const cw = document.getElementById('in-cw').value;
      const w = document.getElementById('in-wind').value;
      const m = document.getElementById('in-weight').value;
      const inkr = document.getElementById('in-inkr').value;

      const url = '/physik_set?slope=' + encodeURIComponent(s) +
                  '&cr=' + encodeURIComponent(cr) +
                  '&cw=' + encodeURIComponent(cw) +
                  '&wind=' + encodeURIComponent(w) +
                  '&weight=' + encodeURIComponent(m) +
                  '&inkr=' + encodeURIComponent(inkr);
      fetch(url);
    }

    async function fetchData() {
      try {
        const res = await fetch('/data');
        const d = await res.json();

        document.getElementById('hdr-mode').textContent = d.mode;
        document.getElementById('rec-level').textContent = 'Stufe ' + d.recLevel;
        document.getElementById('rec-steps').textContent =
          'Soll-Inkr: ' + d.posTgt + ' | Aktive ET6-Stufe: ' + d.inkrInput;

        document.getElementById('val-speed').innerHTML = d.speed.toFixed(1) + ' <span>km/h</span>';
        document.getElementById('val-cad').innerHTML = d.cadence + ' <span>rpm</span>';
        document.getElementById('val-pwr-act').innerHTML = d.pwrAct + ' <span>W</span>';
        document.getElementById('val-pwr-tgt').innerHTML = d.pwrTgt + ' <span>W</span>';
        document.getElementById('val-torque').innerHTML = d.torque.toFixed(1) + ' <span>Nm</span>';
        document.getElementById('val-force').innerHTML = d.force.toFixed(1) + ' <span>N</span>';

        if (!initialized) {
          initialized = true;
          document.getElementById('in-slope').value = d.slope;
          document.getElementById('lbl-slope').textContent = d.slope.toFixed(1) + ' %';
          document.getElementById('in-cr').value = d.cr;
          document.getElementById('in-cw').value = d.cw;
          document.getElementById('in-wind').value = d.wind;
          document.getElementById('in-weight').value = d.weight;
          document.getElementById('in-inkr').value = d.inkrInput;
        }
      } catch (e) {}
    }

    setInterval(fetchData, 250);
    fetchData();
  </script>
</body>
</html>
)rawliteral";
// clang-format on


static const char *modeToString(OpMode m)
{
switch (m)
{
case OpMode::LISTEN: return "LISTEN";
case OpMode::HOMING: return "HOMING";
case OpMode::MANUAL: return "MANUAL";
case OpMode::PULS:   return "PULS";
case OpMode::SIMU:   return "SIMU";
default:             return "UNKNOWN";
}
}
void handleRoot() { server.send_P(200, "text/html", INDEX_HTML); }
void handlePhysik() { server.send_P(200, "text/html", PHYSIK_HTML); }
// Hilfsfunktion: Escaped Anführungszeichen für sauberes JSON
static void appendJsonEscaped(String &dst, const char *src)
{
dst += '"';
for (const char *p = src; *p; p++)
{
if (*p == '"' || *p == 92)
{
dst += (char)92;
}
dst += *p;
}
dst += '"';
}
void handleData()
{
  String logsJson = "[";
  portENTER_CRITICAL(&logMux);
  bool first = true;
  while (logReadIdx < logWriteIdx)
    {
      if (!first)
        {
          logsJson += ",";
        }
      first = false;
      uint32_t idx = logReadIdx % LOG_BUFFER_SIZE;
      appendJsonEscaped(logsJson, logBuffer[idx]);
      logReadIdx = logReadIdx + 1;
    }
  portEXIT_CRITICAL(&logMux);
  logsJson += "]";

  char headerJson[512];
  snprintf(headerJson, sizeof(headerJson),
           "{"
           "\"mode\":\"%s\","
           "\"g1\":%s,"
           "\"g2\":%s,"
           "\"g3\":%s,"
           "\"g10\":%s,"
           "\"g11\":%s,"
           "\"g12\":%s,"
           "\"g13\":%s,"
           "\"cadence\":%ld,"
           "\"posAct\":%ld,"
           "\"posTgt\":%lu,"
           "\"recLevel\":%lu,"
           "\"speed\":%.2f,"
           "\"pwrAct\":%lu,"
           "\"pwrTgt\":%lu,"
           "\"torque\":%.2f,"
           "\"force\":%.2f,"
           "\"slope\":%.1f,"
           "\"cr\":%.4f,"
           "\"cw\":%.3f,"
           "\"wind\":%.1f,"
           "\"weight\":%.1f,"
           "\"inkrInput\":%ld,"
           "\"logs\":",
           modeToString(systemData.controlMode),
           gpioData.motorPosOutputActive ? "true" : "false",
           gpioData.motorNegOutputActive ? "true" : "false",
           gpioData.motorDriveNegActive ? "true" : "false",
           gpioData.encoderRawPulse ? "true" : "false",
           gpioData.cadenceRawPulse ? "true" : "false",
           gpioData.referenceSwitchPressed ? "true" : "false",
           gpioData.supplyInkrementalActive ? "true" : "false",
           (long)systemData.cadenceRPM,
           (long)gpioData.actualMotorPosition,
           (unsigned long)gpioData.targetMotorPosition,
           (unsigned long)systemData.recommendedLevel,
           systemData.speedKmH,
           (unsigned long)systemData.currentPowerWatt,
           (unsigned long)systemData.targetPowerWatt,
           systemData.targetTorqueNm,
           systemData.totalForceN,
           webData.targetSlope,
           webData.crRollResist,
           webData.cwAero,
           webData.windSpeedMs,
           webData.systemWeightKg,
           (long)webData.manualInkremente);

  String fullJson;
  fullJson.reserve(strlen(headerJson) + logsJson.length() + 4);
  fullJson += headerJson;
  fullJson += logsJson;
  fullJson += "}";

  server.send(200, "application/json", fullJson);
}
void handlePhysikSet()
{
if (server.hasArg("slope"))  webSimSlope = server.arg("slope").toFloat();
if (server.hasArg("cr"))     webSimCr = server.arg("cr").toFloat();
if (server.hasArg("cw"))     webSimCw = server.arg("cw").toFloat();
if (server.hasArg("wind"))   webSimWind = server.arg("wind").toFloat();
if (server.hasArg("weight")) webSimWeight = server.arg("weight").toFloat();
if (server.hasArg("inkr"))   webSimInkremente = server.arg("inkr").toInt();
server.send(200, "text/plain", "OK");
}
void handleResetPos()
{
isrEncoderCount = 0;
gpioData.actualMotorPosition = 0;
WEB_LOG("Manueller Reset: Motorposition auf 0 gesetzt.");
server.send(200, "text/plain", "OK");
}
void handleMode()
{
if (server.hasArg("set"))
{
String m = server.arg("set");
if (m == "listen")
{
systemData.controlMode = OpMode::LISTEN;
WEB_LOG("Modus gewechselt -> LISTEN");
}
}
server.send(200, "text/plain", "OK");
}
void WebDashboard_init()
{
server.on("/", handleRoot);
server.on("/physik", handlePhysik);
server.on("/physik_set", handlePhysikSet);
server.on("/data", handleData);
server.on("/mode", handleMode);
server.on("/resetpos", HTTP_GET, handleResetPos);
server.begin();
WEB_LOG("Web-Dashboard aktiv auf Port 80 (/ und /physik).");
}

void handleWebDashboard() { server.handleClient(); }