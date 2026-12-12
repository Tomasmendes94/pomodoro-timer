#pragma once

// Pin plan for the LilyGO T-A7670E R2. See pomodoro.md for why each pin was
// chosen and which pins the board itself already uses.

// --- Board ------------------------------------------------------------------
constexpr int BATTERY_ADC_PIN = 35;   // 18650 voltage through a 2:1 divider
constexpr int POWER_ON_PIN = 12;      // modem power gate: leave LOW
constexpr int MODEM_PWRKEY_PIN = 4;   // modem "power button": keep LOW

// --- Needle: X27.168 stepper motor (header PX 5-8) ---------------------------
constexpr int MOTOR_PIN_1 = 22;
constexpr int MOTOR_PIN_2 = 21;
constexpr int MOTOR_PIN_3 = 23;
constexpr int MOTOR_PIN_4 = 19;

// --- Buzzer: through 1 kΩ to the BC337 transistor (header PX 9) ---------------
constexpr int BUZZER_PIN = 18;

// --- Knob: EC11 rotary encoder ------------------------------------------------
constexpr int ENCODER_A_PIN = 32;       // PY 14, internal pull-up
constexpr int ENCODER_B_PIN = 13;       // PY 3, internal pull-up (no SD card!)
constexpr int ENCODER_BUTTON_PIN = 39;  // PX 11, input-only: needs an external pull-up to 3.3 V
