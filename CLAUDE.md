# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

"Cube timer" firmware: a cube-shaped case (~8–9 cm) holding a Waveshare **ESP32-C6-LCD-1.3** board (1.3" 240×240 ST7789V2 LCD). Each face of the cube has its own countdown value. When a face is turned up, that face's countdown starts and any running timer is reset. When time runs out, a DRV2605L-driven vibration motor fires.

Status: hardware assembled, firmware v1 written. Requirements, hardware decisions and open questions live in `docs/BRIEF.md`; the wiring diagram is `docs/wiring.html`. Read it first and keep it updated when decisions are made. The user writes in Ukrainian. Other boards (C6-Touch-LCD-1.69, S3-Touch-AMOLED-2.16) were considered and rejected.

Board docs: https://docs.waveshare.com/ESP32-C6-LCD-1.3 · schematic: https://files.waveshare.com/wiki/ESP32-C6-LCD-1.3/ESP32C6-1.3.pdf

## Toolchain

- PlatformIO + Arduino framework, C++.
- ESP32-C6 needs the **pioarduino** platform fork (Arduino core 3.x). The official `espressif32` platform does not support C6 with Arduino. Board: `esp32-c6-devkitc-1`.
- Serial and flashing go over the chip's native USB, so build with `ARDUINO_USB_CDC_ON_BOOT=1`.
- Libraries: Arduino_GFX (what Waveshare's demos use) or LovyanGFX for the display; avoid TFT_eSPI on C6. Adafruit_LIS3DH for the accelerometer, Adafruit_DRV2605 for haptics.

Commands. `pio` is not on PATH; it lives at `%USERPROFILE%\.platformio\penv\Scripts\pio.exe`.
- **Run ESP32 builds from PowerShell, not Git Bash.** The pioarduino platform's `idf_tools.py` refuses MSYS/MinGW shells ("MSys/Mingw is not supported"). A failed run can leave penv without `certifi`/`charset_normalizer`; repair with `penv\Scripts\python.exe -m pip install --ignore-installed --no-deps certifi charset-normalizer`.
- Build: `pio run -e esp32c6`
- Flash over USB + monitor: `pio run -e esp32c6 -t upload; pio device monitor`
- Flash over Wi-Fi (OTA, cube must be awake): `pio run -e esp32c6_ota -t upload`. It curls `firmware.bin` to `http://cubetimer.local/update` (user `admin`, password `cubetimer`). Pass `--upload-port <ip>` if mDNS does not resolve. On the home network the cube is at 192.168.1.128.
  - The core's HTTPUpdateServer rejects uploads without an `Origin: http://<host>` header (CSRF check) and answers 401.
  - `esp32c6_espota` (ArduinoOTA) usually fails with "No response from device" because the Windows firewall blocks the cube's connection back to the PC.
- Host unit tests (Git Bash is fine): `pio test -e native`
- Single test suite: `pio test -e native -f test_core`

## Pin map (from the schematic, keep in one config header)

- Onboard:
  - LCD: MOSI 6, SCLK 7, CS 14, DC 15, RST 21, backlight 22 (via MOSFET, active HIGH, PWM-capable).
  - SD: CS 4, MISO 5 (shares SPI 6/7 with the LCD).
  - WS2812B on 8; BOOT button on 9.
- Never repurpose:
  - GPIO12/13 are the USB D−/D+ lines; using them breaks flashing and Serial.
  - GPIO8, 9 and 15 are strapping pins.
- External wiring:
  - I2C: SDA 20, SCL 23. LIS3DH (0x18/0x19) and DRV2605L (0x5A) share this bus.
  - LIS3DH INT1 → GPIO1.
  - DRV2605L EN → GPIO2 (optional).
  - Battery voltage divider (2×100 kΩ) → GPIO3 (ADC).

## Architecture

- `lib/core` is hardware-independent and has no Arduino headers. It builds in the `native` env and is tested by `test/test_core`. It contains:
  - `FaceDetector`: rest axis from the gravity vector, stable-time debounce.
  - `GestureDetector`: stopwatch tilt → start/stop, lift-and-put → reset.
  - `Stopwatch` and `LoopCountdown`.
  - `App`: maps the bottom face to a role (Standby / Stopwatch / Timer1–4), runs the timers and queues `HapticEvent`s.
  - `Config` holds every tunable with its defaults.
- The bottom face selects the mode. Each role has a rest axis (`Config::faceAxis`, calibrated from the web UI by laying the cube on a face) and a display rotation.
- `src/` holds thin adapters:
  - `lis3dh` and `haptics`: the external modules;
  - `display`: Arduino_GFX canvas with hand-drawn seven-segment digits;
  - `net`: Wi-Fi STA with AP fallback, `WebServer` JSON API + page in `web_page.h`, ArduinoOTA, `/update`;
  - `config_store`: Config ↔ JSON, persisted in NVS.
- `main.cpp` owns the state that `device.h` exposes to the web server.
- Standby means deep sleep. LIS3DH motion (INT1 → GPIO1, ext1) wakes the chip, and a wake with the display still face down goes straight back to sleep.
- Idle sleep: after `Config::idleSleepMin` (default 10) minutes lying still on one face, the cube deep-sleeps. A running stopwatch is exempt. The face's axis is kept in `RTC_DATA_ATTR sleptOnAxis`, and a wake on that same axis goes back to sleep, so only moving the cube to another face wakes it. While the web page is polling, standby is held off so the standby face can be calibrated.

## Hardware constraints to respect

- The board has **no onboard IMU, no battery connector and no charger**, despite the seller's listing. All of these are external modules.
- Only LP GPIOs (GPIO0–7) can wake the ESP32-C6 from deep sleep, which is why LIS3DH INT1 is on GPIO1.
- Power path:
  - Samsung INR18650-29E → TP4056 module with built-in DW01/8205 protection → Schottky diode → board's 5V pin.
  - The 5V pin is the board's USB VBUS and feeds the onboard ME6217C33 LDO.
  - The TP4056 input is fed from that same 5V pin, so the board's own Type-C port both charges the battery and flashes the firmware.
  - The diode drop plus the LDO dropout mean firmware should go to deep sleep at about 3.3–3.4 V on the battery. The DW01 cutoff (~2.4 V) is only the emergency limit.
- The WS2812B draws current even when off, so it dominates sleep current.
- Put DRV2605L into standby and the LCD into SLPIN with the backlight off before deep sleep.
