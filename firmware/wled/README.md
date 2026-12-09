# WLED Configuration Guide (ESP32-C3 v1.4)

Install stock **WLED for ESP32-C3** (`ESP32-C3` USB-CDC build from [install.wled.me](https://install.wled.me/)), then set pins in **Config → LED Preferences** and **LED Hardware**:

---

## Option A — Addressable RGB Strips (`WS2812B` / `SK6812`)

### Using the `J2` (`CH1`) or `J4` (`CH2`) JST SH Sockets
On `J2`/`J4`, Pin 3 (`LED-`) is switched through the low-side MOSFET (`Q1`/`Q2`). Configure the MOSFET pin as WLED's **Relay GPIO** (active `HIGH`) so WLED connects strip ground whenever lights turn ON and cuts standby pixel draw to `0 mA` when OFF:

| Channel | LED Data GPIO | Power / Relay GPIO | Relay Active | Port Fuse |
| :--- | :--- | :--- | :--- | :--- |
| **CH1 (`J2`)** | **`1`** (`5 V` buffered) | **`10`** (`Q1`) | `HIGH` (checked) | `1.1 A` PPTC |
| **CH2 (`J4`)** | **`5`** (`5 V` buffered) | **`3`** (`Q2`) | `HIGH` (checked) | `1.1 A` PPTC |

### Using the `J3` Expansion Header (High-Current >1.1 A)
Tap unfused **`5V`** (Pin 1) and **`G`** (Pin 3) with **`D1` = GPIO `1`** or **`D2` = GPIO `5`**. No relay GPIO needed.

---

## Option B — Non-Addressable 5 V White / COB Strips

Wire `+` to **`LED+`** (or `J2.1`/`J4.1`) and `-` to **`L1-`** / **`L2-`**:

- Select **LED Type:** `PWM White` (or `PWM CCT` with both channels)
- **CH1 GPIO:** **`10`**
- **CH2 GPIO:** **`3`**

*(If running a single high-current white strip on bridged `JP1`, configure both GPIO `10` and GPIO `3` identically.)*

---

## Buttons, Status LED & Temperature Sensor

- **Button 0 (`SW1` BOOT):** GPIO **`9`** (`Pushbutton`)
- **Status / Wi-Fi LED (`D4`):** Config → Sync Interfaces / LED Preferences → **Status Pin:** GPIO **`4`**
- **Temp & Humidity (`GXHTC3C`):** Install the WLED `SHTC3` / Temperature usermod on **I2C `SDA = GPIO 6`**, **`SCL = GPIO 7`**, address **`0x70`**.
