#include "config.h"
#include "modules.h"
#include <ESPmDNS.h>
//#include "secrets.h"
#include "system_data.h"
#include <ArduinoOTA.h>
#include <NimBLEDevice.h>
#include <WiFi.h>
#include <Preferences.h>
#include "driver/gpio.h"
#include "driver/gpio_filter.h"

static NimBLEUUID hrServiceUUID("180D");
static NimBLEUUID hrCharUUID("2A37");
static NimBLEUUID batServiceUUID("180F");
static NimBLEUUID batCharUUID("2A19");

static NimBLEAdvertisedDevice myDevice;
static bool hasDevice = false;
static NimBLEClient *pClient = nullptr;
static bool doConnect = false;

static void enableHardwareGlitchFilter(uint8_t pin)
{
  gpio_glitch_filter_handle_t filter_handle = NULL;
  gpio_pin_glitch_filter_config_t filter_config = {
      .clk_src = GLITCH_FILTER_CLK_SRC_DEFAULT,
      .gpio_num = (gpio_num_t)pin,
  };
  if (gpio_new_pin_glitch_filter(&filter_config, &filter_handle) == ESP_OK)
    {
      gpio_glitch_filter_enable(filter_handle);
    }
}

static void hrNotifyCallback(NimBLERemoteCharacteristic *pBLERemoteCharacteristic,
                             uint8_t *pData, size_t length, bool isNotify)
{
  if (length >= 2 && ((pData[0] & 0x01) == 0 || length >= 3))
    {
      uint8_t flags = pData[0];
      int32_t rawHeartRate = 0;

      if ((flags & 0x01) == 0)
        {
          rawHeartRate = pData[1];
        }
      else
        {
          rawHeartRate = pData[1] | (pData[2] << 8);
        }

      // --- DER REKURSIVE FILTER ---
      if (rawHeartRate > 0)
        {
          pulsGurtData.hrSum -= pulsGurtData.hrBuffer[pulsGurtData.bufferIndex];
          pulsGurtData.hrBuffer[pulsGurtData.bufferIndex] = rawHeartRate;
          pulsGurtData.hrSum += rawHeartRate;

          pulsGurtData.bufferIndex++;
          if (pulsGurtData.bufferIndex >= HR_BUFFER_SIZE)
            {
              pulsGurtData.bufferIndex = 0;
            }

          pulsGurtData.heartRateBPM = rawHeartRate;
          pulsGurtData.heartRateAverage = pulsGurtData.hrSum / HR_BUFFER_SIZE;
          rxHeartRate = rawHeartRate;
        }
    }
}

// Callback-Klasse für die NimBLE 2.x Gerätesuche
class MyScanCallbacks : public NimBLEScanCallbacks
{
  void onResult(const NimBLEAdvertisedDevice *advertisedDevice) override
  {
    if (advertisedDevice->isAdvertisingService(hrServiceUUID))
      {
        NimBLEDevice::getScan()->stop();
        myDevice = *advertisedDevice;
        hasDevice = true;
        doConnect = true;
        WEB_LOG("-> Pulsgurt in Reichweite gefunden!");
      }
  }
};

// Verbindungsaufbau zum Pulsgurt via NimBLE 2.x
bool connectToHeartRateSensor()
{
  if (!hasDevice)
    {
      return false;
    }

  WEB_LOG("-> Verbinde mit Pulsgurt (NimBLE 2.x)...");

  if (pClient == nullptr)
    {
      pClient = NimBLEDevice::createClient();
    }

  if (!pClient->connect(&myDevice))
    {
      return false;
    }

  // 1. Herzfrequenz-Dienst abonnieren
  NimBLERemoteService *pRemoteService = pClient->getService(hrServiceUUID);
  if (pRemoteService != nullptr)
    {
      NimBLERemoteCharacteristic *pRemoteCharacteristic =
          pRemoteService->getCharacteristic(hrCharUUID);
      if (pRemoteCharacteristic != nullptr &&
          pRemoteCharacteristic->canNotify())
        {
          if (pRemoteCharacteristic->subscribe(true, hrNotifyCallback))
            {
              rxHrConnected = true;
              WEB_LOG("-> Puls-Kanal erfolgreich abonniert.");
            }
        }
    }

  // 2. Batterieladezustand auslesen
  NimBLERemoteService *pBatService = pClient->getService(batServiceUUID);
  if (pBatService != nullptr)
    {
      NimBLERemoteCharacteristic *pBatCharacteristic =
          pBatService->getCharacteristic(batCharUUID);
      if (pBatCharacteristic != nullptr && pBatCharacteristic->canRead())
        {
          std::string val = pBatCharacteristic->readValue();
          if (val.length() > 0)
            {
              rxHrBattery = (uint8_t)val[0];
              WEB_LOG("-> Pulsgurt-Batterie: %ld %%\n", rxHrBattery);
            }
        }
    }

  return rxHrConnected;
}

// Wird zyklisch im Wireless-Task auf Core 0 aufgerufen
void handleHeartRateConnection()
{
  if (doConnect)
    {
      if (connectToHeartRateSensor())
        {
          WEB_LOG("-> Pulsgurt erfolgreich gekoppelt!");
        }
      else
        {
          WEB_LOG(
              "-> Verbindungsaufbau fehlgeschlagen. Starte neuen Suchlauf...");
          NimBLEDevice::getScan()->start(5000, false); // 5000 ms
        }
      doConnect = false;
    }

  // Automatischer Reconnect bei Verbindungsabbruch
  if (pClient != nullptr && !pClient->isConnected() && rxHrConnected)
    {
      rxHrConnected = false;
      rxHeartRate = 0;
      WEB_LOG("-> Verbindung zum Pulsgurt verloren. Suche erneut...");
      NimBLEDevice::getScan()->start(5000, false); // 5000 ms
    }
}

void initHeartRateScan()
{
  NimBLEScan *pBLEScan = NimBLEDevice::getScan();
  pBLEScan->setScanCallbacks(new MyScanCallbacks(), false);
  pBLEScan->setInterval(1349);
  pBLEScan->setWindow(449);
  pBLEScan->setActiveScan(true);
  pBLEScan->start(5000, false); // 5000 ms
  WEB_LOG("-> NimBLE 2.x Suchlauf nach Pulsgurt gestartet...");
}

void ESP_init()
{
  //Serial.begin(115200);
  //delay(1500); // Wartet auf USB-CDC-Verbindung unter Windows
  WEB_LOG("=== BOOT START ===");
  
  // Defektes Onboard-Display hart ausschalten (Ausgänge auf 0 setzen)
  pinMode(PIN_POWER_ON, OUTPUT);
  digitalWrite(PIN_POWER_ON, LOW);
  pinMode(PIN_LCD_BL, OUTPUT);
  digitalWrite(PIN_LCD_BL, LOW);

  // 1. GPIO Pins konfigurieren (Mit internen Pull-Ups)
  pinMode(MOTOR_DRIVE_NEG_PIN, INPUT_PULLUP);
  pinMode(KADENCE_PIN, INPUT_PULLUP);
  pinMode(INKREMENTAL_PIN, INPUT_PULLUP);
  pinMode(REFERENCE_PIN, INPUT_PULLUP);
  pinMode(SUPPLY_ENCODER_PIN, INPUT_PULLUP); // Im LISTEN-Modus zunächst Eingang

  // Hardware-Glitch-Filter für Sensoreingänge aktivieren
  enableHardwareGlitchFilter(MOTOR_DRIVE_NEG_PIN);
  enableHardwareGlitchFilter(INKREMENTAL_PIN);
  enableHardwareGlitchFilter(REFERENCE_PIN);
  enableHardwareGlitchFilter(KADENCE_PIN);

  // Pins für Gangschaltung und Menü
  pinMode(GEAR_PLUS, INPUT_PULLUP);
  pinMode(GEAR_MINUS, INPUT_PULLUP);
  pinMode(MENU_SWITCH, INPUT_PULLUP);
  pinMode(MENU_EDIT, INPUT_PULLUP);

  // DRV8833 PWM Pins an die Hardware-Kanäle koppeln
  ledcAttach(MOTOR_POS_PIN, PWM_FREQ, PWM_RES_BITS);
  ledcAttach(MOTOR_NEG_PIN, PWM_FREQ, PWM_RES_BITS);
  ledcWrite(MOTOR_POS_PIN, 0);
  ledcWrite(MOTOR_NEG_PIN, 0);

  // 2. Hardware-Interrupts aktivieren
  attachInterrupt(digitalPinToInterrupt(KADENCE_PIN), cadenceISR, FALLING);
  //attachInterrupt(digitalPinToInterrupt(INKREMENTAL_PIN), encoderISR, FALLING);
  attachInterrupt(digitalPinToInterrupt(REFERENCE_PIN), referenceISR, RISING);

  // 3. Systemdaten-Modell initialisieren
  systemData.cadenceRPM = 0;
  systemData.heartRateBPM = 0;
  systemData.controlMode = OpMode::LISTEN;

  gpioData.motorPosOutputActive = false;
  gpioData.motorNegOutputActive = false;

  gpioData.pedalPulseDetected = false;
  systemData.currentGear = 4;
  systemData.speedKmH = 0.0f;
  systemData.currentPowerWatt = 0;
  
  webData.simActive = false;
  webData.targetSlope = 0.0f;

  // --- 4. PULSGURT MIT 90 BPM INITIALISIEREN ---
  pulsGurtData.hrSensorConnected = false;
  pulsGurtData.heartRateBPM = 90;
  pulsGurtData.heartRateAverage = 90;
  pulsGurtData.batteryPercent = 100;
  pulsGurtData.bufferIndex = 0;
  pulsGurtData.hrSum = 900; // 10 Einträge * 90 bpm
  for (int32_t i = 0; i < HR_BUFFER_SIZE; i++)
    {
      pulsGurtData.hrBuffer[i] = 90;
    }

  // --- 5. MOTORRAMPEN INITIALISIEREN ---
  gpioData.currentMotorState = MotorState::STOPPED;
  gpioData.motorStateStartTime = 0;
  gpioData.activeDirectionPos = true;
  gpioData.actualMotorPosition = 100;
  gpioData.targetMotorPosition = 0;

  
  WEB_LOG("-> [1] ESP32-Basis & Interrupt-GPIOs erfolgreich konfiguriert.");
}

void WLAN_init()
{
  Preferences prefs;
  prefs.begin("wifi_cfg", true); // Nur lesend öffnen
  String savedSSID = prefs.getString("ssid", "");
  String savedPASS = prefs.getString("pass", "");
  prefs.end();

  if (savedSSID.length() == 0)
    {
      WEB_LOG("-> Keine WLAN-Daten im Flash! Starte Backup-Hotspot...");
      WiFi.mode(WIFI_AP);
      WiFi.setSleep(false);
      WiFi.softAP("DIY-Smartbike", "smartbike123", 6, 0, 4);
      WEB_LOG("-> Hotspot IP: http://%s", WiFi.softAPIP().toString().c_str());
      return;
    }
    
  Serial.println("--- Verbinde mit Heim-WLAN ---");
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false); // Energiesparmodus aus -> stabilere & schnellere Verbindung
  WiFi.setHostname("smartbike");
  WiFi.begin(savedSSID.c_str(), savedPASS.c_str());

  // Maximal 10 Sekunden (20 x 500ms) auf Router-Verbindung warten
  int retries = 0;
  while (WiFi.status() != WL_CONNECTED && retries < 20)
    {
      delay(500);
      Serial.print(".");
      retries++;
    }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED)
    {
      WEB_LOG("-> Heim-WLAN verbunden: %s", savedSSID.c_str());
      WEB_LOG("-> Dashboard IP: http://%s", WiFi.localIP().toString().c_str());

      if (MDNS.begin("smartbike"))
        {
          MDNS.addService("http", "tcp", 80);
          WEB_LOG("-> Direktaufruf: http://smartbike.local");
        }
    }
  else
    {
      // Fallback: Falls Heim-WLAN nicht erreichbar ist, öffne Backup-Hotspot
      WEB_LOG("-> Heim-WLAN fehlgeschlagen! Starte Backup-Hotspot...");
      WiFi.mode(WIFI_AP);
      WiFi.setSleep(false);
      WiFi.softAP("DIY-Smartbike", "smartbike123", 6, 0, 4);
      WiFi.setTxPower(WIFI_POWER_15dBm);
      WEB_LOG("-> Hotspot IP: http://%s", WiFi.softAPIP().toString().c_str());
    }

  // Kabellose Updates (OTA) aktivieren
  ArduinoOTA.setHostname("smartbike");
  ArduinoOTA.setPassword("ergometer123");

  ArduinoOTA.onStart([]() { Serial.println("Start des OTA-Updates..."); });
  ArduinoOTA.onEnd([]() { Serial.println("\nOTA-Update fertig! Neustart..."); });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("Fortschritt: %u%%\r", (progress / (total / 100)));
  });
  ArduinoOTA.onError([](ota_error_t error) { Serial.printf("OTA-Fehler [%u]\n", error); });

  ArduinoOTA.begin();
  WEB_LOG("-> OTA-Updates bereit!");
}

void Bluetooth_init()
{
  NimBLEDevice::init("DIY-Smartbike");
  initHeartRateScan();
  WEB_LOG("-> NimBLE Client aktiv auf Core 0.");
}

void handleWlanOTA()
{
      ArduinoOTA.handle();
}