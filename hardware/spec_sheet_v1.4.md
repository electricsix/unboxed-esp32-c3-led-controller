# ESP32-C3 Dual Universal 5V LED Controller (v1.4) — Technical Datasheet

**Manufacturer:** Unboxed Electronics (`unboxedcrafts.co.uk`) · **Revision:** `v1.4`

---

## 1. Hardware Specifications

| Subsystem | Specification |
| :--- | :--- |
| **MCU** | Espressif `ESP32-C3-WROOM-02-N4` (160 MHz RISC-V, 4 MB flash, 2.4 GHz Wi-Fi + BLE 5) |
| **Power Input** | USB-C (`TYPE-C-31-M-12`), `5 V DC` max (`3 A` USB-C budget), `5.1 kΩ` CC1/CC2, `SRV05-4` TVS ESD |
| **3.3 V Regulator** | `AMS1117-3.3` LDO (`30 µF` input / `10 µF + 100 nF` output decoupling) |
| **LED PWM Outputs** | `2×` `AO3400A` low-side N-MOSFETs (`Q1`, `Q2`), `100 Ω` gate drive, `10 kΩ` pull-downs, `SS34` flybacks, `JP1` parallel solder jumper |
| **Addressable Data** | `2×` `SN74AHCT1G125DBVR` (`U4`, `U5`) 3.3 V → 5 V level shifters, `100 Ω` series damping, `10 kΩ` input pull-downs |
| **Output Protection** | `2×` `1.1 A` resettable PPTC fuses (`F1`, `F2`) on `J2`/`J4` Pin 1 (`TP1 LED+` & `J3` `5V` are unfused) |
| **Temp & Humidity** | `GXHTC3C` (`U3`), `I2C` addr `0x70`, `SHTC3`-compatible protocol, thermally isolated behind milled cutouts |
| **Voltage Sensing** | `10 kΩ / 10 kΩ` divider + `100 nF` RC filter on `GPIO0` (`VBUS_mV = ADC_mV × 2`) |
| **Controls & Status** | `SW2` hardware `RST`, `SW1` `BOOT` (`GPIO9`), `D4` red `STS` LED (`GPIO4`, `1 kΩ`) |
| **Dimensions & Finish** | `60.0 × 36.0 × 1.6 mm` 2-layer FR-4, Matte Black solder mask, Lead-Free HASL (RoHS), `2×` M2.5 holes, `2×` `1.5 × 4.0 mm` zip-tie slots |

---

## 2. GPIO Pinout Map

| GPIO | Hardware Net | Pull Resistor | Function |
| :--- | :--- | :--- | :--- |
| `GPIO0` | `VBUS_SENSE` | `10k / 10k` divider | `5V` USB rail ADC monitor (`×2` scale) |
| `GPIO1` | `EXT_IO1` | `10 kΩ` pull-down | CH1 Addressable Data → `U4` (`5V D1` on `J2.2` & `J3.2`) |
| `GPIO2` | `ESP_IO2` | `10 kΩ` pull-up | Boot strapping (keep unused / input) |
| `GPIO3` | `LED_PWM2` | `10 kΩ` pull-down | CH2 MOSFET Gate → `Q2` (`J4.3` & `TP3 L2-`) |
| `GPIO4` | `STATUS_LED` | `1 kΩ` to LED | Red `STS` LED `D4` (active HIGH) |
| `GPIO5` | `EXT_IO5` | `10 kΩ` pull-down | CH2 Addressable Data → `U5` (`5V D2` on `J4.2` & `J3.5`) |
| `GPIO6` | `I2C_SDA` | `10 kΩ` pull-up | I2C SDA → `GXHTC3C` (`0x70`) |
| `GPIO7` | `I2C_SCL` | `10 kΩ` pull-up | I2C SCL → `GXHTC3C` (`0x70`) |
| `GPIO8` | `ESP_IO8` | `10 kΩ` pull-up | Boot strapping (keep unused / input) |
| `GPIO9` | `ESP_BOOT` | Internal / `SW1` | `BOOT` pushbutton (`LOW` when pressed) |
| `GPIO10` | `LED_PWM1` | `10 kΩ` pull-down | CH1 MOSFET Gate → `Q1` (`J2.3` & `TP2 L1-`) |
| `GPIO18` / `19` | `USB_DN` / `DP` | Direct + `SRV05-4` | Native USB-Serial/JTAG & CDC flashing |

---

## 3. Connector Pinouts

- **CH1 (`J2`) & CH2 (`J4`) — Right-Angle 3-Pin JST SH 1.0 mm (`HC-1.0-3PWT`):**
  - Pin 1 (Left, dot): **`5V`** (`1.1 A` PPTC fused)
  - Pin 2 (Center): **`DATA`** (`5 V` level-shifted via `U4`/`U5` + `100 Ω`)
  - Pin 3 (Right): **`LED-`** (`Q1`/`Q2` low-side drain)
  - *Note:* When wiring addressable strips to `J2`/`J4`, drive **`GPIO10`/`GPIO3` HIGH** to enable the strip ground return (pull LOW for zero standby draw).
- **Direct COB Solder Pads (`TP1–TP3`) & `JP1`:** `TP1 = LED+` (`+5V` unfused), `TP2 = L1-` (`Q1`), `TP3 = L2-` (`Q2`). Bridge `JP1` to parallel `Q1` + `Q2` (drive `GPIO10` & `GPIO3` identically).
- **Expansion Header (`J3`, 2.54 mm `1×5`):** Pin 1 `5V` (unfused) · Pin 2 `D1` (`5 V` CH1 data) · Pin 3 `G` (`GND`) · Pin 4 `3V` (`3.3 V`) · Pin 5 `D2` (`5 V` CH2 data).

---

## 4. Flashing & Firmware Notes

- **ESP-IDF / PlatformIO / Arduino:** Board `esp32-c3-devkitm-1`, `flash_mode = dio` (note: ESP32-C3 WROOM-02 4 MB uses `dio`), `-DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1` for native USB serial console.
- **Sensor Driver (`GXHTC3C`):** Standard `SHTC3` driver at `0x70` (Wake `0x3517`, Measure `0x7866`, ID `0xEFC8`, Sleep `0xB098`, CRC-8 poly `0x31` / init `0xFF`). Sleep between reads avoids self-heating (`~1–3 °C` below ESP32 die temp).
- **LEDC PWM Note:** ESP32-C3 LEDC defaults to `40 MHz` XTAL clock (`5000 Hz` @ `12-bit` `4096` steps is valid and flicker-free).
- **Bootloader Recovery:** If firmware disables USB CDC, hold **`BOOT` (`SW1`)**, tap **`RST` (`SW2`)**, then release **`BOOT`** to enter ROM download mode.
