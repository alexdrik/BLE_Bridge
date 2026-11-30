#ifndef CONFIG_H
#define CONFIG_H

#include <cstdint>

/*
lila Ader           -> +11.5V Spannungsversorgung
dunkelblaue Ader    -> Motor negativ (GPIO 2 über DRV8833 Out1)
gruene Ader          -> Motor positiv (GPIO 1 über DRV8833 Out2)
gelbe Ader          -> Inkrementalgeber (GPIO 10)
orange Ader         -> Spannungsversorgung Inkrementalgeber (GPIO 13)
rote Ader           -> Referenzzschalter Inkrementalgeber (GPIO12)
braune Ader         -> Ground Spannungsversorgung
schwarze Ader       -> Reed-Schalter für Kadenzmessung (GPIO11)
*/

// GPIO Pins left
#define MOTOR_POS_PIN 1    // (ADC1 CH0) Output-Pin fuer Motorrichtung positiv
#define MOTOR_NEG_PIN 2    // (ADC1 CH1) Output-Pin fuer Motorrichtung negativ
#define MOTOR_DRIVE_NEG_PIN 3// (ADC1 CH2) Input-Pin: Motor faehrt negativ (ET6/DRV)
#define INKREMENTAL_PIN 10 // (SPI2 D)   Input-Pin fuer Inkrementalgeber-Messung
#define KADENCE_PIN 11     // (SPI2 CS)  Input-Pin fuer Kadenz-Messung
#define REFERENCE_PIN 12       // (SPI2 CLK) Input-Pin fuer Inkrementalgeber-Referenz
#define SUPPLY_ENCODER_PIN 13  // (SPI2 Q)   Input/Output-Pin: Versorgung Inkrementalgeber

// GPIO Pins right
#define PIN_UART_TX 43    // (UART2 Tx)
#define PIN_UART_RX 44    // (UART2 Rx)
#define RESERVE_PIN_18 18 // (UART1 Rx)
#define RESERVE_PIN_17 17 // (UART1 Tx)
#define GEAR_MINUS 21     //            Input-Pin fuer leichteren Gang
#define GEAR_PLUS 16      //            Input-Pin fuer schwereren Gang

// GPIO Pins Onboard Buttons
#define MENU_SWITCH 0 // (Button)   Input-Pin fuer Menü-Umschaltung
#define MENU_EDIT 14  // (Button)   Input-Pin fuer Menü-Bedienung

// T-Display-S3 Onboard-Display Konfiguration
#define PIN_POWER_ON 15 // (Display)  Schaltet die Stromversorgung des Displays ein
#define PIN_LCD_BL 38 // Hintergrundbeleuchtung (Backlight)

// System-Konstanten
#define DEBOUNCE_DELAY 150 // Entprellzeit in ms

// Physikalische Konstanten für die Fahrrad-Simulation
const float GRAVITY_G = 9.81f; // Erdbeschleunigung in m/s^2
const float CR_ROLL_RESIST = 0.007f; // Rollwiderstandsbeiwert (guter Rennradreifen)
// 0.004 guter Rennradreifen auf Teer
// 0.005 Gravelbike auf gutem Teer 
// 0.007 Gravelbike auf Nebenstraßen
// 0.011 Gravelbike auf festem Schotter
// 0.018 Gravelbike auf losem Schotter
const float CW_AERO = 0.26f; // Luftwiderstandsbeiwert * Stirnfläche (Aero-Faktor)
// 0.508 Hollandrad
// 0.337 Mountainbike
// 0.245 Gravelbike / Oberlenker
// 0.233 Rennrad / Bremsgriffe
// 0.196 Rennrad / Unterlenker
// 0.147 Rennrad Zeitfahren

// Gesamtgewicht von Fahrer und Fahrrad (in kg für die Leistungsberechnung am Berg)
const float TOTAL_SYSTEM_WEIGHT_KG = 120.0f; // z.B. 105kg Fahrer + 15kg Ergometer
const int32_t CARDIO_TARGET_HR = 130; // Soll-Puls: 130 bpm

// Radumfang-Konfiguration (in Millimetern für die präzise Berechnung)
const float WHEEL_CIRCUMFERENCE_MM = 2200.0f;

// Gangschaltung Übersetzungen (z.B. 3 x 9 Gänge)
const int32_t GEAR_COUNT = 13;
const float GEAR_RATIOS[GEAR_COUNT] = {
    0.99f, // Gang 1 - 1:
    1.33f, // Gang 1 - 2:
    1.68f, // Gang 1 - 3:
    2.06f, // Gang 1 - 4:
    2.44f, // Gang 2 - 3:
    3.00f, // Gang 2 - 4:
    3.47f, // Gang 2 - 5:
    3.88f, // Gang 2 - 6:
    4.39f, // Gang 2 - 7:
    5.09f, // Gang 3 - 5;
    5.77f, // Gang 3 - 6:
    6.66f, // Gang 3 - 7:
    7.21f  // Gang 3 - 8:
};

// Motorpositionen (z.B. 24 Stufen)
const int32_t MOTOR_POS_COUNT = 24;
const int32_t MOTOR_NEG_RELPOS = 32;
const int32_t MOTOR_ABSPOS[MOTOR_POS_COUNT] = {
    //  inkr   Gang  680-inkr    diff  Formel      diff
    0,   //     1    - 680                  0
    140, //     2    - 540      -140      147       -147
    234, //     3    - 446       -94      233        -86
    284, //     4    - 396       -50      294        -61
    344, //     5    - 336       -60      341        -47
    374, //     6    - 306       -30      379        -38
    410, //     7    - 270       -36      412        -33
    440, //     8    - 240       -30      440        -28
    468, //     9    - 212       -28      465        -25
    488, //    10    - 192       -20      488        -23
    510, //    11    - 170       -22      508        -20
    528, //    12    - 152       -18      526        -18
    546, //    13    - 134       -18      543        -17
    558, //    14    - 122       -12      559        -16
    572, //    15    - 108       -14      574        -15
    586, //    16    -  94       -14      587        -13
    604, //    17    -  76       -18      600        -13
    614, //    18    -  66       -10      612        -12
    624, //    19    -  56       -10      624        -12
    634, //    20    -  46       -10      634        -10
    644, //    21    -  36       -10      645        -11
    654, //    22    -  26       -10      655        -10
    664, //    23    -  16       -10      664         -9
    680  //    24    -   0       -16      673         -9
};
// Inkremente = 211.8 * logf(Gang);
// Drehmoment = 0.644 * Gang +2.22;
// Ergometer-Leistung = Gang * (Kadenz^1.7) / 82

// Kinomap sendet Steigung s, 
//                Rollwiderstandswert cr
//                Luftwiderstandsbeiwert cw
//                relative Windgeschwindigkeit vw
// Systemgewicht m ist bekannt
// Istgeschwindigkeit v_act wird vom vorherigen Schritt übernommen

/*
void updateKinomapSimulation(
    float dt,              // Zeitschritt [s] (z. B. 0.1f)
    float s,               // Steigung von Kinomap [%]
    float cr,              // Rollwiderstandswert von Kinomap (oder Gravel-Default)
    float cw,              // Luftwiderstandsfaktor (cw * A * rho * 0.5) [kg/m]
    float vw,              // Windgeschwindigkeit von Kinomap [m/s]
    float m,               // Systemgewicht (Fahrer + Rad) [kg]
    float kadenz,          // Aktuelle Kadenz [U/min]
    float gangUebersetzung,// Aktuelle Übersetzung i (z. B. Kettenblatt / Ritzel)
    float radUmfang,       // Radumfang [m] (z. B. 2.10f)
    float &v_act,          // [In/Out] Aktuelle Fahrradgeschwindigkeit [m/s]
    float &weg_m,          // [In/Out] Zurückgelegte Strecke [m]
    float &zielInkremente, // [Out] Berechnete Ziel-Inkremente für Stellmotor
    float &pe_Watt         // [Out] Aktuelle Tretleistung [W] für Kinomap
    )

    {
    const float g = 9.81f;
    static float letzteGesendeteInkremente = -999.0f;

    // 1. Fahrwiderstandskräfte berechnen [N]
    float Fg = m * g * s * 0.01f;                    // Hangabtriebskraft
    float Fr = m * g * cr;                           // Rollwiderstandskraft
    float v_rel = v_act + vw;                        // Relative Windgeschwindigkeit
    float Fa = cw * v_rel * fabsf(v_rel);            // Luftwiderstandskraft

    float Fges = Fg + Fr + Fa;

    // 2. Kurbelmoment Mk aus Gesamtwiderstand berechnen [Nm]
    // (Bergab mindestens 0 Nm, da Ergometer nicht aktiv anschiebt)
    float Fmotor = (Fges > 0.0f) ? Fges : 0.0f;
    float radRadius = radUmfang / (2.0f * M_PI);
    float Mk = (Fmotor * radRadius) / gangUebersetzung;

    // 3. Ziel-Inkremente aus Kurbelmoment berechnen (mit Schutz gegen logf <= 0)
    float logArg = 1.553f * (Mk - 2.22f);
    if (logArg < 1.0f) logArg = 1.0f; // logf(1.0) = 0 Inkremente (Minimum)
    berechneteInkremente = 211.8f * logf(logArg);
    int zielStufe = getCenteredLevelFromIncrements(berechneteInkremente, STUFEN_POSITIONEN); // fürs externe schalten

    // 4. Freilauf-Prüfung: Tritt der Fahrer schneller als das Rad rollt?
    float v_h = (kadenz / 60.0f) * gangUebersetzung * radUmfang; // [m/s]

    if (v_h >= v_act && kadenz > 15.0f)
    {
        // Fahrer treibt an -> Ergometer-Leistung Pe aus aktuellen Inkrementen & Kadenz
        pe_Watt = expf(istInkremente / 211.8f) * powf(kadenz, 1.7f) / 82.0f;

        // Hysterese-Check: Nur bei Abweichung > 20 Inkremente neues Ziel übertragen
        if (fabsf(berechneteInkremente - letzteGesendeteInkremente) > 20.0f)
        {
            zielInkremente = berechneteInkremente;
            letzteGesendeteInkremente = berechneteInkremente;
        }
    }
    else
    {
        // Freilauf (v_h < v_act oder Tretpause) -> Rad rollt aus, Motor bleibt stehen!
        pe_Watt = 0.0f;
    }

    // 5. Beschleunigung & neue Geschwindigkeit / Strecke berechnen
    float v_safe = fmaxf(v_act, fmaxf(v_h, 0.5f)); // Verhindert Division durch 0 im Stand
    float a = ((pe_Watt / v_safe) - Fges) / m;

    v_act += a * dt;
    if (v_act < 0.0f) v_act = 0.0f;

    weg_m += v_act * dt;
}

// ==============================================================================
// Berechnet die ET6-Stufe (1..24) direkt aus den Inkremententabelle – mittig gerundet
// ==============================================================================
int getCenteredLevelFromIncrements(float zielInkremente, const int stufenPos[], int numLevels = 24)
{
    for (int i = 0; i < numLevels - 1; i++)
    {
        float midpoint = ((float)stufenPos[i] + (float)stufenPos[i + 1]) * 0.5f;
        if (zielInkremente < midpoint)
        {
            return i + 1; // Stufe 1 bis 23
        }
    }
    return numLevels; // Stufe 24
}

*/

// PWM-Einstellungen für das DRV8833 (20kHz Frequenz, 8-Bit Auflösung -> 0 bis 255)

const int32_t PWM_FREQ = 20000;
const int8_t PWM_RES_BITS = 8;
const int8_t CH_MOTOR_POS = 0; // PWM Kanal 0
const int8_t CH_MOTOR_NEG = 1; // PWM Kanal 1

const uint32_t REGULATOR_INTERVAL_MS = 10000; // Regel-Intervall: 10 Sekunden (10000 ms)
#endif

/*
Pegel ↓ / Drehzahl → 	
    20 	30 	 40 	 50	     60 	 70 	 80 	 90 	100 	110 	120
1 	 6 	11 	 17 	 25	     35 	 45 	 56 	 66 	 78 	 90 	 99
2 	 8 	13 	 22 	 32	     45 	 58 	 72 	 85 	102 	118 	130
3 	 9 	16 	 27 	 40	     55 	 73 	 88 	106 	126 	145 	163
4 	10 	19 	 32 	 48	     65 	 85 	104 	123 	149 	172 	192
5 	11 	22 	 37 	 55	     75 	 98 	120 	144 	172 	197 	220
6 	12 	25 	 40 	 62	     85 	111 	137 	161 	194 	221 	248
7 	13 	28 	 46 	 70	     95 	124 	153 	182 	216 	249 	277
8 	15 	31 	 51 	 77	    105 	137 	169 	203 	238 	273 	305
9 	16 	33 	 56 	 84	    115 	150 	185 	225 	260 	299 	337
10 	17 	36 	 60 	 91	    125 	163 	201 	245 	282 	324 	364
11 	18 	39 	 65 	 98	    135 	176 	217 	265 	304 	348 	388
12 	19 	42 	 70 	105 	145 	189 	233 	284 	327 	373 	416
13 	21 	45 	 75 	112 	155 	203 	249 	303 	350 	398 	445
14 	22 	48 	 80 	119 	165 	217 	265 	322 	373 	424 	472
15 	24 	51 	 85 	126 	175 	230 	282 	341 	397 	450 	500
16 	25 	54 	 90 	134 	185 	244 	299 	360 	420 	475 	528
17 	26 	56 	 95 	142 	195 	258 	314 	379 	442 	500 	556
18 	27 	59 	100 	149 	205 	271 	330 	398 	465 	524 	584
19 	28 	62 	105 	156 	215 	284 	346 	416 	488 	548 	612
20 	29 	65 	110 	163 	225 	297 	362 	435 	511 	572 	640
21 	31 	68 	115 	170 	235 	310 	378 	454 	533 	595 	668
22 	33 	71 	120 	177 	245 	324 	394 	473 	556 	620 	696
23 	35 	74 	125 	185 	255 	335 	410 	492 	579 	646 	724
24 	36 	77 	131 	193 	265 	346 	426 	512 	604 	672 	752
*/

