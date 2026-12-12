Analog Pomodoro Timer: Firmware Handover

Handover from the "Pomodoro clock" project chat to a Claude Code project for the firmware. Written 2026-10-11. This file can be used as the repo's CLAUDE.md (or kept as docs/HANDOVER.md and referenced from it).

What we're building

A physical Pomodoro timer with an analog face: a needle sweeping over a printed dial. It must never use a digital display. The owner, Tomas, is a software developer (Mendix) who is new to electronics. The enclosure is 3D-printed (Bambu Lab A1 + AMS Lite, PETG). For now the goal is a working prototype, and size doesn't matter yet.

How to work with Tomas
Explain every electronics term or acronym the first time it comes up, in simple words. Assume no electronics background. Software concepts don't need explaining.
One topic per answer. If something else is relevant, say "this touches on X, want me to go there next?" and stop.
He prefers one long, thorough explanation over a dense summary of several things.
Saying an idea is bad is fine, as long as the explanation is clear.
Reply in the language he writes in (so far, English).
Before any physical step (soldering, wiring), he wants the complete picture first: what, why, in what order, and what's still undecided.
Hardware
Part	Details	Role
LilyGO T-A7670E R2 "With GPS"	ESP32 (classic, dual core). It also has an A7670E LTE modem and GPS, both unused	Main board
18650 Li-ion cell	In the board's built-in holder on the back, charged by the board's own charger over USB-C	Power
X27.168	Automotive gauge stepper motor. About 1/3° per full step, roughly 315° range, internal hard stop	Needle
EC11 rotary encoder	Quadrature encoder with detents and a push switch. 15 mm knurled ("plum") shaft	Input: set time, start/pause/reset
Passive buzzer 9042	9 x 4.2 mm, 16 Ω, needs a square wave (tone), not plain DC	Alarm
BC337-40 NPN transistor + 1 kΩ base resistor	Low-side switch for the buzzer, because a 16 Ω load is too much current for a GPIO pin	Buzzer driver
1N4148 diodes	Flyback protection (for the buzzer coil and/or the stepper coils)	Protection

Spare parts left over from an earlier project (availability unconfirmed): a WS2812B 12-LED ring, an MMC5983MA magnetometer, and ADXL345 accelerometers. These aren't part of the design. Only bring them up if Tomas does.

Current state
Toolchain: VS Code + PlatformIO (Core 6.2.0), Arduino framework. The board shows up on this PC as COM5 (CH9102 USB-serial chip, driver already installed). Build and upload work from the CLI (~/.platformio/penv/Scripts/pio.exe) with no button presses (2026-10-11). The very first build failed with a one-off "SCons import failed" error, probably antivirus scanning freshly unpacked files, and simply re-running fixed it.
First test sketch (src/main.cpp): serial "hello" plus a battery-voltage print every 5 s. It runs. Switch test (2026-10-11, USB in, CHARGE LED on): a steady 1.74 V, then 0.28 V after the switch was flipped (0.28 V is the ESP32 ADC's floor, about 0 V). Tomas then found the 18650 had been inserted BACKWARDS, with USB in, for roughly 30+ minutes, so those readings were meaningless. After he re-inserted it the right way round, a clean switch test gave: OFF = 0.28 V (ADC floor), ON = 3.73 V (while charging). The cell, charger and divider survived the reversal, and the battery measurement works end to end. The switch is left ON.
There's no repo yet and no wiring done. The pin assignment is not decided.

Starting platformio.ini:

ini
[env:pomodoro]
platform = espressif32
board = esp32dev
framework = arduino
monitor_speed = 115200
Known facts and things to verify
Battery voltage is on GPIO 35 through a 2:1 divider (analogReadMilliVolts(35) * 2). The schematic confirms the ratio, see below.
Board pinout: the modem, SD slot and board power-control lines use many GPIOs. Check LilyGO's official LilyGO-T-A76XX repo (utilities.h for the T-A7670 / "With GPS" variant) before choosing pins for the motor, encoder and buzzer. Avoid the ESP32 strapping pins (0, 2, 5, 12, 15) and the input-only pins (34–39) for outputs.
Modem and GPS must stay off to save battery. Find out how the board powers them (power-enable / PWRKEY pins in LilyGO's utilities.h) and make sure the firmware leaves them unpowered.
Uploading may need the BOOT button held. Charge-only USB-C cables won't show a port.
From LilyGO's T-A7670X ESP32 quick-start (docs/en/esp32/a7670-esp32/README.MD), verified 2026-10-11:
- Pin defines for LILYGO_T_A7670: PWRKEY 4, POWERON 12, modem RESET 5, DTR 25, TX 26, RX 27, RING 33, SD on 2/13/14/15, battery ADC 35. The docs say to leave GPIO 4 and 5 unconnected on the header.
- Two blue LEDs near the battery switch: CHARGE and CHARGE DONE. Max charge current is 500 mA.
- The battery switch only switches battery power and does nothing while USB is plugged in.
From the schematic T-A7670X-V1.4.pdf (LilyGo-Modem-Series repo, schematic/esp32/), checked 2026-10-11. Tomas's board is marked "R2", so small differences are possible:
- The charger chip is a CN3065. LED4 (100 Ω resistor, bright) = CHRG = charging. LED3 (2 kΩ resistor, dim) = STDBY = full. On the layout they sit stacked next to the solar JST (P1) and the battery switch (SW1): LED3 on the ESP32-module side, LED4 on the modem side.
- Battery divider: R7/R9 = 100 kΩ/100 kΩ (1%), so the 2:1 ratio is confirmed. It measures VV_BAT, which is AFTER the battery switch SW1: with the switch OFF, GPIO 35 won't see the battery. The charger's BAT pin is on V_BAT (the battery side of the switch), so charging works with the switch in either position.
- The two red LEDs (LED1/LED2) near the modem are the modem's status and network lights, not charging lights.
- Known issue for V1.x boards: on battery power, IO12 (POWERON) must be set HIGH after boot or the board resets. LilyGO gives no reason. Check which hardware version Tomas's R2 board is. GPIO 12 is also a strapping pin, so it must not be pulled HIGH externally at boot.
- What IO12 actually switches (schematic V1.4, power page): IO12 and VBUS are diode-OR'd (D21, D20) into an NPN (Q7). Q7 turns on two P-MOSFETs together: Q8, which feeds the modem's supply (net "BAT", the modem's VBAT, not the 18650), and Q11, which feeds the "V3V" rail (SD slot, the modem level shifter U3, the CH9102's VIO, and the UART isolation transistors). So with USB plugged in, both are on regardless of IO12. The ESP32 itself and the header's 3.3V pins are on VDD3V3 (AP2112K regulator U14), which is NOT switched by IO12, so the motor/encoder/buzzer can use the header 3.3V pins.
- A powered modem supply doesn't mean a running modem: the A7670 only boots when PWRKEY is pulsed. IO4 HIGH pulls PWRKEY low through transistor Q1, so firmware drives IO4 LOW. Standby cost with IO12 HIGH is unmeasured.
- Experiment done (src/main.cpp, 2026-10-11): the sketch logs each boot's number, reset reason and run time to NVS (Preferences, namespace "bootlog"). With HOLD_POWER_PIN_HIGH=false (IO12 left LOW), Tomas ran ~3 min on battery and plugged back in. Only 3 boots were counted in total since flashing, and boot #3 was still up at 170 s, so there was no reset loop. RESULT: this R2 board does NOT have the V1.x IO12 issue. Keep IO12 LOW so the modem stays completely unpowered. Keep the boot diary during development: it will catch brownouts once the motor is wired.
- Use a USB-A to USB-C cable. LilyGO says USB-C to USB-C may not power the board. Only 4.2 V Li-ion/LiPo cells (no LiFePO4).
- Upload fallback: hold IO0, tap RST, release IO0, then upload. Remove any SD card before uploading.
Pin plan (ADOPTED 2026-10-11, in code as include/pins.h). Header labels confirmed from a photo of Tomas's R2 board: all 16 PX labels match the V1.4 drawing exactly. On PY, the visible labels (3V3, GND, 33, 34, 35, 25, 26, 27, 4, 2) match, but 32 and 13 are hidden under the 18650 holder. Viewed from the battery side, PX is the LEFT row with USB-C at the bottom. The encoder is a BARE EC11 (no breakout board), so the button on GPIO 39 needs an external pull-up (anything from 1 kΩ to 47 kΩ works; 10 kΩ is typical). Asked whether Tomas has a 10 kΩ, or a spare 1 kΩ, resistor. In the photo the board's edge holes look empty (no header pins soldered), so connecting anything will need soldering or loose header pins.
Build plan (proposed 2026-10-16): Tomas has the two 16-pin male header strips and is fine with soldering. Plan: (1) solder only what doesn't depend on open circuit decisions: both headers, long pins pointing to the FRONT (component side), because the 18650 holder on the back stops the board lying on a breadboard. Remove the battery and unplug USB first, dry-fit first, and keep the iron off the holder's plastic. (2) Short soldered wire leads on the X27.168 and the EC11 (their legs don't suit a breadboard). (3) Everything else (buzzer, BC337, resistors, diodes) on a breadboard, joined to the board with female-to-male jumpers, so it stays changeable. Asked whether he has a breadboard and jumpers. He has no Dupont jumpers yet, only 4-wire cables with tiny JST-style connectors (probably Qwiic / STEMMA QT, left over from the sensor project), plus ONE cable with that connector on one end and 4 female Dupont ends on the other. Plan for it: cut off the small connector, solder the 4 wires to the X27, and plug the female ends onto PX5-8 (GPIO 22/21/23/19, adjacent pins). The other cables are only useful as cut wire. A breadboard and female-to-male jumpers are still needed.
Header pinout (schematic V1.4): PX: 1 U0TX, 2 U0RX, 3 3V3, 4 GND, 5 IO22, 6 IO21, 7 IO23, 8 IO19, 9 IO18, 10 IO5, 11 IO39, 12 IO36(VP), 13 IO0, 14 EN, 15 GND, 16 VBUS. PY: 1 V_BAT, 2 IO12, 3 IO13, 4 IO14, 5 IO15, 6 IO2, 7 IO4, 8 IO27, 9 IO26, 10 IO25, 11 IO35, 12 IO34, 13 IO33, 14 IO32, 15 GND, 16 3V3. The 3V3 pins are VDD3V3, which is always on.
Taken or avoided: 0 (BOOT button, strapping), 1/3 (USB serial), 2/15 (SD + strapping), 4 (modem PWRKEY), 5 (modem RESET, strapping), 12 (power gate, strapping), 14 (SD CLK, signals at boot), 25/26/27/33 (modem lines through the RS0108 level shifter, whose internal pull-ups would interfere), 35 (battery ADC), 36 (solar divider, 100k to GND).
Clean and free: 18, 19, 21, 22, 23, 32 (in+out, internal pull-ups, no boot glitches), 13 (SD CS, fine with no SD card), 34 and 39 (input-only, no internal pull-ups).
- X27.168 motor pins 1-4: GPIO 22, 21, 23, 19 (PX5-8)
- Buzzer, through 1 kΩ to the BC337 base: GPIO 18 (PX9)
- Encoder A: GPIO 32 (PY14), internal pull-up
- Encoder B: GPIO 13 (PY3), internal pull-up
- Encoder push switch: GPIO 39 (PX11), external 10 kΩ pull-up to 3V3. 39 is an RTC GPIO, so the knob press can wake the board from deep sleep (ext0), and an external pull-up keeps working during deep sleep. 32 and 13 are RTC GPIOs too.
- Power for the parts: 3V3 at PX3/PY16, GND at PX4/PX15/PY15.
- Spare: GPIO 34 (input only).

X27.168 behaviour (already explained to Tomas)
It turns both directions. The firmware tracks position by counting steps, because there's no position sensor.
Homing at boot: drive the needle anticlockwise past the full range (about 315°+) into the hard stop. That's zero. A brief buzzing against the stop is normal. Homing only happens at power-on, or if a lost step is suspected.
Never turn the needle by hand (it strips the gears).
Usually driven straight from GPIO pins (4 pins, or 2 coils x 2 pins) at 3.3 V. Candidate libraries: SwitecX25 (made for this motor family) or custom code. Check the current per pin against the ESP32 limits, and consider flyback diodes.
Firmware v1 "vacation build" (2026-10-23): needle.cpp (own X27 driver using the SwitecX25 6-state pattern, accel ramp, homing, coils released when idle), knob.cpp (ISR quadrature at 4 transitions/detent, button debounce, press/long-press, stuck-button guard), sound.cpp (non-blocking LEDC melodies, quiet mode via duty), bootlog.cpp (boot diary + pomodoro counter in NVS), main.cpp (self-test, Setting/Running/Paused/Alarm/ShowBattery state machine, 25/5/15 rounds, 60-min dial, deep sleep after 3 min idle with ext0 wake on GPIO 39, RTC memory keeps settings and needle phase, low-battery warn/sleep, boot-hold settings: 1 beep = quiet, 2 beeps = reverse knob). The motor is driven straight from the GPIOs: ~13 mA per pin at 3.3 V on a ~260 Ω coil, within ESP32 limits; no extra diodes (the ESP32 pad clamps handle the small coil). Tomas's phone guide: https://claude.ai/artifact/8oBvZ32L4kmGD1mPg1cep6 (source docs/vacation-guide.html). After the trip: read the boot diary over serial, and collect his notes on dial scale, interaction, sounds, detents per click and board measurements.
Upload 2026-10-23: the diary showed the old boot-diary test sketch (no sleep) had run on battery for days (boot #7 ran 224901 s), ending in brownouts. The first boot read the cell at 1.80 V, i.e. over-discharged, and the cause was our own sketch, after I had told Tomas to leave the switch ON. Fix: readings below 2.5 V now count as "no battery / on USB", with no warnings and no sleep. A later boot read 4.28 V: the cell was probably swapped, which is unconfirmed (asked). Repeated LongPress events were seen with the knob possibly unwired: GPIO 39 floats without its 10 kΩ, so step 1 of the guide wires that resistor first.
Firmware scope (original plan)
Pin plan, after checking the board pinout. Document it in the repo.
Needle driver: homing, absolute moves, a smooth sweep, and minutes ↔ angle mapping.
Encoder input: rotation + push button, debounced (e.g. the ESP32Encoder library).
Buzzer: tones through the transistor using ESP32 LEDC (ledcWriteTone). No extra library needed.
Pomodoro state machine: set / run / pause / done / reset, work and break.
Power: modem/GPS off, low-power sleep between needle updates, battery-low indication (on the needle or the buzzer, since there's no display).
Still open (Tomas to decide)
Interaction: what turning and pressing the knob does (start, pause, reset, setting the duration).
Work/break lengths (the classic is 25 / 5, with a long break after 4 rounds), and whether the dial is a 25-min or 60-min scale. The dial is a ~315° arc, not a full circle.
Enclosure: proposed as a "sandwich" (dial → X27 → wire gap → board → 18650 → back cover), with the knob on top, USB-C on a side or bottom edge, and the buzzer behind small holes. Not confirmed, and board measurements are still pending. This affects firmware only through the dial scale and the needle direction.