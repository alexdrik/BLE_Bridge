#include "config.h"
#include "modules.h"
#include "secrets.h"
#include "system_data.h"
#include <ArduinoOTA.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
// #include <TFT_eSPI.h>
#include <WiFi.h>

#define LGFX_USE_V1
#include <LovyanGFX.hpp>
//#include <LGFX_AUTODETECT.hpp>

class LGFX : public lgfx::LGFX_Device
{
  lgfx::Panel_ST7789 _panel_instance;
  lgfx::Bus_Parallel8 _bus_instance;
  lgfx::Light_PWM _light_instance;

public:
  LGFX(void)
  {
    {
      auto cfg = _bus_instance.config();
      cfg.freq_write = 16000000;
      cfg.pin_wr = 8;
      cfg.pin_rd = 9;
      cfg.pin_rs = 7; // DC
      cfg.pin_d0 = 39;
      cfg.pin_d1 = 40;
      cfg.pin_d2 = 41;
      cfg.pin_d3 = 42;
      cfg.pin_d4 = 45;
      cfg.pin_d5 = 46;
      cfg.pin_d6 = 47;
      cfg.pin_d7 = 48;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs = 6;
      cfg.pin_rst = 5;
      cfg.pin_busy = -1;
      cfg.panel_width = 170;
      cfg.panel_height = 320;
      cfg.offset_x = 35;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
      cfg.readable = true;
      cfg.invert = true;
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      _panel_instance.config(cfg);
    }

    {
      auto cfg = _light_instance.config();
      cfg.pin_bl = 38;
      cfg.invert = false;
      cfg.freq = 44100;
      cfg.pwm_channel = 7;
      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }

    setPanel(&_panel_instance);
  }
};

extern LGFX tft;
//extern TFT_eSPI tft;


// Physische Definition der globalen Bluetooth-Zeiger (nur hier!)
BLEServer *pServer = nullptr;
BLECharacteristic *pControlPointCharacteristic = nullptr;
BLECharacteristic *pBikeDataCharacteristic = nullptr;


static BLEUUID hrServiceUUID("0000180d-0000-1000-8000-00805f9b34fb");
static BLEUUID hrCharUUID("00002a37-0000-1000-8000-00805f9b34fb");
static BLEUUID batServiceUUID("0000180f-0000-1000-8000-00805f9b34fb");
static BLEUUID batCharUUID("00002a19-0000-1000-8000-00805f9b34fb");
static BLEUUID ftmsServiceUUID("00001826-0000-1000-8000-00805f9b34fb");
static BLEUUID ftmsControlPointUUID("00002ad9-0000-1000-8000-00805f9b34fb");
static BLEUUID ftmsBikeDataUUID("00002ad2-0000-1000-8000-00805f9b34fb");

static BLEAdvertisedDevice *myDevice;
static BLEClient *pClient = nullptr;
static bool doConnect = false;

static void hrNotifyCallback(BLERemoteCharacteristic *pBLERemoteCharacteristic,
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
          // 1. Letzten (ältesten) Wert an der Zeigerposition abziehen
          pulsGurtData.hrSum -= pulsGurtData.hrBuffer[pulsGurtData.bufferIndex];

          // 2. Neuen Wert in den Puffer schreiben
          pulsGurtData.hrBuffer[pulsGurtData.bufferIndex] = rawHeartRate;

          // 3. Neuen Wert auf die Summe aufaddieren
          pulsGurtData.hrSum += rawHeartRate;

          // 4. Index für den nächsten Wert verschieben (mit Ringüberlauf)
          pulsGurtData.bufferIndex++;
          if (pulsGurtData.bufferIndex >= HR_BUFFER_SIZE)
            {
              pulsGurtData.bufferIndex = 0;
            }

          // 5. Mittelwert berechnen und an Core 1 übergeben
          pulsGurtData.heartRateBPM = rawHeartRate;
          pulsGurtData.heartRateAverage = pulsGurtData.hrSum / HR_BUFFER_SIZE;
          rxHeartRate = rawHeartRate;
        }
    }
}

// Callback-Klasse für die Geräte-Suche (Scan)
class MyAdvertisedDeviceCallbacks : public BLEAdvertisedDeviceCallbacks
{
  void onResult(BLEAdvertisedDevice advertisedDevice)
  {
    if (advertisedDevice.haveServiceUUID() &&
        advertisedDevice.isAdvertisingService(hrServiceUUID))
      {
        BLEDevice::getScan()->stop();
        myDevice = new BLEAdvertisedDevice(advertisedDevice);
        doConnect = true;
        Serial.println("-> Pulsgurt in Reichweite gefunden!");
      }
  }
};

// Logik für den Verbindungsaufbau zum Pulsgurt
bool connectToHeartRateSensor()
{
  Serial.println("-> Verbinde mit Pulsgurt...");
  pClient = BLEDevice::createClient();

  if (!pClient->connect(myDevice))
    {
      return false;
    }

  // 1. Herzfrequenz-Dienst abonnieren
  BLERemoteService *pRemoteService = pClient->getService(hrServiceUUID);
  if (pRemoteService != nullptr)
    {
      BLERemoteCharacteristic *pRemoteCharacteristic =
          pRemoteService->getCharacteristic(hrCharUUID);
      if (pRemoteCharacteristic != nullptr &&
          pRemoteCharacteristic->canNotify())
        {
          pRemoteCharacteristic->registerForNotify(hrNotifyCallback);
          rxHrConnected = true;
          Serial.println("-> Puls-Kanal erfolgreich abonniert.");
        }
    }

  // 2. Batterieladezustand auslesen
  BLERemoteService *pBatService = pClient->getService(batServiceUUID);
  if (pBatService != nullptr)
    {
      BLERemoteCharacteristic *pBatCharacteristic =
          pBatService->getCharacteristic(batCharUUID);
      if (pBatCharacteristic != nullptr && pBatCharacteristic->canRead())
        {
          String val = pBatCharacteristic->readValue();
          if (val.length() > 0)
            {
              rxHrBattery = (int32_t)val[0];
              Serial.printf("-> Pulsgurt-Batterie: %lu %%\n", rxHrBattery);
            }
        }
    }

  return rxHrConnected;
}

// Diese Funktion rufen wir in deinem WLAN/Bluetooth-Task auf Core 0 auf!
void handleHeartRateConnection()
{
  if (doConnect)
    {
      if (connectToHeartRateSensor())
        {
          Serial.println("-> Pulsgurt erfolgreich gekoppelt!");
        }
      else
        {
          Serial.println(
              "-> Verbindungsaufbau fehlgeschlagen. Starte neuen Suchlauf...");
          BLEDevice::getScan()->start(5, false);
        }
      doConnect = false;
    }

  // Falls die Verbindung abbricht, automatisch den Status zurücksetzen und neu
  // suchen
  if (pClient != nullptr && !pClient->isConnected() && rxHrConnected)
    {
      rxHrConnected = false;
      rxHeartRate = 0;
      Serial.println("-> Verbindung zum Pulsgurt verloren. Suche erneut...");
      BLEDevice::getScan()->start(5, false);
    }
}

// Wird am Ende deines Bluetooth_init() in init_sys.cpp aufgerufen
void initHeartRateScan()
{
  BLEScan *pBLEScan = BLEDevice::getScan();
  pBLEScan->setAdvertisedDeviceCallbacks(new MyAdvertisedDeviceCallbacks());
  pBLEScan->setInterval(1349);
  pBLEScan->setWindow(449);
  pBLEScan->setActiveScan(true);
  pBLEScan->start(5, false); // Suche für 5 Sekunden
  Serial.println("-> BLE-Suchlauf nach Pulsgurt gestartet...");
}

void ESP_init()
{
  Serial.begin(115200);
  delay(1500); // Wartet auf USB-CDC-Verbindung unter Windows
  Serial.println("=== BOOT START ===");
  
  // 1. GPIO Pins konfigurieren (Mit internen Pull-Ups)
  pinMode(KADENCE_PIN, INPUT_PULLUP);
  pinMode(INKREMENTAL_PIN, INPUT_PULLUP);
  pinMode(REFERENCE_PIN, INPUT_PULLUP);

  // Pins für Gangschaltung und Menü
  pinMode(GEAR_PLUS, INPUT_PULLUP);
  pinMode(GEAR_MINUS, INPUT_PULLUP);
  pinMode(MENU_SWITCH, INPUT_PULLUP);
  pinMode(MENU_EDIT, INPUT_PULLUP);

  // DRV8833 PWM Pins an die Hardware-Kanäle koppeln
  ledcAttach(MOTOR_POS_PIN, PWM_FREQ, PWM_RES_BITS);
  ledcAttach(MOTOR_NEG_PIN, PWM_FREQ, PWM_RES_BITS);

  // 2. Hardware-Interrupts aktivieren
  attachInterrupt(digitalPinToInterrupt(KADENCE_PIN), cadenceISR, RISING);
  attachInterrupt(digitalPinToInterrupt(INKREMENTAL_PIN), encoderISR, RISING);
  attachInterrupt(digitalPinToInterrupt(REFERENCE_PIN), referenceISR, RISING);

  // 3. Systemdaten-Modell initialisieren
  systemData.cadenceRPM = 0;
  systemData.heartRateBPM = 0;
  pulsGurtData.batteryPercent = 100;
  gpioData.pedalPulseDetected = false;
  systemData.currentGear = 4;
  gpioData.targetMotorPosition = 0;
  systemData.controlMode = OpMode::HOMING;
  systemData.speedKmH = 0.0f;
  ftmsData.targetSlope = 0.0f;
  systemData.currentPowerWatt = 0;
  pulsGurtData.hrSensorConnected = false;
  ftmsData.btClientConnected = false;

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

  Serial.println(
      "-> [1] ESP32-Basis & Interrupt-GPIOs erfolgreich konfiguriert.");
}

void WLAN_init()
{
  Serial.println("--- [2] WLAN-Verbindung gestartet ---");
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  // Wir warten im Setup maximal 10 Sekunden auf das WLAN,
  // damit das Ergometer zur Not auch ohne WLAN normal startet.
  uint32_t attempt = 0;
  while (WiFi.status() != WL_CONNECTED && attempt < 20)
    {
      delay(500);
      Serial.print(".");
      attempt++;
    }

  if (WiFi.status() == WL_CONNECTED)
    {
      Serial.println("\n-> WLAN erfolgreich verbunden!");
      Serial.print("-> IP-Adresse: ");
      Serial.println(WiFi.localIP());

      // ==========================================
      // ARDUINO OTA (Over-the-Air) INITIALISIERUNG
      // ==========================================
      ArduinoOTA.setHostname(
          "esp32-ergometer"); // Name, der im VS Code Port-Menü erscheint
      ArduinoOTA.setPassword(
          "ergometer123"); // Optionales Passwort zur Sicherheit beim Flashen

      ArduinoOTA.onStart(
          []() { Serial.println("Start des kabellosen Updates..."); });

      ArduinoOTA.onEnd([]() {
        Serial.println("\nUpdate erfolgreich beendet! ESP32 startet neu...");
      });

      ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
        Serial.printf("Fortschritt: %u%%\r", (progress / (total / 100)));
      });

      ArduinoOTA.onError(
          [](ota_error_t error) { Serial.printf("Fehler [%u]: ", error); });

      ArduinoOTA.begin();
      Serial.println("-> OTA-Funk-Updates sind bereit!");
    }
  else
    {
      Serial.println("\n-> WLAN-Timeout! Starte Ergometer im Offline-Modus.");
    }
}

void Display_init()
{

   // 1. ZUERST Stromversorgung für das Display einschalten!
  pinMode(PIN_POWER_ON, OUTPUT);
  digitalWrite(PIN_POWER_ON, HIGH);
  delay(100); // Kurze Wartezeit, damit der Display-Chip stabil hochfährt

  // 2. Hardware-Reset des ST7789-Chips erzwingen (löst das "halb weiß / halb schwarz"-Problem!)
  pinMode(5, OUTPUT);
  digitalWrite(5, HIGH);
  delay(50);
  digitalWrite(5, LOW);
  delay(50);
  digitalWrite(5, HIGH);
  delay(150);

  // 3. DANN erst das Display initialisieren
  tft.init();
  tft.setRotation(1); // Querformat (1 oder 3)
  tft.setBrightness(255); // Volle Helligkeit über LovyanGFX!
  tft.fillScreen(TFT_RED); // Test: Wird der gesamte Bildschirm KNALLROT?
  tft.setTextColor(TFT_WHITE, TFT_RED);
  tft.setTextSize(2);
  tft.drawString("HALLO ESP32!", 20, 40);

  // 4. Hintergrundbeleuchtung einschalten
  //pinMode(PIN_LCD_BL, OUTPUT);
  //digitalWrite(PIN_LCD_BL, HIGH);

  // Gitter des neuen displayData-Structs beim Start leeren
  for (uint32_t r = 0; r < MATRIX_ROWS; r++)
    {
      for (uint32_t c = 0; c < MATRIX_COLS; c++)
        {
          strcpy(displayData.displayLabels[r][c], "");
          displayData.displayValues[r][c] = 0;
          strcpy(displayData.displayMatrix[r][c], "");
        }
    }
  Serial.println("-> [2] Display initialisiert.");
}

class MyServerCallbacks : public BLEServerCallbacks
{
  void onConnect(BLEServer *pServer) { rxBtConnected = true; }

  void onDisconnect(BLEServer *pServer)
  {
    rxBtConnected = false;
    rxControlMode = 0; // Bei Verbindungsabbruch zurück in den manuellen Modus
    pServer->startAdvertising();
  }
};

class ControlPointCallbacks : public BLECharacteristicCallbacks
{
  void onWrite(BLECharacteristic *pCharacteristic)
  {
    String value = pCharacteristic->getValue();
    if (value.length() > 0)
      {
        uint8_t opcode = value[0];

        // Opcode 0x00: Request Control (Kinomap fordert die Kontrolle an)
        if (opcode == 0x00)
          {
            uint8_t response[] = {0x80, 0x00, 0x01};
            pControlPointCharacteristic->setValue(response, 3);
            pControlPointCharacteristic->indicate();
          }

        // Opcode 0x05: Set Target Power (ERG-Modus / Wattvorgabe)
        else if (opcode == 0x05 && value.length() >= 3)
          {
            rxTargetPower =
                (uint32_t)((uint8_t)value[1] | ((uint8_t)value[2] << 8));
            rxControlMode = 2; // Modus auf Watt-Steuerung setzen

            uint8_t response[] = {0x80, 0x05, 0x01};
            pControlPointCharacteristic->setValue(response, 3);
            pControlPointCharacteristic->indicate();
          }

        // Opcode 0x11: Set Simulation Parameters (Slope / Steuerungsvorgabe)
        else if (opcode == 0x11 && value.length() >= 7)
          {
            // FTMS-Standard: Slope wird als vorzeichenbehafteter int16
            // übertragen (Auflösung 0.1 %)
            int16_t rawSlope =
                (int16_t)((uint8_t)value[3] | ((uint8_t)value[4] << 8));

            // Umrechnung in echte physikalische float-Prozente (z.B. -15 ->
            // -1.5f)
            rxTargetSlope = (float)rawSlope / 10.0f;
            rxControlMode = 1; // Modus auf Strecken-Simulation setzen

            uint8_t response[] = {0x80, 0x11, 0x01};
            pControlPointCharacteristic->setValue(response, 3);
            pControlPointCharacteristic->indicate();
          }
      }
  }
};

void Bluetooth_init()
{
  BLEDevice::init("DIY-Smartbike");
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());

  BLEService *pService = pServer->createService(ftmsServiceUUID);

  pControlPointCharacteristic = pService->createCharacteristic(
      ftmsControlPointUUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_INDICATE);
  pControlPointCharacteristic->setCallbacks(new ControlPointCallbacks());
  pBikeDataCharacteristic = pService->createCharacteristic(
      ftmsBikeDataUUID, BLECharacteristic::PROPERTY_NOTIFY);

  pService->start();

  BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(ftmsServiceUUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMinPreferred(0x12);
  pServer->startAdvertising();

  initHeartRateScan();

  Serial.println("-> Bluetooth FTMS aktiv auf Core 0.");
}

void handleWlanOTA()
{
  if (WiFi.status() == WL_CONNECTED)
    {
      ArduinoOTA.handle();
    }
}