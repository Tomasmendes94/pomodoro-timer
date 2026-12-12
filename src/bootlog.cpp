#include "bootlog.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>

namespace {

constexpr int HISTORY_SIZE = 12;
// Flash wears out with writes, so the uptime is saved only twice a minute.
constexpr uint32_t SAVE_EVERY_MS = 30000;

struct Session {
  uint32_t boot;     // boot number, counts up forever
  uint32_t seconds;  // how long this session ran (last saved value)
  uint8_t reason;    // esp_reset_reason_t: why this session started
};

Session history[HISTORY_SIZE];
Preferences prefs;
uint32_t lastSaveMs = 0;

const char *reasonName(uint8_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:   return "power on, or reset via the EN pin";
    case ESP_RST_EXT:       return "external reset";
    case ESP_RST_SW:        return "software restart";
    case ESP_RST_PANIC:     return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       return "watchdog";
    case ESP_RST_DEEPSLEEP: return "wake from deep sleep";
    case ESP_RST_BROWNOUT:  return "brownout (supply voltage dipped)";
    default:                return "unknown";
  }
}

void save() {
  history[HISTORY_SIZE - 1].seconds = millis() / 1000;
  prefs.putBytes("history", history, sizeof(history));
  lastSaveMs = millis();
}

}  // namespace

void bootlog::begin() {
  prefs.begin("bootlog");
  if (prefs.getBytes("history", history, sizeof(history)) != sizeof(history)) {
    memset(history, 0, sizeof(history));
  }
  uint32_t boot = prefs.getUInt("boots", 0) + 1;
  prefs.putUInt("boots", boot);

  // Drop the oldest entry and append this session at the end.
  memmove(history, history + 1, sizeof(Session) * (HISTORY_SIZE - 1));
  history[HISTORY_SIZE - 1] = {boot, 0, (uint8_t)esp_reset_reason()};
  save();
}

void bootlog::update() {
  if (millis() - lastSaveMs >= SAVE_EVERY_MS) save();
}

void bootlog::print() {
  Serial.printf("pomodoros finished so far: %lu\n", prefs.getUInt("pomodoros", 0));
  Serial.println("boot history (oldest first):");
  for (const Session &s : history) {
    if (s.boot == 0) continue;
    Serial.printf("  boot #%lu: ran %lu s, started by: %s\n", s.boot, s.seconds, reasonName(s.reason));
  }
}

void bootlog::countPomodoro() {
  prefs.putUInt("pomodoros", prefs.getUInt("pomodoros", 0) + 1);
}
