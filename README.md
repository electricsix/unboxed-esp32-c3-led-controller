<p align="left">
  <img src="hardware/images/unboxed_electronics_logo_light_v1.svg" alt="Unboxed Electronics" height="48">
</p>

# ESP32-C3 Dual Universal 5V LED Controller (v1.4)

Compact UK-designed **5 V DC** USB-C ESP32-C3 development board for driving **both** non-addressable PWM LED strips (white / COB / CCT) and **5 V addressable RGB LEDs** (`WS2812B` / `SK6812`), with a thermally isolated onboard temperature & humidity sensor (`GXHTC3C`).

- **Shop Product Page:** [unboxedcrafts.co.uk/electronics](https://unboxedcrafts.co.uk/electronics)
- **Browser Web Flasher (ESP Web Tools):** **[Flash Diagnostic Firmware in Chrome / Edge](https://electricsix.github.io/unboxed-esp32-c3-led-controller/)**

<p align="center">
  <img src="hardware/images/hero_iso_black_v3.png" alt="ESP32-C3 Dual Universal 5V LED Controller v1.4" width="680">
</p>

---

## Pinout & Hardware Map

<p align="center">
  <img src="hardware/images/pinout_diagram_v4.png" alt="Pinout & Hardware Map v1.4" width="820">
</p>

---

## Key Features

| Subsystem | Detail |
| :--- | :--- |
| **MCU** | `ESP32-C3-WROOM-02-N4` (160 MHz RISC-V, 4 MB flash, Wi-Fi + BLE 5) |
| **Power Input** | USB-C `5 V DC` max (`3 A` USB-C budget), `5.1 kΩ` CC resistors, `SRV05-4` ESD protection |
| **CH1 & CH2 Outputs** | Dual-mode per port: low-side `AO3400A` MOSFET (`20 A` rated) + `5 V` buffered data (`SN74AHCT1G125` + `100 Ω`) |
| **Connectors** | `2×` `1.1 A` PPTC-fused right-angle **JST SH 1.0 mm** (`J2`/`J4`), unfused COB pads (`LED+`, `L1-`, `L2-`) + `JP1` parallel bridge, `5-pin` expansion header (`J3`) |
| **Temp & Humidity** | Onboard `GXHTC3C` (`I2C 0x70`, `SHTC3`-compatible) behind milled thermal isolation slots |
| **Telemetry & UI** | `VBUS` ADC voltage divider (`GPIO0`), `RST` (`SW2`), `BOOT` (`SW1`, `GPIO9`), red `STS` LED (`GPIO4`) |
| **Dimensions** | `60.0 × 36.0 × 1.6 mm`, Matte Black FR-4, Lead-Free HASL (RoHS), `2×` M2.5 mounting holes + `2×` zip-tie slots |

---

## Quick GPIO Reference

| GPIO | Net | Function |
| :--- | :--- | :--- |
| `GPIO0` | `VBUS_SENSE` | USB-C `5 V` rail monitor (`10k / 10k` divider → multiply ADC voltage by `2.0`) |
| `GPIO1` | `EXT_IO1` | **CH1** 5 V level-shifted addressable `DATA` (`J2.2` & `J3.2 D1`) |
| `GPIO3` | `LED_PWM2` | **CH2** MOSFET gate PWM / strip ground enable (`J4.3` & `TP3 L2-`) |
| `GPIO4` | `STATUS_LED` | Onboard red `STS` LED (`D4`, active `HIGH`) |
| `GPIO5` | `EXT_IO5` | **CH2** 5 V level-shifted addressable `DATA` (`J4.2` & `J3.5 D2`) |
| `GPIO6` | `I2C_SDA` | `GXHTC3C` (`0x70`) I2C Data (`10 kΩ` pull-up) |
| `GPIO7` | `I2C_SCL` | `GXHTC3C` (`0x70`) I2C Clock (`10 kΩ` pull-up) |
| `GPIO9` | `ESP_BOOT` | `BOOT` pushbutton (`SW1`, `LOW` when pressed) |
| `GPIO10` | `LED_PWM1` | **CH1** MOSFET gate PWM / strip ground enable (`J2.3` & `TP2 L1-`) |
| `GPIO18 / 19` | `USB_DN / DP` | Native USB-Serial/JTAG flashing & console |

---

## Repository Contents

### Hardware Docs
- **Datasheet:** [hardware/spec_sheet_v1.4.md](hardware/spec_sheet_v1.4.md)
- **Schematic PDF:** [hardware/schematic_v1.4.pdf](hardware/schematic_v1.4.pdf)
- **3D Enclosure STEP Model:** [hardware/esp32_c3_dual_5v_led_controller_v1.4.step](hardware/esp32_c3_dual_5v_led_controller_v1.4.step)

### Firmware & Integrations
- **One-Click Web Flasher (Diagnostic Firmware):** [https://electricsix.github.io/unboxed-esp32-c3-led-controller/](https://electricsix.github.io/unboxed-esp32-c3-led-controller/)
- **ESPHome Starter Config:** [firmware/esphome/esp32_c3_dual_led_v1.4.yaml](firmware/esphome/esp32_c3_dual_led_v1.4.yaml) (PWM white + commented WS2812B addressable + `GXHTC3C` + `VBUS`)
- **WLED Pinout Guide:** [firmware/wled/README.md](firmware/wled/README.md)
- **Bench Diagnostic Firmware (PlatformIO):** [firmware/diagnostic/](firmware/diagnostic/)

---

## Cable & Power Notes

- **JST SH 1.0 mm cables (`J2`/`J4`):** Use **1-to-1 (straight-through / Qwiic-style)** 3-pin cables so Pin 1 (`5V`) connects to Pin 1 (`5V`) at both ends. Each JST port is protected by a `1.1 A` resettable PPTC fuse.
- **High-current COB strips (>1.1 A):** Solder directly to the unfused `LED+` / `L1-` / `L2-` pads (bridge `JP1` to parallel `Q1` + `Q2` up to your `3 A` USB-C supply limit).
- **DIY Development Board Notice:** Sold shipped **blank** (no pre-loaded Wi-Fi credentials or firmware) as an un-enclosed **5 V DC** Lead-Free RoHS maker development board.
