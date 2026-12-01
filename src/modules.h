#ifndef MODULES_H
#define MODULES_H

#define WEB_LOG(...) webLog(__VA_ARGS__)

#include "system_data.h"
#include <stdint.h>

void WebDashboard_init();
void handleWebDashboard();
void simulateMotorHardware();

// ==============================================================================
// Web-Simulations-Variablen (Core 0 -> Core 1)
inline volatile bool webSimActive = false;
inline volatile int32_t webSimCadence = 85;
inline volatile float webSimSlope = 0.0f;
inline volatile float webSimCr = 0.007f;
inline volatile float webSimCw = 0.26f;
inline volatile float webSimWind = 0.0f;
inline volatile float webSimWeight = 120.0f;
inline volatile int32_t webSimInkremente = 7;
inline volatile uint32_t webSimRefTriggerUntil = 0;

// ==============================================================================
// Pulsgurt-Variablen (Core 0 -> Core 1)
inline volatile int32_t rxHeartRate = 0;
inline volatile int32_t rxHrBattery = 100;
inline volatile bool rxHrConnected = false;

// ==============================================================================
// HARDWARE-INTERRUPTS (ISRs)
extern void cadenceISR();
//extern void encoderISR();
extern void referenceISR();

// ==============================================================================
// Haupt-Steuerungsschleife
void main_prg();

// 1. Initialisierung
void ESP_init();
void WLAN_init();
void handleWlanOTA();
void Bluetooth_init();
//void Display_init();

// 2. Inputs
void getWebInputs();
void getPulsInputs();
void getGPIOInputs();

// 3. Processing
void calcCtrlMode();
void calcGear();
void calcMotorPos();

// 4. Outputs
void setGPIOOutputs();

// 5. Diagnose & Display
void webLog(const char *format, ...);
//void showDiagOnboardDisplay();
//void showDisplayDiag();

#endif
