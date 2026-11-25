#include "config.h"
#include "modules.h"
#include "system_data.h"
#include <WebServer.h>
#include <WiFi.h>

WebServer server(80);

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="de">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>DIY-Smartbike Cockpit</title>
  <style>
    body {
      background-color: #0b0e11;
      color: #e2e8f0;
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
      margin: 0;
      padding: 14px;
      display: flex;
      flex-direction: column;
      align-items: center;
    }
    h2, h3 {
      margin: 0 0 12px 0;
      color: #38bdf8;
      width: 100%;
      max-width: 900px;
      border-bottom: 1px solid #1e293b;
      padding-bottom: 6px;
    }
    .grid {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(340px, 1fr));
      gap: 12px;
      width: 100%;
      max-width: 900px;
      margin-bottom: 18px;
    }
    table {
      border-collapse: collapse;
      width: 100%;
      background-color: #131820;
      border-radius: 8px;
      overflow: hidden;
      border: 1px solid #1e293b;
    }
    th {
      background-color: #1e293b;
      color: #94a3b8;
      text-align: left;
      padding: 8px 12px;
      font-size: 0.85rem;
      text-transform: uppercase;
    }
    td {
      border-bottom: 1px solid #1e293b;
      padding: 9px 12px;
      font-size: 0.95rem;
    }
    td.val {
      font-family: 'Courier New', Courier, monospace;
      font-weight: bold;
      color: #4ade80;
      text-align: right;
      font-size: 1.05rem;
    }
    td.disc {
      color: #f87171;
    }
    .sim-box {
      width: 100%;
      max-width: 876px;
      border: 1px solid #1e293b;
      background-color: #131820;
      padding: 14px;
      border-radius: 8px;
    }
    .control-row {
      margin: 12px 0;
      display: flex;
      flex-direction: column;
    }
    label {
      display: flex;
      justify-content: space-between;
      margin-bottom: 6px;
      font-weight:600;
    }
    input[type=range] {
      width: 100%;
      accent-color: #38bdf8;
      height: 24px;
    }
    .toggle-row {
      display: flex;
      align-items: center;
      gap: 10px;
      font-size: 1.05rem;
      margin-bottom: 12px;
    }
    input[type=checkbox] {
      width: 22px;
      height: 22px;
      accent-color: #38bdf8;
    }
    .btn-row {
      display: flex;
      gap: 10px;
      margin-top: 14px;
      flex-wrap: wrap;
    }
    button {
      background-color: #1e293b;
      color: #38bdf8;
      border: 1px solid #38bdf8;
      padding: 10px 16px;
      border-radius: 6px;
      font-size: 0.95rem;
      font-weight: bold;
      cursor: pointer;
      flex: 1;
      min-width: 120px;
    }
    button:active {
      background-color: #38bdf8;
      color: #0b0e11;
    }
    button.ref-btn {
      border-color: #f59e0b;
      color: #fbbf24;
    }
    button.ref-btn:active {
      background-color: #f59e0b;
      color: #0b0e11;
    }
    .status {
      margin-top: 10px;
      font-size: 0.8rem;
      color: #64748b;
    }
  </style>
</head>
<body>
  <h2>DIY-SMARTBIKE LIVE-TELEMETRIE</h2>
  <div class="grid">
    <table>
      <thead><tr><th>Sensor / App</th><th style="text-align:right">Wert</th></tr></thead>
      <tbody id="col1"></tbody>
    </table>
    <table>
      <thead><tr><th>Antrieb / Motor</th><th style="text-align:right">Wert</th></tr></thead>
      <tbody id="col2"></tbody>
    </table>
  </div>

  <div class="sim-box">
    <h3>SCHREIBTISCH-SIMULATION</h3>
    <div class="toggle-row">
      <input type="checkbox" id="simActive" onchange="sendSim()">
      <label for="simActive" style="margin:0">Simulation aktiv (Sensoren + virtueller Motor)</label>
    </div>

    <div class="control-row">
      <label><span>Kadenz:</span><span id="rpmVal">85 RPM</span></label>
      <input type="range" id="rpm" min="0" max="140" value="85" oninput="updateLabels()" onchange="sendSim()">
    </div>

    <div class="control-row">
      <label><span>Steigung:</span><span id="slopeVal">0.0 %</span></label>
      <input type="range" id="slope" min="-10" max="20" step="0.5" value="0" oninput="updateLabels()" onchange="sendSim()">
    </div>

    <div class="btn-row">
      <button onclick="sendAction('gear_down')">Gang -</button>
      <button onclick="sendAction('gear_up')">Gang +</button>
      <button class="ref-btn" onclick="sendAction('ref')">Referenz-Schalter (IstPos = 0)</button>
    </div>
  </div>

  <div class="status" id="status">Verbinde...</div>

  <script>
    function updateLabels() {
      document.getElementById('rpmVal').textContent = document.getElementById('rpm').value + ' RPM';
      document.getElementById('slopeVal').textContent = parseFloat(document.getElementById('slope').value).toFixed(1) + ' %';
    }

    async function sendSim() {
      updateLabels();
      const active = document.getElementById('simActive').checked ? 1 : 0;
      const rpm = document.getElementById('rpm').value;
      const slope = document.getElementById('slope').value;
      await fetch(`/sim?active=${active}&rpm=${rpm}&slope=${slope}`);
    }

    async function sendAction(cmd) {
      await fetch(`/action?cmd=${cmd}`);
      updateMatrix();
    }

    function renderRows(items) {
      return items.map(item => {
        const isDisc = item.includes('Disc');
        return `<tr><td>${item}</td><td class="val ${isDisc ? 'disc' : ''}">${item}</td></tr>`;
      }).join('');
    }

    async function updateMatrix() {
      try {
        const res = await fetch('/data');
        const data = await res.json();
        document.getElementById('col1').innerHTML = renderRows(data.col1);
        document.getElementById('col2').innerHTML = renderRows(data.col2);
        document.getElementById('status').textContent = 'Live-Update aktiv (' + new Date().toLocaleTimeString() + ')';
      } catch (e) {
        document.getElementById('status').textContent = 'Verbindung unterbrochen...';
      }
    }
    setInterval(updateMatrix, 300);
    updateMatrix();
  </script>
</body>
</html>
)rawliteral";

// Virtueller Stellmotor & Referenzschalter (wird alle 10ms in main_prg aufgerufen)
void simulateMotorHardware()
{
  if (!webSimActive) return;

  // 1. Wenn der Referenz-Button geklickt wurde, Endschalter für 300ms betätigen & IstPos nullen
  if (webSimRefTriggerUntil > millis())
    {
      gpioData.referenceSwitchPressed = true;
      gpioData.actualMotorPosition = 0;
      return;
    }
  else
    {
      gpioData.referenceSwitchPressed = false;
    }

  // 2. Motorbewegung simulieren (alle 20ms ein Inkrement in die aktive Drehrichtung)
  static uint32_t lastStepTime = 0;
  if (gpioData.currentMotorState != MotorState::STOPPED && (millis() - lastStepTime >= 20))
    {
      lastStepTime = millis();
      if (gpioData.activeDirectionPos)
        {
          // Motor + -> IstPos steigt
          if (gpioData.actualMotorPosition < 750)
            {
              gpioData.actualMotorPosition++;
            }
        }
      else
        {
          // Motor - -> IstPos sinkt
          if (gpioData.actualMotorPosition > 0)
            {
              gpioData.actualMotorPosition--;
            }
        }
    }
}

const char *getOpModeText(OpMode mode)
{
  switch (mode)
    {
      case OpMode::HOMING: return "Homing";
      case OpMode::MANUAL: return "Manual";
      case OpMode::PULS:   return "Puls";
      case OpMode::SIMU:   return "Simu";
      default:             return "Unbekannt";
    }
}

const char *getMotorStateText(MotorState state)
{
  switch (state)
    {
      case MotorState::STOPPED:  return "STOP";
      case MotorState::ACCEL:    return "ACCEL";
      case MotorState::RUNNING:  return "RUN";
      case MotorState::DECEL:    return "DECEL";
      case MotorState::BACKLASH: return "BACKLASH";
      default:                   return "?";
    }
}

void handleMatrixData()
{
  char buf[64];
  String col1 = "[";
  String col2 = "[";

  auto addItem = [](String &arr, const char *name, const char *val) {
    if (arr.length() > 1) arr += ",";
    arr += "[\"" + String(name) + "\",\"" + String(val) + "\"]";
  };

  // --- LINKE TABELLE: Sensoren, App & Fahrphysik ---
  if (pulsGurtData.hrSensorConnected)
    snprintf(buf, sizeof(buf), "%lu bpm (Avg %lu)", pulsGurtData.heartRateBPM, pulsGurtData.heartRateAverage);
  else
    snprintf(buf, sizeof(buf), "Disc (%ld bpm)", systemData.heartRateBPM);
  addItem(col1, "Puls", buf);

  snprintf(buf, sizeof(buf), "%lu %%", pulsGurtData.batteryPercent);
  addItem(col1, "PulsBat", buf);

  if (ftmsData.btClientConnected || webSimActive)
    snprintf(buf, sizeof(buf), "%.1f %%", ftmsData.targetSlope);
  else
    snprintf(buf, sizeof(buf), "Disc (%.1f %%)", ftmsData.targetSlope);
  addItem(col1, "Steigung", buf);

  if (ftmsData.btClientConnected)
    snprintf(buf, sizeof(buf), "%.1f m/s", ftmsData.windSpeed);
  else
    snprintf(buf, sizeof(buf), "Disc (%.1f m/s)", ftmsData.windSpeed);
  addItem(col1, "WindSpeed", buf);

  if (ftmsData.btClientConnected)
    snprintf(buf, sizeof(buf), "%.4f crr", ftmsData.crr);
  else
    snprintf(buf, sizeof(buf), "Disc (%.4f crr)", ftmsData.crr);
  addItem(col1, "Ground (crr)", buf);

  snprintf(buf, sizeof(buf), "%s", gpioData.cadenceRawPulse ? "HIGH (1)" : "LOW (0)");
  addItem(col1, "Kadenz Pin", buf);

  snprintf(buf, sizeof(buf), "%ld RPM", systemData.cadenceRPM);
  addItem(col1, "Kadenz", buf);

  snprintf(buf, sizeof(buf), "%.1f km/h", systemData.speedKmH);
  addItem(col1, "Geschwindigkeit", buf);

  snprintf(buf, sizeof(buf), "%lu W (Soll %lu W)", systemData.currentPowerWatt, systemData.targetPowerWatt);
  addItem(col1, "Leistung", buf);

  snprintf(buf, sizeof(buf), "%.2f km", systemData.distanceMillimeters / 1000000.0f);
  addItem(col1, "Distanz", buf);

  // --- RECHTE TABELLE: Modus, Gang & Stellmotor ---
  addItem(col2, "OpMode", getOpModeText(systemData.controlMode));

// Aktuelle Übersetzung aus config.h (GEAR_RATIOS) auslesen
float currentRatio = 1.0f;
if (systemData.currentGear >= 1 && systemData.currentGear <= (uint32_t)GEAR_COUNT)
{
currentRatio = GEAR_RATIOS[systemData.currentGear - 1];
}
snprintf(buf, sizeof(buf), "%lu / %ld (%.2f)", systemData.currentGear, GEAR_COUNT, currentRatio);
addItem(col2, "Gang (Uebers.)", buf);
snprintf(buf, sizeof(buf), "%.2f Nm", systemData.targetTorqueNm);
addItem(col2, "Torque (Soll)", buf);
snprintf(buf, sizeof(buf), "%lu Inkr", gpioData.actualMotorPosition);
addItem(col2, "MotorIstPos", buf);
snprintf(buf, sizeof(buf), "%lu Inkr", gpioData.targetMotorPosition);
addItem(col2, "MotorSollPos", buf);
const char *dirText = "still";
if (gpioData.currentMotorState != MotorState::STOPPED)
{
dirText = gpioData.activeDirectionPos ? "rechts (+)" : "links (-)";
}
addItem(col2, "MotorRichtung", dirText);
addItem(col2, "MotorRampe", getMotorStateText(gpioData.currentMotorState));
snprintf(buf, sizeof(buf), "%s", gpioData.referenceSwitchPressed ? "AKTIV (1)" : "frei (0)");
addItem(col2, "RefSwitch", buf);
col1 += "]";
col2 += "]";
server.send(200, "application/json", "{\"col1\":" + col1 + ",\"col2\":" + col2 + "}");
}
void handleSimUpdate()
{
if (server.hasArg("active")) webSimActive = (server.arg("active").toInt() == 1);
if (server.hasArg("rpm")) webSimCadence = server.arg("rpm").toInt();
if (server.hasArg("slope")) webSimSlope = server.arg("slope").toFloat();
if (webSimActive)
{
rxTargetSlope = webSimSlope;
rxControlMode = 1;
}
else
{
rxControlMode = 0;
}
server.send(200, "text/plain", "OK");
}
void handleAction()
{
if (!server.hasArg("cmd"))
{
server.send(400, "text/plain", "Missing cmd");
return;
}
String cmd = server.arg("cmd");
if (cmd == "ref")
{
// Referenzschalter für 300ms aktivieren & IstPos = 0 setzen
webSimRefTriggerUntil = millis() + 300;
gpioData.actualMotorPosition = 0;
gpioData.referenceSwitchPressed = true;
}
else if (cmd == "gear_up")
{
if (systemData.currentGear < (uint32_t)GEAR_COUNT)
{
systemData.currentGear++;
}
}
else if (cmd == "gear_down")
{
if (systemData.currentGear > 1)
{
systemData.currentGear--;
}
}
server.send(200, "text/plain", "OK");
}
void WebDashboard_init()
{
if (WiFi.status() != WL_CONNECTED)
{
WiFi.disconnect(true);
delay(100);
WiFi.mode(WIFI_AP);
}
else
{
WiFi.mode(WIFI_AP_STA);
}
WiFi.softAP("DIY-Smartbike", "12345678", 6, 0, 4);
server.on("/", HTTP_GET, []() {
server.send_P(200, "text/html", INDEX_HTML);
});
server.on("/data", HTTP_GET, handleMatrixData);
server.on("/sim", HTTP_GET, handleSimUpdate);
server.on("/action", HTTP_GET, handleAction);
server.begin();
}
void handleWebDashboard()
{
server.handleClient();
}