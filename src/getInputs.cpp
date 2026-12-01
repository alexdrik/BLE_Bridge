#include "config.h"
#include "modules.h"
#include "system_data.h"
#include <Arduino.h>

// ==============================================================================
void getWebInputs()
{
  webData.simActive = webSimActive;
  webData.targetSlope = webSimSlope;
  webData.crRollResist = webSimCr;
  webData.cwAero = webSimCw;
  webData.windSpeedMs = webSimWind;
  webData.systemWeightKg = webSimWeight;
  webData.manualInkremente = webSimInkremente;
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
  if (now - isrLastCadenceTime > (DEBOUNCE_DELAY * 1000))
    {
      isrCadenceDeltaUs = now - isrLastCadenceTime;
      isrLastCadenceTime = now;
      isrPedalDetected = true;
    }
}

// ==============================================================================
// Interrupt-Routine für den Inkrementalgeber (Schritt-Zähler Stellmotor)
volatile bool isrEncoderPowered = false;

// ==============================================================================
// SICHERER ISR-EVENT-LOGGER
// ==============================================================================
struct IsrEvent {
  uint32_t timeUs;
  uint8_t type;
  int32_t posAfter;
  bool dirNeg;
  bool refState;
};

#define ISR_LOG_SIZE 64
volatile IsrEvent isrLog[ISR_LOG_SIZE];
volatile uint32_t isrLogWrite = 0;
uint32_t isrLogRead = 0;

void IRAM_ATTR recordIsrEvent(uint32_t tUs, uint8_t type, int32_t pos, bool dirNeg, bool refSt)
{
  if (isrLogWrite - isrLogRead >= ISR_LOG_SIZE) return;

  uint32_t idx = isrLogWrite % ISR_LOG_SIZE;
  isrLog[idx].timeUs = tUs;
  isrLog[idx].type = type;
  isrLog[idx].posAfter = pos;
  isrLog[idx].dirNeg = dirNeg;
  isrLog[idx].refState = refSt;
  isrLogWrite = isrLogWrite + 1;
}

// ==============================================================================
// Interrupt-Routine für den Referenz-Endschalter (GPIO 12)
volatile uint32_t isrLastRefTime = 0;
volatile uint32_t isrRefVisualUntilMs = 0;

void IRAM_ATTR referenceISR()
{
  uint32_t now = micros();
  // 10 ms Entprellung gegen mechanisches Schalterprellen
  if (now - isrLastRefTime < 10000)
    {
      return;
    }
  isrLastRefTime = now;

   bool isHigh = (digitalRead(REFERENCE_PIN) == HIGH);

  if (isHigh)
    {
      // Steigende Flanke (0 -> 1): Referenzpunkt erreicht -> Position auf 0 setzen!
      isrEncoderCount = 0;
      isrRefVisualUntilMs = millis() + 1500;
    }

  // Jeden Pegelwechsel (0->1 und 1->0) ins Web-Log eintragen
  recordIsrEvent(now, 2, isrEncoderCount, (digitalRead(MOTOR_DRIVE_NEG_PIN) == LOW), isHigh);
}

// ==============================================================================
void getGPIOInputs()
{
  uint32_t nowMs = millis();
  uint32_t nowMicros = micros();

  // --- 1. PHYSIKALISCHE LIVE-ZUSTÄNDE DER HARDWARE EINLESEN ---
  gpioData.motorDriveNegActive = (digitalRead(MOTOR_DRIVE_NEG_PIN) == LOW);
  gpioData.cadenceRawPulse = (digitalRead(KADENCE_PIN) == LOW);
  gpioData.encoderRawPulse = (digitalRead(INKREMENTAL_PIN) == LOW);

  // GPIO 13: Encoder-Versorgung (Low-aktiv: LOW = EIN, HIGH = AUS)
  bool currentEncoderPowered = (digitalRead(SUPPLY_ENCODER_PIN) == LOW);
  gpioData.supplyInkrementalActive = currentEncoderPowered;

  // GPIO 12: Referenzschalter (Active-HIGH: HIGH = am Referenzpunkt)
  gpioData.referenceSwitchPressed = (digitalRead(REFERENCE_PIN) == HIGH);

  // --- RICHTUNG MIT 250ms NACHLAUF-SPEICHER BESTIMMEN ---
  static bool lastDirWasNeg = false;
  static uint32_t lastNegActiveMs = 0;

  if (systemData.controlMode == OpMode::LISTEN)
    {
      if (gpioData.motorDriveNegActive)
        {
          lastDirWasNeg = true;
          lastNegActiveMs = nowMs;
        }
      else if (nowMs - lastNegActiveMs > 250) // 250 ms Nachlaufzeit für Getriebe & RC-Flanke
        {
          lastDirWasNeg = false;
        }
    }
  else
    {
      lastDirWasNeg = !gpioData.activeDirectionPos;
    }

  // --- ZYKLISCHE ABFRAGE INKREMENTALGEBER (2ms-Takt, 6ms Entprellung + Referenz-Nullung) ---
  static uint8_t stableEncoderState = 1; // Ruhepegel ist 3.3V (HIGH = 1)
  static uint8_t debounceCounter = 0;
  static uint32_t lastStepUs = 0;
  static bool prevRefPressed = false;
  uint8_t rawEncoderState = (digitalRead(INKREMENTAL_PIN) == HIGH) ? 1 : 0;

  if (currentEncoderPowered)
    {
      if (rawEncoderState != stableEncoderState)
        {
          debounceCounter++;
          // Erst nach 3 gleichen Samples (= 6 ms stabil) als echten Pegelwechsel akzeptieren
          if (debounceCounter >= 2)
            {
              uint8_t prevState = stableEncoderState;
              stableEncoderState = rawEncoderState;
              debounceCounter = 0;

              // Steigende Flanke (0 -> 1) auswerten
              if (prevState == 0 && stableEncoderState == 1)
                {
                  if (lastDirWasNeg)
                    {
                      isrEncoderCount = isrEncoderCount - 1;
                    }
                  else
                    {
                      isrEncoderCount = isrEncoderCount + 1;
                    }

                  uint32_t dtUs = (lastStepUs == 0) ? 0 : (nowMicros - lastStepUs);
                  lastStepUs = nowMicros;
                  WEB_LOG("ENC (2ms) | dt=%5lu us | Dir:%s | Pos:%4ld | Ref:%d",
                          dtUs, lastDirWasNeg ? "NEG" : "POS",
                          (long)isrEncoderCount, gpioData.referenceSwitchPressed ? 1 : 0);
                }
            }
        }
      else
        {
          debounceCounter = 0;
        }
    }
  else
    {
      stableEncoderState = 1;
      debounceCounter = 0;
    }

  // --- REFERENZSCHALTER (GPIO 12): Bei Flanke auf HIGH (0 -> 1) auf 0 synchronisieren ---
  if (gpioData.referenceSwitchPressed && !prevRefPressed)
    {
      WEB_LOG("REF (2ms) -> HIGH | Nullung von %ld auf 0!", (long)isrEncoderCount);
      isrEncoderCount = 0;
    }
  prevRefPressed = gpioData.referenceSwitchPressed;

  // --- 2. KADENZ BERECHNEN ---
  if (nowMicros - isrLastCadenceTime > 3000000)
    {
      systemData.cadenceRPM = 0;
    }
  else if (isrCadenceDeltaUs > 0)
    {
      systemData.cadenceRPM = 60000000 / isrCadenceDeltaUs;
    }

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
              WEB_LOG("-> Hochschalten! Neuer Gang: %lu", systemData.currentGear);
              gpioData.lastGearChangeTime = nowMs;
            }
        }
      else if (minusBtnPressed)
        {
          if (systemData.currentGear > 1)
            {
              systemData.currentGear--;
              WEB_LOG("-> Runterschalten! Neuer Gang: %lu", systemData.currentGear);
              gpioData.lastGearChangeTime = nowMs;
            }
        }
    }

  // --- 4. IST-MOTORPOSITION SPEICHERN ---
  gpioData.actualMotorPosition = (int32_t)isrEncoderCount;

  // --- 5. VERBLEIBENDE REF-ISR-EVENTS INS WEB-DASHBOARD AUSGEBEN ---
  uint8_t safetyCount = 0;
  while (isrLogRead < isrLogWrite && safetyCount < ISR_LOG_SIZE)
    {
      uint32_t idx = isrLogRead % ISR_LOG_SIZE;
      IsrEvent ev;
      ev.timeUs   = isrLog[idx].timeUs;
      ev.type     = isrLog[idx].type;
      ev.posAfter = isrLog[idx].posAfter;
      ev.dirNeg   = isrLog[idx].dirNeg;
      ev.refState = isrLog[idx].refState;
      isrLogRead++;
      safetyCount++;

      if (ev.type == 2)
        {
          if (ev.refState)
            {
              WEB_LOG("REF (GPIO 12) -> HIGH (1) | Nullung auf 0! (Dir:%s)", ev.dirNeg ? "NEG" : "POS");
            }
          else
            {
              WEB_LOG("REF (GPIO 12) -> LOW (0)  | Pos:%4ld (Dir:%s)", (long)ev.posAfter, ev.dirNeg ? "NEG" : "POS");
            }
        }
    }
}