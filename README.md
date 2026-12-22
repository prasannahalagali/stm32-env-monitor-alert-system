# Real-Time Environmental Monitoring & Alert System (STM32)

A real-time environmental monitoring and threshold alert system built on the **STM32 NUCLEO-C031C6** (**ARM Cortex-M0+**, 48 MHz, 32 KB Flash, 12 KB SRAM) and validated in **Wokwi**. It continuously tracks temperature, humidity, and air quality (gas/smoke), displays live readings on a 16x2 I2C LCD, logs telemetry over UART, and triggers visual/audible alerts using hysteresis.

## Key Features
- **Live Multi-Sensor Monitoring:** Measures ambient temperature and humidity via a **DHT22** (single-wire digital) and air quality/gas concentration via an **MQ2** sensor on the **12-bit ADC** (`0–4095`) with 10-sample averaging.
- **Custom Lightweight C Drivers (Zero External Sensor Libraries):** Built minimal integer-only drivers for both the **PCF8574 I2C 16x2 LCD (`0x27`)** and the **DHT22** (with 8-bit checksum verification) to eliminate floating-point library bloat and fit comfortably inside the **32 KB Flash** limit.
- **Non-Blocking Scheduling:** Uses `millis()` timing (2-second refresh interval) instead of blocking delays.
- **Hysteresis Alert Control:** Separate ON/OFF thresholds prevent LED/buzzer chatter near boundary values.
- **UART Telemetry:** Streams formatted readings and alert status at `115200` baud.

## Hardware & Simulation Setup

| Component | Pin on NUCLEO-C031C6 | Interface / Notes |
| --- | --- | --- |
| **MQ2 Gas Sensor** | `A0` (`PA0`, `ADC1_IN0`), `5V`, `GND` | 12-bit analog input (10-sample average) |
| **DHT22 Sensor** | `D3`, `3V3`, `GND` | Single-wire digital (temp & humidity) |
| **16x2 I2C LCD** | `SCL/D15`, `SDA/D14`, `5V`, `GND` | `I2C1` (PCF8574 address `0x27`) |
| **Green LED (NORMAL)** | `D2` (`PA10`) + 220Ω resistor | STM32 HAL GPIO output |
| **Red LED (ALERT)** | `D4` + 220Ω resistor | GPIO output |
| **Active Buzzer** | `D5`, `GND` | GPIO output |

## Alert Thresholds (Hysteresis)

| Parameter | Alert ON (`>=`) | Alert Clear (`<=`) |
| --- | --- | --- |
| Temperature | `35.0 °C` | `33.0 °C` |
| Humidity | `80.0 %` | `75.0 %` |
| Gas ADC (12-bit) | `2200` | `1900` |

## Engineering Challenge Solved: 32 KB Flash Overflow
Initially, combining third-party libraries (`DHT`, `Adafruit Unified Sensor`, `LiquidCrystal_I2C`) with floating-point math overflowed the STM32C031C6's **32 KB Flash** by **7,884 bytes**. Removing `float` operations (scaling values by ×10 as integers, e.g., `263` = `26.3 °C`) and writing direct I2C LCD and pulse-timing DHT22 drivers cut code size dramatically so the firmware builds and runs smoothly.

## How to Run
1. Open the project in [Wokwi](https://wokwi.com/stm32) using the **ST Nucleo C031C6** board.
2. Wire the components according to the pin table above and load `sketch.ino`.
3. Click **Play**—click the DHT22 or MQ2 sensor during simulation to adjust live values and trigger/clear alerts.

## Future Enhancements
- Port the simulation to physical **STM32 NUCLEO-C031C6** hardware using **STM32CubeIDE** (with a voltage divider on the MQ sensor's `AOUT` pin).
- Add an **external interrupt (EXTI / NVIC)** push button to mute the buzzer manually.
- Replace polling ADC reads with timer-triggered ADC + DMA.
