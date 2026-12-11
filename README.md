# Cube Timer

A cube-shaped timer that you control by turning it over. The face the cube rests on picks the mode:

| Bottom face | Mode |
|---|---|
| Display facing down | Standby: deep sleep until the cube is moved |
| Back face (display facing up) | Stopwatch |
| Four side faces | Looping countdowns, 15 s / 30 s / 1 min / 2 min by default |

- **Stopwatch.** Tilt the cube and put it back to start or stop it. Lift it sharply and put it down to reset it to zero. It vibrates on start, on stop and at every full minute.
- **Countdowns.** A countdown starts as soon as the cube lands on its face and restarts from the top every time it reaches zero, with a vibration. Turning the cube to another face stops the current countdown and starts that face's one. The digits fade from green to red as the time runs out.
- **Display.** Shows the mode, Wi-Fi status and battery charge.
- **Web settings.** Every parameter can be changed from a web page over Wi-Fi: faces and display rotation, countdown lengths, gesture thresholds, vibration patterns, colours and power limits.
- **Over-the-air updates.** New firmware can be flashed over Wi-Fi.

## Hardware

| Part | Notes |
|---|---|
| [Waveshare ESP32-C6-LCD-1.3](https://docs.waveshare.com/ESP32-C6-LCD-1.3) | ESP32-C6, 1.3" 240×240 ST7789V2 LCD. It has **no** IMU, battery connector or charger, despite what some shop listings say. ([schematic](https://files.waveshare.com/wiki/ESP32-C6-LCD-1.3/ESP32C6-1.3.pdf)) |
| LIS3DH module | Accelerometer: face detection, gestures and wake-up. The blue 11-pin module has no regulator, so power it from **3.3 V only**. |
| DRV2605L module | Haptic driver for the vibration motor. |
| 1027 coin vibration motor (ERM, 3 V) | |
| TP4056 module with protection (DW01 + 8205) | Li-ion charger. Replace R3 (1.2 kΩ) with 2.4 kΩ for about 500 mA, so a PC USB port is enough. |
| Samsung INR18650-29E | 2850 mAh Li-ion cell, in a holder. |
| SS14 / 1N5817 Schottky diode | Lets the battery feed the board without USB 5 V flowing back into it. |
| 2 × 100 kΩ + 100 nF | Battery voltage divider. |

## Wiring

![Wiring diagram](docs/wiring.svg)

Flags with the same name (`3V3`, `GND`, `INT1`, `EN`) are connected together, and all `GND`s are one common ground.

| From | To |
|---|---|
| 18650 + / − | TP4056 B+ / B− |
| TP4056 OUT+ | SS14 anode; cathode (band) → board **5V** |
| Board 5V | TP4056 IN+ (the board's USB-C both charges the battery and flashes the firmware) |
| Board GND | TP4056 IN−, OUT− |
| TP4056 OUT+ → 100 kΩ → node → 100 kΩ → GND | node → **GPIO3**, 100 nF from node to GND |
| LIS3DH VCC / GND | 3V3 / GND |
| LIS3DH SDA / SCL | **GPIO20** / **GPIO23** |
| LIS3DH CS / SDO | 3V3 (I2C mode) / GND (address 0x18) |
| LIS3DH INT1 | **GPIO1** (an LP GPIO, so it can wake the chip from deep sleep) |
| DRV2605L VIN / GND | 3V3 / GND |
| DRV2605L SDA / SCL | GPIO20 / GPIO23 |
| DRV2605L EN (if present) | GPIO2 |
| DRV2605L OUT+ / OUT− | motor |

Before powering up:
- On header P5, **5V and 3V3 are next to each other**. 5 V destroys the LIS3DH.
- GPIO12/13 are the USB data lines. Do not use them.

Onboard pins used by the firmware: LCD MOSI 6, SCLK 7, CS 14, DC 15, RST 21, backlight 22; WS2812B on 8 (kept off).

## Building and flashing

The firmware uses [PlatformIO](https://platformio.org/) with the [pioarduino](https://github.com/pioarduino/platform-espressif32) platform (Arduino core 3.x), because the official `espressif32` platform has no Arduino support for the ESP32-C6.

```sh
pio run -e esp32c6                  # build
pio run -e esp32c6 -t upload        # flash over USB
pio device monitor                  # serial log, 115200
pio run -e esp32c6_ota -t upload    # flash over Wi-Fi (cube must be awake)
pio test -e native                  # unit tests of the cube logic on the PC
```

- **Windows:** run the ESP32 builds from PowerShell or cmd. The platform's `idf_tools.py` refuses to run under Git Bash / MSYS.
- **`esp32c6_ota`** posts `firmware.bin` to `http://cubetimer.local/update` with `curl`. Add `--upload-port <ip>` if `.local` names do not resolve on your network.
- **`esp32c6_espota`** uses classic ArduinoOTA instead. It needs the PC firewall to accept the cube's connection back to the PC.
- **From a browser:** the web UI also accepts a `.bin` at `/update` (user `admin`, OTA password).

## First start

1. If no Wi-Fi network is configured, or it cannot be reached for 15 s, the cube starts its own access point `CubeTimer-XXXX` (password `cubetimer`). The display shows its name and address. Connect to it and open `http://192.168.4.1`.
2. Under **Wi-Fi and updates**, enter your network. The cube reboots, joins it and shows its new IP for five seconds. From then on it is also reachable at `http://cubetimer.local`.
3. **Calibrate the faces.** The accelerometer can be mounted in any orientation, so each role has to be told which axis points up when the cube rests on its face.
   1. Lay the cube on a face.
   2. Wait until *Bottom face (axis)* shows an axis.
   3. Press *Record* in the row of the role that face should have.
   4. Choose the display rotation for that face. It is applied immediately.

   While the settings page is open, the cube does not go to sleep, so the standby face can be calibrated too.
4. Adjust gestures, vibration patterns, colours and power limits as needed, then press **Save**.

Default passwords are `cubetimer` for the access point, ArduinoOTA and `/update`. Change them on the settings page.

The settings page is in Ukrainian.

## Power

- Standby is deep sleep. The LIS3DH stays in low-power mode with a motion interrupt on INT1 → GPIO1. A wake-up while the display still faces down goes straight back to sleep without starting the display or Wi-Fi.
- After 10 minutes lying still on one face (*Sleep without movement*, 0 = never), the cube also goes to deep sleep. It wakes up only when it is put on a different face; a bump that leaves it on the same face sends it straight back to sleep. A running stopwatch never falls asleep.
- Below the cutoff voltage (3.35 V by default) the cube shows *LOW BATTERY* and sleeps. The DW01 on the charger board (~2.4 V) is only the emergency limit.
- Wi-Fi can be switched off after N minutes without web requests (*Power* section). It comes back on the next wake-up.

## Web API

| Method | Path | Body / query | Purpose |
|---|---|---|---|
| GET | `/api/state` | | Live state: mode, axis, time, battery, accelerometer, Wi-Fi |
| GET | `/api/config` | | Full configuration (passwords are never returned) |
| POST | `/api/config` | partial config JSON | Change and save settings |
| POST | `/api/calibrate` | `?role=standby\|stopwatch\|timer1..4` | Assign the current bottom axis to a role |
| POST | `/api/haptic` | `?event=start…` or `{"seq":[47,140,47]}` | Play a vibration |
| POST | `/api/net` | `{ssid, pass, hostname, apPass, otaPass}` | Save Wi-Fi settings and reboot |
| POST | `/api/reboot`, `/api/factory-reset` | | |

Vibration patterns are DRV2605L waveform sequences of up to 8 steps. Values 1–123 are effects from ERM library A; 128 + N is a pause of N × 10 ms.

## Project layout

```
lib/core/        hardware-independent logic, also compiled on the PC
  face_detector  bottom face from the gravity vector (angle limit + stable time)
  gesture        stopwatch gestures: tilt -> start/stop, lift and put down -> reset
  timers         stopwatch and looping countdown
  app            maps faces to roles, runs the timers, queues vibration events
  config.h       every tunable parameter with its default
src/
  main.cpp       wiring of the parts, sleep, battery
  lis3dh         accelerometer driver (100 Hz reads, wake-up interrupt)
  haptics        DRV2605L
  display        Arduino_GFX canvas, seven-segment digits
  net            Wi-Fi STA + AP fallback, web server, OTA
  config_store   config <-> JSON, stored in NVS
  web_page.h     settings page
test/test_core/  Unity tests for lib/core
docs/            wiring diagram and design brief
```
