#pragma once

// A diary in flash (survives resets and power loss): why each boot happened,
// how long it ran, and how many pomodoros were finished. Printed over serial
// at every boot, so after running on battery we can plug in and look back.
namespace bootlog {

void begin();
void update();  // call often; saves the uptime now and then
void print();
void countPomodoro();

}  // namespace bootlog
