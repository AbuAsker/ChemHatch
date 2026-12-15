# Pinout

| ESP32 GPIO | Connected to | Direction | Notes |
|---|---|---|---|
| 18 | MAX6675 SCK | Output | SPI clock |
| 5 | MAX6675 CS | Output | Chip select. Strapping pin; keep it free of boot-time pull-ups |
| 19 | MAX6675 SO (MISO) | Input | SPI data |
| 13 | Relay module IN | Output | Relay control. Active LOW in current firmware |
| 5 V | Relay VCC, AC-DC output | Power | |
| GND | Common ground | Power | |

MAX6675 thermocouple inputs: T+ and T- connect to the K-type probe. K-type only. Pt100 probes need a different amplifier (for example MAX31865).
