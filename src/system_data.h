#ifndef SYSTEM_DATA_H
#define SYSTEM_DATA_H

#include <Arduino.h>

const uint32_t MATRIX_ROWS = 21;
const uint32_t MATRIX_COLS = 5;
const uint32_t COL_CHAR_LIMIT = 10;
const int32_t HR_BUFFER_SIZE = 10;

// Die sprechenden Betriebsmodi des Smartbikes
enum class OpMode : int32_t {
  LISTEN = 0, // Mithör-Modus: GPIO 1 & 2 aus, ET6-Display regelt Motor
  HOMING = 1, // Referenzfahrt nach dem Start
  MANUAL = 2, // Manueller Modus über Gangschaltung
  PULS = 3,   // Puls-Training (Cardio-Modus)
  SIMU = 4    // Interaktive Strecken-Simulation (Webseite / Handy)
};

// Zustände für die sanfte 100ms-Motor-Rampe
enum class MotorState : int32_t {
  STOPPED = 0,
  ACCEL = 1,
  RUNNING = 2,
  DECEL = 3,
  BACKLASH = 4
};

// ==============================================================================
// 1. SCHNITTSTELLE: Web-Simulation / Handy-Steuerung
// ==============================================================================
struct WebSimData
{
  bool simActive;    // Strecken-Simulation auf Webseite aktiv
  float targetSlope; // Soll-Steigung von der Webseite in %
};

// ==============================================================================
// 2. SCHNITTSTELLE: BLE Pulsgurt (Heart Rate Monitor)
// ==============================================================================
struct PulsGurtData
{
  bool hrSensorConnected;    // Verbindung zum Gurt aktiv
  uint32_t heartRateBPM;     // Aktueller Live-Puls (Rohwert)
  uint32_t heartRateAverage; // Gefilterter Puls über 10 Sekunden
  uint32_t batteryPercent;   // Batterieladung in %

  uint32_t hrBuffer[HR_BUFFER_SIZE];
  uint32_t bufferIndex;
  uint32_t hrSum;
  uint32_t lastRegulatorTime;
};

// ==============================================================================
// 3. SCHNITTSTELLE: Physische GPIOs (Hardware-Inputs & -Outputs)
// ==============================================================================
struct GPIOHardwareData
{
  // Live-Zustände der Outputs
  bool motorPosOutputActive; // Zustand von GPIO 1 (PWM > 0)
  bool motorNegOutputActive; // Zustand von GPIO 2 (PWM > 0)
  
  // Live-Zustände der physikalischen Pins (Wichtig für Diagnose und Logik)
  bool motorDriveNegActive;    // Zustand von GPIO 3 (Motor fährt negativ)
  bool cadenceRawPulse;        // Momentaner Zustand von GPIO 10 (Reed-Sensor)
  bool encoderRawPulse;        // Momentaner Zustand von GPIO 11 (Motor-Inkrementalgeber)
  bool referenceSwitchPressed; // Momentaner Zustand von GPIO 12 (Referenzschalter, entprellt/aktiviert)
  bool reserve13Active;        // Momentaner Zustand von GPIO 13

  // Latching-Speicher für GPIO 13 ("jemals Ein / jemals Aus")
  bool reserve13EverOn;
  bool reserve13EverOff;
  
  bool pedalPulseDetected; // Signalisiert, dass ein Kurbel-Umdrehungs-Impuls erkannt wurde (ISR-Trigger)
  int32_t actualMotorPosition; // Aktuell gezählte Schrittzahl des Inkrementalgebers (Ist-Wert)
  uint32_t targetMotorPosition; // Anzufahrende Ziel-Schrittzahl des Stellmotors (Soll-Wert)
  uint32_t lastGearChangeTime;

  MotorState currentMotorState;
  uint32_t motorStateStartTime;
  bool activeDirectionPos;

  // bool plusBtnPressed;
  // bool minusBtnPressed;
};

// ==============================================================================
// 4. KERN: Berechnete Ergometer-Fahrdaten (Fahrphysik & Status)
// ==============================================================================
struct ErgometerData
{
  OpMode controlMode;   // Aktiver Steuerungsmodus (Homing, Manual, Puls, Simu)
  uint32_t currentGear; // Aktueller virtueller Gang (1 bis 13)
  float speedKmH;       // Berechnete virtuelle Geschwindigkeit in km/h
  float targetTorqueNm; // Berechnetes Soll-Bremsmoment in Nm
  uint32_t currentPowerWatt;    // Ist- Leistung in Watt
  uint32_t targetPowerWatt;     // Soll- Leistung in Watt
  uint32_t distanceMillimeters; // Gesamtstrecke in Millimetern

  int32_t cadenceRPM;
  int32_t heartRateBPM;

  // uint32_t lastPulsRegulatorTime = 0;
};

// ==============================================================================
// INLINE-DEFINITIONEN (Echte Definitionen direkt im Header!)
// ==============================================================================
inline WebSimData webData;
inline PulsGurtData pulsGurtData;
inline GPIOHardwareData gpioData;
inline ErgometerData systemData;

#endif
