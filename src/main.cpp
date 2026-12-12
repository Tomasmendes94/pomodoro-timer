// Analog Pomodoro timer: first playable version.
// Everything works with whatever is wired so far: the buzzer, knob and needle
// don't depend on each other. See pomodoro.md for the hardware notes.

#include <Arduino.h>
#include <Preferences.h>
#include <driver/gpio.h>
#include <esp_sleep.h>

#include "bootlog.h"
#include "knob.h"
#include "needle.h"
#include "pins.h"
#include "sound.h"

// --- Settings worth playing with -----------------------------------------------
constexpr int DIAL_MINUTES = 60;  // the full needle sweep stands for this many minutes
constexpr int DEFAULT_WORK_MINUTES = 25;
constexpr int SHORT_BREAK_MINUTES = 5;
constexpr int LONG_BREAK_MINUTES = 15;
constexpr int ROUNDS_BEFORE_LONG_BREAK = 4;

constexpr uint32_t IDLE_SLEEP_MS = 3 * 60 * 1000UL;     // untouched while setting -> deep sleep
constexpr uint32_t PAUSE_SLEEP_MS = 30 * 60 * 1000UL;   // paused this long -> deep sleep
constexpr uint32_t PAUSE_REMINDER_MS = 2 * 60 * 1000UL;
constexpr uint32_t ALARM_REPEAT_MS = 3000;
constexpr uint32_t ALARM_GIVE_UP_MS = 60 * 1000UL;
constexpr uint32_t BATTERY_SHOW_MS = 3000;
constexpr uint32_t BATTERY_CHECK_MS = 30 * 1000UL;

constexpr float BATTERY_EMPTY_V = 3.30f;  // needle at 0 on the battery gauge; sleep below this
constexpr float BATTERY_FULL_V = 4.20f;   // needle at the far end
constexpr float BATTERY_WARN_V = 3.50f;   // warning beeps when starting a timer
// Below this there is no usable cell (switch off, no cell, or a dead one),
// so the board must be running on USB: no battery warnings or sleeping then.
constexpr float BATTERY_ABSENT_V = 2.50f;
constexpr float BATTERY_DIVIDER_RATIO = 2.0f;

// --- Sounds ----------------------------------------------------------------------
namespace tune {
using sound::Note;
const Note STARTUP[] = {{1047, 90}, {1319, 90}, {1568, 140}};
const Note WAKE[] = {{1319, 60}, {1568, 90}};
const Note TICK[] = {{2700, 4}};
const Note LIMIT[] = {{400, 60}};
const Note START[] = {{1568, 70}, {0, 40}, {2093, 130}};
const Note PAUSE[] = {{2093, 70}, {0, 40}, {1568, 130}};
const Note REMINDER[] = {{1568, 40}};
const Note CANCEL[] = {{1568, 80}, {1175, 80}, {784, 160}};
const Note GAUGE[] = {{2093, 40}, {0, 40}, {2093, 40}};
const Note WORK_DONE[] = {{2700, 150}, {0, 100}, {2700, 150}, {0, 100}, {2700, 150}};
const Note BREAK_DONE[] = {{1568, 200}, {2093, 200}, {2637, 350}};
const Note LOW_BATTERY[] = {{600, 150}, {0, 100}, {500, 150}, {0, 100}, {400, 300}};
const Note SLEEP[] = {{1568, 80}, {1047, 160}};
const Note ONE_BEEP[] = {{2093, 120}};
const Note TWO_BEEPS[] = {{2093, 120}, {0, 80}, {2093, 120}};
const Note CONFIRM[] = {{2637, 60}, {0, 40}, {2637, 60}, {0, 40}, {2637, 60}};
}  // namespace tune

// --- State -------------------------------------------------------------------------
// RTC memory survives deep sleep (but not a power-off), so the timer remembers
// its settings and where the needle was parked.
RTC_DATA_ATTR bool parked = false;
RTC_DATA_ATTR int parkedPhase = 0;
RTC_DATA_ATTR int workMinutes = DEFAULT_WORK_MINUTES;
RTC_DATA_ATTR int setMinutes = DEFAULT_WORK_MINUTES;
RTC_DATA_ATTR bool onBreak = false;
RTC_DATA_ATTR int roundsDone = 0;

enum class Mode { Setting, Running, Paused, Alarm, ShowBattery };
Mode mode = Mode::Setting;

Preferences settings;
bool reverseKnob = false;

uint32_t lastInputMs = 0;
uint32_t modeSinceMs = 0;
uint32_t endMs = 0;            // when the running timer reaches zero
int32_t pausedRemainingMs = 0;
uint32_t lastAlarmMs = 0;
uint32_t lastReminderMs = 0;
uint32_t lastBatteryCheckMs = 0;
int lowBatteryCount = 0;

// --- Helpers -----------------------------------------------------------------------
const char *modeName(Mode m) {
  switch (m) {
    case Mode::Setting:     return "setting";
    case Mode::Running:     return "running";
    case Mode::Paused:      return "paused";
    case Mode::Alarm:       return "alarm";
    case Mode::ShowBattery: return "battery gauge";
  }
  return "?";
}

void setMode(Mode m) {
  mode = m;
  modeSinceMs = millis();
  Serial.printf("[%lu s] %s (%s, %d min)\n", millis() / 1000, modeName(m), onBreak ? "break" : "work", setMinutes);
}

int stepsForMs(int64_t ms) {
  return (int)(ms * needle::RANGE_STEPS / (DIAL_MINUTES * 60000LL));
}

float readBatteryVolts() {
  // Average several readings; single analog readings are noisy.
  uint32_t sumMv = 0;
  for (int i = 0; i < 16; i++) {
    sumMv += analogReadMilliVolts(BATTERY_ADC_PIN);
  }
  return (sumMv / 16.0f) * BATTERY_DIVIDER_RATIO / 1000.0f;
}

int batterySteps(float volts) {
  float fraction = (volts - BATTERY_EMPTY_V) / (BATTERY_FULL_V - BATTERY_EMPTY_V);
  return (int)(constrain(fraction, 0.0f, 1.0f) * needle::RANGE_STEPS);
}

void waitForNeedle() {
  while (!needle::atTarget()) {
    needle::update();
    sound::update();
  }
}

void serviceAll() {
  knob::update();
  needle::update();
  sound::update();
  bootlog::update();
}

const int HELD_PINS[] = {MOTOR_PIN_1, MOTOR_PIN_2, MOTOR_PIN_3, MOTOR_PIN_4, BUZZER_PIN};

void goToSleep() {
  Serial.println("going to deep sleep; press the knob to wake");
  sound::play(tune::SLEEP);
  needle::moveTo(0);
  waitForNeedle();
  sound::waitUntilDone();
  needle::release();
  sound::off();
  parked = true;
  parkedPhase = needle::phase();

  // Keep the motor and buzzer pins LOW while asleep, so nothing hums or buzzes.
  for (int pin : HELD_PINS) gpio_hold_en((gpio_num_t)pin);
  gpio_deep_sleep_hold_en();

  while (knob::rawPressed()) delay(10);  // a held button would wake us straight away
  esp_sleep_enable_ext0_wakeup((gpio_num_t)ENCODER_BUTTON_PIN, 0);
  Serial.flush();
  esp_deep_sleep_start();
}

// Hold the knob pressed while switching on: release after one beep to toggle
// quiet mode, or keep holding until two beeps to flip the knob's direction.
void bootSettings() {
  if (!knob::rawPressed()) return;
  uint32_t start = millis();
  int level = 0;
  while (knob::rawPressed()) {
    uint32_t held = millis() - start;
    if (level == 0 && held > 1500) { level = 1; sound::play(tune::ONE_BEEP); }
    if (level == 1 && held > 4000) { level = 2; sound::play(tune::TWO_BEEPS); }
    if (held > 9000) return;  // stuck or not wired: change nothing
    sound::update();
    delay(1);
  }
  if (level == 1) {
    bool quiet = !settings.getBool("quiet", false);
    settings.putBool("quiet", quiet);
    sound::setQuiet(quiet);
    Serial.printf("quiet mode: %s\n", quiet ? "on" : "off");
  } else if (level == 2) {
    reverseKnob = !reverseKnob;
    settings.putBool("reverse", reverseKnob);
    Serial.printf("knob direction reversed: %s\n", reverseKnob ? "yes" : "no");
  }
  if (level > 0) {
    sound::play(tune::CONFIRM);
    sound::waitUntilDone();
    delay(300);
  }
}

void startTimer() {
  endMs = millis() + setMinutes * 60000UL;
  float volts = readBatteryVolts();
  if (volts >= BATTERY_ABSENT_V && volts < BATTERY_WARN_V) sound::play(tune::LOW_BATTERY);
  else sound::play(tune::START);
  setMode(Mode::Running);
}

void cancelTimer() {
  onBreak = false;
  setMinutes = workMinutes;
  sound::play(tune::CANCEL);
  setMode(Mode::Setting);
}

void finishPhase() {
  if (!onBreak) {
    roundsDone++;
    bootlog::countPomodoro();
    onBreak = true;
    setMinutes = roundsDone % ROUNDS_BEFORE_LONG_BREAK == 0 ? LONG_BREAK_MINUTES : SHORT_BREAK_MINUTES;
  } else {
    onBreak = false;
    setMinutes = workMinutes;
  }
  lastAlarmMs = 0;
  needle::moveTo(0);
  setMode(Mode::Alarm);
}

// Turning the knob while a timer runs or is paused adds or removes minutes.
int32_t adjustMs(int32_t remainingMs, int turns) {
  int32_t adjusted = remainingMs + turns * 60000L;
  int32_t clamped = constrain(adjusted, 1000L, DIAL_MINUTES * 60000L);
  if (clamped == adjusted) sound::play(tune::TICK);
  else sound::play(tune::LIMIT);
  return clamped;
}

void checkBattery(uint32_t now) {
  if (now - lastBatteryCheckMs < BATTERY_CHECK_MS) return;
  lastBatteryCheckMs = now;
  float volts = readBatteryVolts();
  // Three low readings in a row, so one noisy reading can't trigger it.
  bool low = volts >= BATTERY_ABSENT_V && volts < BATTERY_EMPTY_V;
  lowBatteryCount = low ? lowBatteryCount + 1 : 0;
  if (lowBatteryCount >= 3 && mode != Mode::Running) {
    Serial.printf("battery empty (%.2f V)\n", volts);
    sound::play(tune::LOW_BATTERY);
    sound::waitUntilDone();
    goToSleep();
  }
}

// --- Arduino entry points ------------------------------------------------------------
void setup() {
  for (int pin : HELD_PINS) gpio_hold_dis((gpio_num_t)pin);
  gpio_deep_sleep_hold_dis();

  // The modem stays completely off: its power gate (GPIO 12) is left alone,
  // and its "power button" line is held released.
  pinMode(MODEM_PWRKEY_PIN, OUTPUT);
  digitalWrite(MODEM_PWRKEY_PIN, LOW);

  setCpuFrequencyMhz(80);  // plenty for a timer, and saves battery
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("pomodoro timer starting");
  bootlog::begin();
  bootlog::print();

  settings.begin("settings");
  reverseKnob = settings.getBool("reverse", false);
  sound::begin();
  sound::setQuiet(settings.getBool("quiet", false));
  knob::begin();
  needle::begin();

  bool woke = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
  if (woke && parked) {
    needle::restore(0, parkedPhase);
    sound::play(tune::WAKE);
  } else {
    // Full self-test: beep, home the needle, sweep the whole dial and back,
    // then show the battery level for a moment.
    bootSettings();
    sound::play(tune::STARTUP);
    sound::waitUntilDone();
    needle::home();
    needle::moveTo(needle::RANGE_STEPS);
    waitForNeedle();
    needle::moveTo(0);
    waitForNeedle();
    float volts = readBatteryVolts();
    Serial.printf("battery: %.2f V\n", volts);
    needle::moveTo(batterySteps(volts));
    waitForNeedle();
    delay(1500);
  }
  parked = false;
  lastInputMs = lastBatteryCheckMs = millis();
  setMode(Mode::Setting);
}

void loop() {
  serviceAll();
  uint32_t now = millis();

  int turns = knob::takeTurns();
  if (reverseKnob) turns = -turns;
  knob::Event event = knob::takeEvent();
  if (turns != 0 || event != knob::Event::None) lastInputMs = now;

  switch (mode) {
    case Mode::Setting: {
      if (turns != 0) {
        int before = setMinutes;
        setMinutes = constrain(setMinutes + turns, 1, DIAL_MINUTES);
        if (!onBreak) workMinutes = setMinutes;
        if (setMinutes == before) sound::play(tune::LIMIT);
        else sound::play(tune::TICK);
      }
      needle::moveTo(stepsForMs(setMinutes * 60000LL));
      if (event == knob::Event::Press) {
        startTimer();
      } else if (event == knob::Event::LongPress) {
        sound::play(tune::GAUGE);
        setMode(Mode::ShowBattery);
      } else if (now - lastInputMs > IDLE_SLEEP_MS) {
        goToSleep();
      }
      break;
    }

    case Mode::ShowBattery:
      needle::moveTo(batterySteps(readBatteryVolts()));
      if (turns != 0 || event != knob::Event::None || now - modeSinceMs > BATTERY_SHOW_MS) {
        setMode(Mode::Setting);
      }
      break;

    case Mode::Running: {
      int32_t remaining = (int32_t)(endMs - now);
      if (turns != 0) {
        remaining = adjustMs(remaining, turns);
        endMs = now + remaining;
      }
      needle::moveTo(stepsForMs(max(remaining, (int32_t)0)));
      if (remaining <= 0) {
        finishPhase();
      } else if (event == knob::Event::Press) {
        pausedRemainingMs = remaining;
        lastReminderMs = now;
        sound::play(tune::PAUSE);
        setMode(Mode::Paused);
      } else if (event == knob::Event::LongPress) {
        cancelTimer();
      }
      break;
    }

    case Mode::Paused:
      if (turns != 0) pausedRemainingMs = adjustMs(pausedRemainingMs, turns);
      needle::moveTo(stepsForMs(pausedRemainingMs));
      if (event == knob::Event::Press) {
        endMs = now + pausedRemainingMs;
        sound::play(tune::START);
        setMode(Mode::Running);
      } else if (event == knob::Event::LongPress) {
        cancelTimer();
      } else if (now - modeSinceMs > PAUSE_SLEEP_MS) {
        setMinutes = max(1, (int)((pausedRemainingMs + 59999) / 60000));  // resume from here after waking
        goToSleep();
      } else if (now - lastReminderMs > PAUSE_REMINDER_MS) {
        lastReminderMs = now;
        sound::play(tune::REMINDER);
      }
      break;

    case Mode::Alarm:
      if (turns != 0 || event != knob::Event::None || now - modeSinceMs > ALARM_GIVE_UP_MS) {
        // Hint for what comes next: one beep = a break, two beeps = work.
        if (onBreak) sound::play(tune::ONE_BEEP);
        else sound::play(tune::TWO_BEEPS);
        lastInputMs = now;
        setMode(Mode::Setting);
      } else if (lastAlarmMs == 0 || now - lastAlarmMs > ALARM_REPEAT_MS) {
        lastAlarmMs = now;
        if (onBreak) sound::play(tune::WORK_DONE);
        else sound::play(tune::BREAK_DONE);
      }
      break;
  }

  checkBattery(now);
  delay(1);
}
