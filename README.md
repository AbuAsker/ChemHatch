# ChemHatch: ESP32 Incubator Temperature Controller

ChemHatch is an ESP32-based temperature controller that takes over a laboratory incubator's heating. It reads the chamber temperature with a K-type thermocouple (MAX6675), switches the heater through a relay, and provides a web dashboard over the ESP32's own Wi-Fi access point.

> **Safety first:** this project switches mains (220 V) heater power inside an enclosure. Read [Safety](#safety) before building or powering it on. Build it only with supervisor approval and never leave it unattended.

![Controller inside the incubator](docs/images/controller-box-wide.jpg)

## Features

- Reads temperature in °C and °F from a K-type probe (MAX6675, SPI)
- **Manual mode**: toggle the relay from the dashboard
- **Auto mode**: target temperature with adjustable hysteresis (±°C)
- Relay can be set to switch ON when the temperature is **below** target (heating) or **above** target
- Settings are saved in flash (`Preferences`) and restored after power loss
- Relay turns OFF automatically if the sensor fails or disconnects
- Hard safety ceiling in firmware: heater is forced OFF at or above `MAX_SAFE_TEMP_C`
- Bilingual dashboard (Arabic / English) that works on a phone
- Wi-Fi access point mode, no router needed (`http://192.168.4.1/`)

## Hardware

| Part | Notes |
|---|---|
| ESP32 DevKit (micro-USB) | Main controller |
| MAX6675 K-type amplifier module | SPI thermocouple interface |
| K-type thermocouple probe | Yellow miniature connector |
| 5 V single-channel relay module | Marked 10 A 250 VAC on the module |
| AC-DC 5 V power module | Powers ESP32, relay and MAX6675 |
| Perfboard, wire, enclosure | Mains and low-voltage parts must be separated |
| Laboratory incubator | Steinberg laboratory incubator, model TBD |

Full list with models and ratings: [hardware/BOM.md](hardware/BOM.md)

## Wiring

```mermaid
flowchart LR
  AC["220 VAC inlet"] --> PSU["AC-DC 5 V module"]
  AC --> CONTACT["Relay contacts (10 A)"]
  PSU -->|5 V| ESP["ESP32 DevKit"]
  PSU -->|5 V| RLY["Relay module"]
  PSU -->|VCC| MAX["MAX6675 module"]
  ESP -->|GPIO 18 SCK| MAX
  ESP -->|GPIO 5 CS| MAX
  MAX -->|GPIO 19 SO| ESP
  PROBE["K-type probe"] --> MAX
  ESP -->|GPIO 13 IN| RLY
  RLY --> CONTACT
  CONTACT --> HEATER["Heater path (TBD)"]
```

> The heater path is not confirmed in this diagram. Document exactly what the relay switches (heater directly, or a solid-state relay / original controller input) before publishing.

Pin mapping: [hardware/PINOUT.md](hardware/PINOUT.md)

## Quick start

### 1. Flash the firmware

1. Install the Arduino IDE and the **ESP32 by Espressif** board package (v2.0.x or 3.x).
2. Install the library **MAX6675 library** by Adafruit from the Library Manager.
3. Open `firmware/thermo_dashboard/thermo_dashboard.ino`.
4. Board: **ESP32 Dev Module**. Select the correct COM port.
5. Upload.

### 2. Connect and use

1. Power the controller. It creates a Wi-Fi network named **`ESP32-Thermo`**.
2. Default password: `12345678`. **Change it** in `AP_PASS` before real use.
3. Open `http://192.168.4.1/` in a browser.
4. Set **Target** and **Hysteresis**, choose the relay logic, press **Save**, then switch to **Auto**.

### Dashboard endpoints

| Method | Path | Purpose |
|---|---|---|
| GET | `/api/status` | Temperature, relay, mode and settings (JSON) |
| POST | `/api/relay?state=0\|1` | Manual relay control (manual mode only) |
| POST | `/api/mode?mode=manual\|auto` | Switch mode |
| POST | `/api/settings?target=&hyst=&logic=` | Save target, hysteresis, relay logic |

## Configuration

Edit the top of the firmware:

| Constant | Default | Meaning |
|---|---|---|
| `AP_SSID` / `AP_PASS` | `ESP32-Thermo` / `12345678` | Access point name and password |
| `RELAY_PIN` | `13` | GPIO driving the relay |
| `RELAY_ACTIVE_LOW` | `true` | Set `true` for active-LOW relay modules |
| `MAX_SAFE_TEMP_C` | `60.0` | **Placeholder.** Set from your incubator manual |
| `READ_INTERVAL` | `500` ms | Sensor read period (MAX6675 needs about 220 ms per conversion) |

## Safety

- Mains wiring must be fused on the live conductor, earthed, insulated, and strain-relieved.
- Mount the board on non-combustible material. Do not mount it on cardboard.
- Keep mains and low-voltage parts physically separated.
- Use an independent over-temperature cutoff in hardware (the incubator's own limit or a thermal fuse / thermostat on the heater). Firmware alone is not enough.
- Do not store or heat flammable or volatile solvents in the chamber.
- Never leave the system running unattended until the tests below pass.

## Testing

Before relying on the controller:

1. Power up with the heater disconnected. Confirm the relay stays OFF after reset.
2. Compare the reading against a calibrated reference thermometer at room temperature.
3. Run a heating test in auto mode. Record time to target, overshoot, and oscillation. Log data as CSV.
4. Unplug the probe during a test. Confirm the relay turns OFF.
5. Set a target above `MAX_SAFE_TEMP_C` and confirm the heater cannot be turned on.

## Status and known limitations

- The firmware in this repository has **no run timer**. A timer UI was tested on a newer build that is not yet merged here.
- The dashboard has **no authentication**. Anyone on the access point can change settings.
- There is **no watchdog** for the web or control loop. If the MCU hangs, the relay stays in its last state.
- The relay may click briefly during boot before `setup()` sets it OFF.
- The `web/index.html` file is a readable copy of the dashboard. The firmware uses the embedded copy, so edit the `.ino` after changing the page.

## Repository layout

```
.
├── README.md
├── LICENSE
├── .gitignore
├── firmware/
│   └── thermo_dashboard/
│       └── thermo_dashboard.ino
├── web/
│   └── index.html          # dashboard source (copy of the embedded page)
├── hardware/
│   ├── BOM.md
│   └── PINOUT.md
└── docs/
    └── images/             # build and test photos
```

## License

MIT. See [LICENSE](LICENSE).
