#include "config.h"
#include "modules.h"
#include "system_data.h"
#include <Arduino.h>
#include <WebServer.h>

extern volatile int32_t isrEncoderCount;

static WebServer server(80);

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
      --bg: #0f172a;
      --card: #1e293b;
      --border: #334155;
      --text: #f8fafc;
      --muted: #94a3b8;
      --accent: #38bdf8;
      --green: #22c55e;
      --red: #ef4444;
    }
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
      background: var(--bg);
      color: var(--text);
      padding: 16px;
      max-width: 720px;
      margin: 0 auto;
    }
    header {
      display: flex;
      justify-content: space-between;
      align-items: center;
      margin-bottom: 16px;
      padding-bottom: 12px;
      border-bottom: 1px solid var(--border);
    }
    header h1 { font-size: 1.25rem; font-weight: 700; color: var(--accent); }
    .mode-badge {
      background: var(--card);
      border: 1px solid var(--border);
      padding: 4px 12px;
      border-radius: 999px;
      font-size: 0.85rem;
      font-weight: 700;
      color: var(--accent);
    }

    /* 4 Modus-Schalter */
    .mode-grid {
      display: grid;
      grid-template-columns: repeat(4, 1fr);
      gap: 8px;
      margin-bottom: 16px;
    }
    .mode-btn {
      padding: 12px 8px;
      border-radius: 8px;
      border: 1px solid var(--border);
      background: var(--card);
      color: var(--text);
      font-size: 0.95rem;
      font-weight: 700;
      cursor: pointer;
    }
    .mode-btn.active {
      background: var(--accent);
      color: #0f172a;
      border-color: var(--accent);
    }
    .mode-btn:disabled {
      opacity: 0.35;
      cursor: not-allowed;
    }

    /* GPIO-Liste */
    .card {
      background: var(--card);
      border: 1px solid var(--border);
      border-radius: 12px;
      padding: 16px;
    }
    .card h2 {
      font-size: 0.85rem;
      text-transform: uppercase;
      letter-spacing: 0.05em;
      color: var(--muted);
      margin-bottom: 12px;
    }
    .gpio-row {
      display: flex;
      justify-content: space-between;
      align-items: center;
      padding: 11px 12px;
      background: rgba(15, 23, 42, 0.55);
      border: 1px solid var(--border);
      border-radius: 8px;
      margin-bottom: 8px;
      gap: 10px;
    }
    .gpio-row:last-child { margin-bottom: 0; }
    .gpio-name { font-weight: 600; font-size: 0.95rem; }
    .gpio-right {
      display: flex;
      align-items: center;
      gap: 10px;
      text-align: right;
    }
    .gpio-extra {
      font-size: 0.85rem;
      color: var(--accent);
      font-weight: 600;
    }
    .pill {
      padding: 3px 12px;
      border-radius: 999px;
      font-weight: 700;
      font-size: 0.85rem;
      min-width: 58px;
      text-align: center;
    }
    .pill.on {
      background: rgba(34, 197, 94, 0.2);
      color: var(--green);
      border: 1px solid var(--green);
    }
    .pill.off {
      background: rgba(239, 68, 68, 0.15);
      color: var(--red);
      border: 1px solid var(--red);
    }
  </style>
</head>
<body>

  <header>
    <h1>DIY-Smartbike</h1>
    <span class="mode-badge" id="hdr-mode">LISTEN</span>
  </header>

  <!-- 4 MODUS-SCHALTER -->
  <div class="mode-grid">
    <button class="mode-btn active" id="btn-listen" onclick="setMode('listen')">Listen</button>
    <button class="mode-btn" id="btn-manual" disabled title="Kommt später">Manual</button>
    <button class="mode-btn" id="btn-puls" disabled title="Kommt später">Puls</button>
    <button class="mode-btn" id="btn-simu" onclick="resetPos()">Pos = 0</button>
  </div>

  <!-- GPIO-ZUSTÄNDE -->
  <div class="card">
    <h2>GPIO Live-Status &amp; Signale</h2>

    <div class="gpio-row">
      <span class="gpio-name">Motor positiv (GPIO 1)</span>
      <div class="gpio-right">
        <span class="pill off" id="g1">Aus</span>
      </div>
    </div>

    <div class="gpio-row">
      <span class="gpio-name">Motor negativ (GPIO 2)</span>
      <div class="gpio-right">
        <span class="pill off" id="g2">Aus</span>
      </div>
    </div>

    <div class="gpio-row">
      <span class="gpio-name">Motor fährt negativ (GPIO 3)</span>
      <div class="gpio-right">
        <span class="pill off" id="g3">Aus</span>
      </div>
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
      <span class="gpio-name">Referenz (GPIO 12)</span>
      <div class="gpio-right">
        <span class="pill off" id="g12">Aus</span>
      </div>
    </div>

    <div class="gpio-row">
      <span class="gpio-name">Encoder-Versorgung (GPIO 13)</span>
      <div class="gpio-right">
        <span class="pill off" id="g13">Aus</span>
      </div>
    </div>
  
  </div>

  <script>
    function resetPos() {
      fetch('/resetpos').then(() => fetchData());
    }
      
    function setPill(id, isOn) {
      const el = document.getElementById(id);
      el.textContent = isOn ? 'Ein' : 'Aus';
      el.className = 'pill ' + (isOn ? 'on' : 'off');
    }

    function setMode(mode) {
      fetch('/mode?set=' + mode);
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
      case OpMode::LISTEN:
        return "LISTEN";
      case OpMode::HOMING:
        return "HOMING";
      case OpMode::MANUAL:
        return "MANUAL";
      case OpMode::PULS:
        return "PULS";
      case OpMode::SIMU:
        return "SIMU";
      default:
        return "UNKNOWN";
    }
}

void handleRoot() { server.send_P(200, "text/html", INDEX_HTML); }

void handleData()
{
  char json[512];
  snprintf(json, sizeof(json),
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
           "\"posAct\":%ld"
           "}",
           modeToString(systemData.controlMode),
           gpioData.motorPosOutputActive ? "true" : "false",
           gpioData.motorNegOutputActive ? "true" : "false",
           gpioData.motorDriveNegActive ? "true" : "false",
           gpioData.encoderRawPulse ? "true" : "false",   // g10 = GPIO 10 (INKREMENTAL_PIN)
           gpioData.cadenceRawPulse ? "true" : "false",   // g11 = GPIO 11 (KADENCE_PIN)
           gpioData.referenceSwitchPressed ? "true" : "false", // g12 = GPIO 12 (REFERENCE_PIN)
           gpioData.reserve13Active ? "true" : "false",    
           (long)systemData.cadenceRPM,
           (long)gpioData.actualMotorPosition);

  server.send(200, "application/json", json);
}

void handleResetPos()
{
  isrEncoderCount = 0;
  gpioData.actualMotorPosition = 0;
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
        }
      // Manual, Puls und Simu sind vorerst gesperrt und folgen später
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
  Serial.println("-> Web-Dashboard aktiv auf Port 80.");
}

void handleWebDashboard() { server.handleClient(); }
