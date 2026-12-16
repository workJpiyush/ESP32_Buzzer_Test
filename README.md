# ESP32 Piezo Buzzer Test & Sound Playground

A multi-mode audio testbench for a passive piezo buzzer on an ESP32, paired with a `1.3"` `SH1106` OLED display and a capacitive touch sensor. Great for finding the resonant sweet spot of small `13×13 mm` ceramic piezos and testing chiptune melodies and UI sound effects.

## Features
- **Frequency Sweep:** Sweeps from `500 Hz` up and down to help you hear where your piezo is loudest.
- **Chiptune Melody:** Plays a catchy retro tune tuned to `1.5 kHz – 3.6 kHz` where small ceramic piezos project best.
- **Touch Beep / Scale:** Tap the touch sensor to step through a `C7–C8` musical scale.
- **SFX Showcase:** Plays built-in UI sound effects (chirps, alerts, level-up/down chimes).
- **Muted Mode:** Silences output while keeping the OLED UI active.

## Wiring

| Component | Pin | ESP32 Pin |
| :--- | :--- | :--- |
| **OLED** | `VCC` | `3.3V` |
| **OLED** | `GND` | `GND` |
| **OLED** | `SDA` | `GPIO 21` |
| **OLED** | `SCL` | `GPIO 22` |
| **Touch Sensor** | `VCC` | `3.3V` |
| **Touch Sensor** | `GND` | `GND` |
| **Touch Sensor** | `DO` | `GPIO 27` |
| **Piezo Buzzer** | `+` / Signal | `GPIO 25` |
| **Piezo Buzzer** | `-` | `GND` |

## Library Dependencies
- `U8g2` (by olikraus)

## Build & Upload

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 .
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 .
```

## Controls
- **Short Tap (`GPIO 27`):** Trigger a note/sound in the active mode (or pause/step depending on mode).
- **Hold (~0.7s):** Switch to the next test mode.
