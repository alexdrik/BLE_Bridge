#include "config.h"
#include "modules.h"
#include "system_data.h"
#include <Arduino.h>

void calcCtrlMode()
{
  uint32_t nowMs = millis();

  // Solange Homing aktiv ist, Modus nicht überschreiben
    if (systemData.controlMode == OpMode::LISTEN ||
        systemData.controlMode == OpMode::HOMING)
    {
      return;
    }
    
  // --- FALL A: Web-Strecken-Simulation (Handy) ist aktiv ---
  if (webData.simActive)
    {
      systemData.controlMode = OpMode::SIMU;
    }

  // --- FALL B: Pulsgurt ist gekoppelt -> Puls-Training ---
  else if (pulsGurtData.hrSensorConnected)
    {
      systemData.controlMode = OpMode::PULS;

      // Regelungsentscheidung exakt alle 10 Sekunden ausführen
      if (nowMs - pulsGurtData.lastRegulatorTime >= REGULATOR_INTERVAL_MS)
        {
          pulsGurtData.lastRegulatorTime = nowMs;

          // Wir nutzen direkt das stabil gefilterte Signal aus dem Input-Modul!
          int32_t stableHR = pulsGurtData.heartRateAverage;

          if (stableHR > 0)
            {
              // Puls zu niedrig ➔ Gang hochschalten für mehr Last
              if (stableHR <= (CARDIO_TARGET_HR - 10))
                {
                  if (systemData.currentGear < GEAR_COUNT)
                    {
                      systemData.currentGear++;
                      WEB_LOG("[CARDIO] Puls stabil niedrig (%lu bpm). "
                                    "Schalte HOCH -> Gang %lu\n",
                                    stableHR, systemData.currentGear);
                    }
                }
              // Puls zu hoch ➔ Gang runterschalten für weniger Last
              else if (stableHR >= (CARDIO_TARGET_HR + 10))
                {
                  if (systemData.currentGear > 1)
                    {
                      systemData.currentGear--;
                      WEB_LOG("[CARDIO] Puls stabil hoch (%lu bpm). "
                                    "Schalte RUNTER -> Gang %lu\n",
                                    stableHR, systemData.currentGear);
                    }
                }
            }
        }
    }
  // --- FALL C: Manueller Betrieb (Keine Sensoren) ---
  else
    {
      systemData.controlMode = OpMode::MANUAL;
    }
}

// ==============================================================================
// 2. PHYSIKALISCHE GANG- & BREMSMOMENTENBERECHNUNG (calcGear)
// ==============================================================================
void calcGear()
{
  // Exaktes Zeitintervall dt seit dem letzten Aufruf bestimmen
  static uint32_t lastCalcUs = 0;
  uint32_t nowUs = micros();
  float dt = (lastCalcUs == 0) ? 0.01f : (float)(nowUs - lastCalcUs) / 1000000.0f;
  lastCalcUs = nowUs;
  if (dt <= 0.0f || dt > 0.5f)
    {
      dt = 0.01f;
    }

  if (systemData.currentGear < 1)
    systemData.currentGear = 1;
  if (systemData.currentGear > GEAR_COUNT)
    systemData.currentGear = GEAR_COUNT;

  float activeRatio = GEAR_RATIOS[systemData.currentGear - 1];
  float wheelCircumferenceMeters = WHEEL_CIRCUMFERENCE_MM / 1000.0f;

  // Web-Vorgaben absichern
  float mass = (webData.systemWeightKg > 10.0f) ? webData.systemWeightKg : TOTAL_SYSTEM_WEIGHT_KG;
  float cr = webData.crRollResist;
  float cw = webData.cwAero;
  float vw = webData.windSpeedMs;
  float slopeDecimal = webData.targetSlope / 100.0f;
  float angleRad = atanf(slopeDecimal);

  // 1. Fahrergeschwindigkeit v_h aus Kadenz & Gangübersetzung (in m/s)
  float cadenceHz = (float)systemData.cadenceRPM / 60.0f;
  float v_h = cadenceHz * activeRatio * wheelCircumferenceMeters;

  // 2. Ist-Inkremente direkt aus der am ET6 eingestellten Stufe (1..24) holen
  int32_t et6Level = constrain(webData.manualInkremente, 1, MOTOR_POS_COUNT);
  float effInkremente = (float)MOTOR_ABSPOS[et6Level - 1];

  // 3. Vom Fahrer erbrachte Ergometer-Leistung Pe (W)
  float pe_raw = 0.0f;
  if (systemData.cadenceRPM > 0)
    {
      pe_raw = expf(effInkremente / 211.8f) * powf((float)systemData.cadenceRPM, 1.7f) / 78.1f;
    }
  systemData.currentPowerWatt = (uint32_t)roundf(pe_raw);

  // 4. Fahrwiderstandskräfte (Hangabtrieb, Rollwiderstand, Luftwiderstand)
  float v_act = systemData.speedMs;
  float F_g = mass * GRAVITY_G * sinf(angleRad);
  float F_r = (v_act > 0.01f || v_h > 0.01f) ? (mass * GRAVITY_G * cr * cosf(angleRad)) : 0.0f;

  float v_rel = vw + v_act;
  float F_a = cw * v_rel * fabsf(v_rel); // Vorzeichenrichtig bei starkem Rückenwind

  float F_ges = F_g + F_r + F_a;
  systemData.totalForceN = F_ges;

  // 5. Antrieb & Freilauf: Solange getreten wird (Kadenz > 0), treibt Pe das Rad an
  float Pe_drive = (systemData.cadenceRPM > 0) ? pe_raw : 0.0f;

  // Antriebskraft am Hinterrad (bei sehr kleiner Geschwindigkeit Anfahrmoment begrenzen)
  float v_eff = (v_act > 0.5f) ? v_act : 0.5f;
  float F_drive = (Pe_drive > 0.0f) ? (Pe_drive / v_eff) : 0.0f;

  float accel = (F_drive - F_ges) / mass;
  v_act = v_act + accel * dt;

  // Kein Rückwärtsrollen im Stand simulieren
  if (v_act < 0.0f)
    {
      v_act = 0.0f;
    }

  systemData.speedMs = v_act;
  systemData.speedKmH = v_act * 3.6f;

  // 6. Strecke aufaddieren
  if (gpioData.pedalPulseDetected)
    {
      float mmThisRotation = activeRatio * WHEEL_CIRCUMFERENCE_MM;
      systemData.distanceMillimeters += (uint32_t)roundf(mmThisRotation);
    }

  // 7. Erforderliches Kurbelmoment Mk und Soll-Leistung berechnen
  float F_ges_positive = (F_ges > 0.0f) ? F_ges : 0.0f;
  float wheelRadius = wheelCircumferenceMeters / (2.0f * PI);
  float Mk = (F_ges_positive * wheelRadius) / activeRatio;

  systemData.targetTorqueNm = Mk;
  systemData.targetPowerWatt = (uint32_t)roundf(F_ges_positive * v_act);
}

// ==============================================================================
// 3. MOTORPOSITIONIERUNGS-BERECHNUNG (calcMotorPos)
// ==============================================================================
void calcMotorPos()
{
  // Aus config.h: Inkremente = 211.8 * logf(1.553 * (Mk - 2.22))
  float term = 1.553f * (systemData.targetTorqueNm - 2.22f);
  int32_t targetSteps = 0;

  if (term > 1.0f)
    {
      targetSteps = (int32_t)roundf(211.8f * logf(term));
    }

  if (targetSteps < 0)
    targetSteps = 0;
  if (targetSteps > MOTOR_ABSPOS[MOTOR_POS_COUNT - 1])
    targetSteps = MOTOR_ABSPOS[MOTOR_POS_COUNT - 1];

  gpioData.targetMotorPosition = (uint32_t)targetSteps;

  // Passende Schwerestufe (1 bis 24) aus MOTOR_ABSPOS heraussuchen
  uint32_t bestLevel = 1;
  int32_t minDiff = abs(targetSteps - MOTOR_ABSPOS[0]);

  for (int32_t i = 1; i < MOTOR_POS_COUNT; i++)
    {
      int32_t diff = abs(targetSteps - MOTOR_ABSPOS[i]);
      if (diff < minDiff)
        {
          minDiff = diff;
          bestLevel = i + 1;
        }
    }

  systemData.recommendedLevel = bestLevel;
}