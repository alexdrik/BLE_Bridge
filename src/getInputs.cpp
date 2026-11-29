#include "config.h"
#include "modules.h"
#include "system_data.h"
#include <Arduino.h>

// ==============================================================================
void getWebInputs()
{
  webData.simActive = webSimActive;
  webData.targetSlope = webSimSlope;
}

// ==============================================================================
void getPulsInputs()
{
  // Da Core 0 den Puls-Filter live und synchron bei jedem BLE-Empfang
  // berechnet, kopieren wir die Daten hier nur noch threadsicher für Core 1.
  pulsGurtData.hrSensorConnected = rxHrConnected;
  pulsGurtData.batteryPercent = rxHrBattery;
  pulsGurtData.heartRateBPM = rxHeartRate;

  // Wenn getrennt, fallen wir auf 90 zurück
  if (!pulsGurtData.hrSensorConnected)
    {
      pulsGurtData.heartRateBPM = 90;
      pulsGurtData.heartRateAverage = 90;
    }
  systemData.heartRateBPM = pulsGurtData.heartRateBPM;
}

// ==============================================================================
// Volatile ISR-Zähler bleiben lokal für die Core-to-Core-Unterbrechungen
volatile int32_t isrEncoderCount = 0;
volatile uint32_t isrLastCadenceTime = 0;
volatile uint32_t isrCadenceDeltaUs = 0;
volatile bool isrPedalDetected = false;

// Interrupt-Routine für den Kurbelsensor (Trittfrequenz)
void IRAM_ATTR cadenceISR()
{
  uint32_t now = micros();
  // Entprellung: Ein Trittfrequenz-Signal kann physikalisch nicht schneller als
  // alle 150ms kommen (ca. 400 RPM)
  if (now - isrLastCadenceTime > (DEBOUNCE_DELAY * 1000))
    {
      isrCadenceDeltaUs = now - isrLastCadenceTime;
      isrLastCadenceTime = now;
      isrPedalDetected = true;
    }
}

// ==============================================================================
// Interrupt-Routine für den Inkrementalgeber (Schritt-Zähler Stellmotor)
volatile uint32_t isrLastEncoderTime = 0;
volatile uint32_t isrEncoderPowerOnTime = 0;
volatile bool isrEncoderPowered = false;

// ==============================================================================
// Interrupt-Routine für den Inkrementalgeber (Schritt-Zähler Stellmotor)
void IRAM_ATTR encoderISR()
{
  uint32_t now = micros();

  // 1. Encoder-Versorgung (GPIO 13) muss eingeschaltet sein (Low-aktiv: LOW = EIN)
  if (digitalRead(SUPPLY_ENCODER_PIN) == HIGH)
    {
      return; // Versorgung ist AUS -> Störflanken ignorieren
    }

  // 2. Erste 10 ms nach dem Einschalten der Versorgung ignorieren (Einschalt-Flanke)
  if (now - isrEncoderPowerOnTime < 10000)
    {
      return;
    }

  // 3. Normale Entprellung (8 ms)
  if (now - isrLastEncoderTime < 8000)
    {
      return;
    }
  isrLastEncoderTime = now;

  // 4. Referenzschalter (GPIO 12) prüfen (Low-aktiv: LOW = Referenz erreicht -> Position = 0)
  if (digitalRead(REFERENCE_PIN) == LOW)
    {
      isrEncoderCount = 0;
      return;
    }

  // 5. Zählrichtung live am Pin auslesen (MOTOR_DRIVE_NEG_PIN LOW = rückwärts)
  if (digitalRead(MOTOR_DRIVE_NEG_PIN) == LOW)
    {
      isrEncoderCount = isrEncoderCount - 1;
    }
  else
    {
      isrEncoderCount = isrEncoderCount + 1;
    }
}

// ==============================================================================
// Interrupt-Routine für den Referenz-Endschalter (Nullpunkt Stellmotor bei FALLING -> LOW)
void IRAM_ATTR referenceISR()
{
  // Nur nullen, wenn die Encoder-Versorgung (GPIO 13) eingeschaltet (LOW) ist
  if (digitalRead(SUPPLY_ENCODER_PIN) == LOW)
    {
      isrEncoderCount = 0;
    }
}

// ==============================================================================
void getGPIOInputs()
{
  uint32_t nowMs = millis();
  uint32_t nowMicros = micros();

  // --- 1. PHYSALISCHE LIVE-ZUSTÄNDE DER HARDWARE EINLESEN ---
  // Reed-Sensor, Inkrementalgeber und Endschalter direkt von den Pins abfragen
// --- 1. PHYSIKALISCHE LIVE-ZUSTÄNDE DER HARDWARE EINLESEN ---
  gpioData.motorDriveNegActive = (digitalRead(MOTOR_DRIVE_NEG_PIN) == LOW);
  gpioData.cadenceRawPulse = (digitalRead(KADENCE_PIN) == LOW);
  gpioData.encoderRawPulse = (digitalRead(INKREMENTAL_PIN) == LOW);

  // Beide Pins sind Low-aktiv (LOW = true / EIN, HIGH = false / AUS)
  bool currentEncoderPowered = (digitalRead(SUPPLY_ENCODER_PIN) == LOW);
  if (currentEncoderPowered && !isrEncoderPowered)
    {
      isrEncoderPowerOnTime = nowMicros; // Einschalt-Zeitpunkt merken
    }
  isrEncoderPowered = currentEncoderPowered;
  gpioData.reserve13Active = currentEncoderPowered;

  // Referenzschalter (GPIO 12) nur als aktiv werten, wenn Encoder-Versorgung (GPIO 13) an ist
  bool refSwitchActive = currentEncoderPowered && (digitalRead(REFERENCE_PIN) == LOW);
  gpioData.referenceSwitchPressed = refSwitchActive;

  if (refSwitchActive)
    {
      isrEncoderCount = 0;
    }
    
  // --- 2. KADENZ BERECHNEN ---
  if (nowMicros - isrLastCadenceTime > 3000000)
    {
      systemData.cadenceRPM = 0;
    }
  else if (isrCadenceDeltaUs > 0)
    {
      systemData.cadenceRPM = 60000000 / isrCadenceDeltaUs;
    }

  // Pedal-Impuls-Flanke aus der ISR an den Kern übergeben
  gpioData.pedalPulseDetected = isrPedalDetected;
  isrPedalDetected = false;

  // --- 3. GANGSCHALTUNG (Prellfrei) ---
  bool plusBtnPressed = (digitalRead(GEAR_PLUS) == LOW);
  bool minusBtnPressed = (digitalRead(GEAR_MINUS) == LOW);

  if (nowMs - gpioData.lastGearChangeTime > DEBOUNCE_DELAY)
    {
      if (plusBtnPressed)
        {
          if (systemData.currentGear < GEAR_COUNT)
            {
              systemData.currentGear++;
              Serial.printf("-> Hochschalten! Neuer Gang: %lu\n",
                            systemData.currentGear);
              gpioData.lastGearChangeTime = nowMs;
            }
        }
      else if (minusBtnPressed)
        {
          if (systemData.currentGear > 1)
            {
              systemData.currentGear--;
              Serial.printf("-> Runterschalten! Neuer Gang: %lu\n",
                            systemData.currentGear);
              gpioData.lastGearChangeTime = nowMs;
            }
        }
    }

  // --- 4. IST-MOTORPOSITION SPEICHERN ---
  gpioData.actualMotorPosition = (int32_t)isrEncoderCount;
}
