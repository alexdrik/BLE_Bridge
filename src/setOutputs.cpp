#include "config.h"
#include "modules.h"
#include "system_data.h"
#include <Arduino.h>

// Hilfsfunktion: Setzt die PWM-Geschwindigkeit mit einer linearen 100ms-Rampe
void driveMotorPWM(bool forward, bool stopRequest)
{
  return;
}

void driveMotorPWM2(bool forward, bool stopRequest)
{
  uint32_t elapsed = millis() - gpioData.motorStateStartTime;
  uint32_t duty = 0;

  if (stopRequest)
    {
      if (gpioData.currentMotorState != MotorState::DECEL &&
          gpioData.currentMotorState != MotorState::STOPPED)
        {
          gpioData.currentMotorState = MotorState::DECEL;
          gpioData.motorStateStartTime = millis();
          elapsed = 0;
        }

      if (gpioData.currentMotorState == MotorState::DECEL)
        {
          if (elapsed < 100)
            {
              duty = 255 - (elapsed * 255 / 100); // Bremse von 100% auf 0%
            }
          else
            {
              duty = 0;
              gpioData.currentMotorState = MotorState::STOPPED;
            }
        }
    }
  else
    {
      gpioData.activeDirectionPos = forward;

      if (gpioData.currentMotorState == MotorState::STOPPED)
        {
          gpioData.currentMotorState = MotorState::ACCEL;
          gpioData.motorStateStartTime = millis();
          elapsed = 0;
        }

      if (gpioData.currentMotorState == MotorState::ACCEL)
        {
          if (elapsed < 100)
            {
              duty =
                  (elapsed * 255 / 100); // Sanft beschleunigen von 0% auf 100%
            }
          else
            {
              duty = 255;
              gpioData.currentMotorState = MotorState::RUNNING;
            }
        }
      else if (gpioData.currentMotorState == MotorState::RUNNING)
        {
          duty = 255; // Volle Kraft
        }
    }

  // PWM-Signale an die DRV8833-Kanäle senden
  if (gpioData.activeDirectionPos)
    {
      ledcWriteChannel(CH_MOTOR_NEG, 0);
      ledcWriteChannel(CH_MOTOR_POS, duty);
    }
  else
    {
      ledcWriteChannel(CH_MOTOR_POS, 0);
      ledcWriteChannel(CH_MOTOR_NEG, duty);
    }
}

// Die verfeinerte, präzise Motor-Ablaufsteuerung
static int32_t backlashTargetPos = 0;

void setGPIOOutputs()
{
  int32_t actualPos = gpioData.actualMotorPosition;
  int32_t finalTarget = gpioData.targetMotorPosition;

  // Absicherung des Zielbereichs
  if (finalTarget < MOTOR_ABSPOS[0])
    finalTarget = MOTOR_ABSPOS[0];
  if (finalTarget > MOTOR_ABSPOS[MOTOR_POS_COUNT - 1])
    finalTarget = MOTOR_ABSPOS[MOTOR_POS_COUNT - 1];

  
  // Im LISTEN-Modus übernimmt das ET6-Display -> ESP-Ausgänge abschalten!
  if (systemData.controlMode == OpMode::LISTEN)
    {
      ledcWrite(MOTOR_POS_PIN, 0);
      ledcWrite(MOTOR_NEG_PIN, 0);
      gpioData.motorPosOutputActive = false;
      gpioData.motorNegOutputActive = false;
      gpioData.currentMotorState = MotorState::STOPPED;
      return;
    }

  // --- FALL 1: Referenzfahrt (Homing) ---
  if (systemData.controlMode == OpMode::HOMING)
    {
      if (gpioData.referenceSwitchPressed == false)
        {
          driveMotorPWM(false, false); // Sanft rückwärts suchen
        }
      else
        {
          driveMotorPWM(false, true); // Sanft abbremsen
          if (gpioData.currentMotorState == MotorState::STOPPED)
            {
              systemData.controlMode = OpMode::MANUAL;
              systemData.currentGear = 4;
              Serial.println("-> Homing erfolgreich abgeschlossen!");
            }
        }
      return;
    }

  // --- FALL 2: Regulärer Betrieb (Zustandsmaschine) ---

  // Zustand A: Getriebespiel-Korrektur läuft aktiv im Hintergrund
  if (gpioData.currentMotorState == MotorState::BACKLASH)
    {
      if (actualPos > backlashTargetPos)
        {
          driveMotorPWM(false, false); // Fahre aktiv weiter rückwärts
        }
      else
        {
          driveMotorPWM(false,
                        true); // Ziel-Überlauf erreicht -> sanft abbremsen

          if (gpioData.currentMotorState == MotorState::STOPPED)
            {
              // Rückwärts-Überlauf beendet!
              // Jetzt schalten wir den Zustand wieder frei, damit der Motor
              // regulär und spielfrei von hinten (in positive Richtung)
              // anfahren kann.
              Serial.println("[MOTOR] Rückwärts-Überlauf beendet. Fahre jetzt "
                             "spielfrei vorwärts an.");
            }
        }
      return;
    }

  // Zustand B: Berechne den aktuellen Positionsfehler
  int32_t positionError = finalTarget - actualPos;

  if (positionError > 0)
    {
      // Vorwärtsfahrt (schwerer): Direkt und ohne Umwege anfahren
      driveMotorPWM(true, false);
    }
  else if (positionError < 0)
    {
      // Rückwärtsfahrt (leichter): Getriebespiel-Kompensation einleiten!
      // Berechne die temporäre Überlauf-Position (Sollwert minus 32 Schritte)
      backlashTargetPos = finalTarget - (int32_t)MOTOR_NEG_RELPOS;
      if (backlashTargetPos < 0)
        backlashTargetPos = 0;

      // Wir wechseln aktiv in den BACKLASH-Zustand und bremsen die aktuelle
      // Bewegung ab
      gpioData.currentMotorState = MotorState::BACKLASH;
      driveMotorPWM(false, true);
      Serial.printf("[MOTOR] Getriebespiel-Zustand aktiv! Fahre überlaufend "
                    "zurück auf: %lu\n",
                    backlashTargetPos);
    }
  else
    {
      // Zielpunkt exakt und spielfrei erreicht -> Sanft abbremsen und
      // Haltestrom halten
      driveMotorPWM(true, true);
    }
}