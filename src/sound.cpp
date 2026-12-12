#include "sound.h"

#include <Arduino.h>

#include "pins.h"

namespace {

constexpr int LEDC_CHANNEL = 0;
constexpr int LEDC_BITS = 8;
// A passive buzzer is loudest at 50% on / 50% off. A short "on" time is
// quieter.
constexpr uint32_t DUTY_NORMAL = 128;
constexpr uint32_t DUTY_QUIET = 12;

uint32_t duty = DUTY_NORMAL;
const sound::Note *melody = nullptr;
size_t length = 0;
size_t noteIndex = 0;
uint32_t noteStartMs = 0;

void startNote(const sound::Note &note) {
  if (note.hz == 0) {
    ledcWrite(LEDC_CHANNEL, 0);
  } else {
    ledcSetup(LEDC_CHANNEL, note.hz, LEDC_BITS);
    ledcWrite(LEDC_CHANNEL, duty);
  }
  noteStartMs = millis();
}

}  // namespace

void sound::begin() {
  ledcSetup(LEDC_CHANNEL, 2000, LEDC_BITS);
  ledcAttachPin(BUZZER_PIN, LEDC_CHANNEL);
  ledcWrite(LEDC_CHANNEL, 0);
}

void sound::setQuiet(bool quiet) {
  duty = quiet ? DUTY_QUIET : DUTY_NORMAL;
}

void sound::play(const Note *notes, size_t count) {
  melody = notes;
  length = count;
  noteIndex = 0;
  if (count > 0) startNote(melody[0]);
}

void sound::update() {
  if (noteIndex >= length) return;
  if (millis() - noteStartMs < melody[noteIndex].ms) return;
  noteIndex++;
  if (noteIndex < length) {
    startNote(melody[noteIndex]);
  } else {
    ledcWrite(LEDC_CHANNEL, 0);
  }
}

bool sound::busy() {
  return noteIndex < length;
}

void sound::waitUntilDone() {
  while (busy()) {
    update();
    delay(1);
  }
}

void sound::off() {
  noteIndex = length = 0;
  ledcWrite(LEDC_CHANNEL, 0);
  ledcDetachPin(BUZZER_PIN);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
}
