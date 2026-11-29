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
// WEB-OBERFLÄCHE (HTML + JS)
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

    /* Debug Terminal */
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
    <span class="mode-badge" id="hdr-mode">LISTEN</span>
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

  <!-- LIVE DEBUG LOG -->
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
// Hilfsfunktion: Escaped Anführungszeichen für sauberes JSON
static void appendJsonEscaped(String &dst, const char *src)
{
  dst += '"';
  for (const char *p = src; *p; p++)
    {
      if (*p == '"' || *p == 92) // 92 = ASCII-Code für Backslash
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

  char headerJson[256];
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
           "\"logs\":",
           modeToString(systemData.controlMode),
           gpioData.motorPosOutputActive ? "true" : "false",
           gpioData.motorNegOutputActive ? "true" : "false",
           gpioData.motorDriveNegActive ? "true" : "false",
           gpioData.encoderRawPulse ? "true" : "false",
           gpioData.cadenceRawPulse ? "true" : "false",
           gpioData.referenceSwitchPressed ? "true" : "false",  // g12 = Referenzschalter (GPIO 12)
           gpioData.supplyInkrementalActive ? "true" : "false", // g13 = Encoder-Versorgung (GPIO 13)
           (long)systemData.cadenceRPM,
           (long)gpioData.actualMotorPosition);

  String fullJson;
  fullJson.reserve(strlen(headerJson) + logsJson.length() + 4);
  fullJson += headerJson;
  fullJson += logsJson;
  fullJson += "}";

  server.send(200, "application/json", fullJson);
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
server.on("/data", handleData);
server.on("/mode", handleMode);
server.on("/resetpos", HTTP_GET, handleResetPos);
server.begin();
WEB_LOG("Web-Dashboard aktiv auf Port 80.");
}
void handleWebDashboard() { server.handleClient(); }