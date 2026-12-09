#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include "esp_system.h"
#include "esp_chip_info.h"
#include "esp_flash.h"

// ============================================================================
// Unboxed Electronics — ESP32-C3 5V LED Controller v1.4 Hardware Pin Map
// ============================================================================
static constexpr uint8_t PIN_VBUS_ADC  = 0;   // 10k/10k divider + 100nF on +5V
static constexpr uint8_t PIN_DATA_CH1  = 1;   // R17 10k PD -> U4 SN74AHCT1G125 -> R15 100R -> J2.2 / J3.2 (D1)
static constexpr uint8_t PIN_STRAP_IO2 = 2;   // R3 10k PU
static constexpr uint8_t PIN_PWM_CH2   = 3;   // R14 10k PD -> R10 100R -> Q2 AO3400A -> J4.3 / TP3 (L2-)
static constexpr uint8_t PIN_STS_LED   = 4;   // R13 1k -> D4 red LED -> GND (active HIGH)
static constexpr uint8_t PIN_DATA_CH2  = 5;   // R18 10k PD -> U5 SN74AHCT1G125 -> R16 100R -> J4.2 / J3.5 (D2)
static constexpr uint8_t PIN_I2C_SDA   = 6;   // R7 10k PU -> U3.4 GXHTC3C
static constexpr uint8_t PIN_I2C_SCL   = 7;   // R8 10k PU -> U3.3 GXHTC3C
static constexpr uint8_t PIN_STRAP_IO8 = 8;   // R4 10k PU
static constexpr uint8_t PIN_BOOT_BTN  = 9;   // SW1 BOOT to GND (active LOW)
static constexpr uint8_t PIN_PWM_CH1   = 10;  // R6 10k PD -> R9 100R -> Q1 AO3400A -> J2.3 / TP2 (L1-)

static constexpr uint8_t GXHTC3_ADDR = 0x70;
static constexpr uint32_t PWM_FREQ_HZ = 5000;
static constexpr uint8_t  PWM_RES_BITS = 12;

enum OperatingMode {
  MODE_IDLE = 0,
  MODE_PROBE_PULSE,
  MODE_TELEMETRY,
  MODE_PWM_SWEEP,
};

static OperatingMode g_mode = MODE_IDLE;
static bool g_ch1_on = false;
static bool g_ch2_on = false;
static bool g_data_high = false;
static bool g_led_on = false;
static bool g_pwm_attached = false;
static bool g_last_boot_pressed = false;
static uint32_t g_last_mode_tick = 0;
static uint32_t g_last_hb_tick = 0;
static bool g_pulse_state = false;
static float g_vbus_idle_mv = 0.0f;
static uint32_t g_sweep_start_ms = 0;
static uint32_t g_last_sweep_print_ms = 0;
static uint32_t g_last_amb_ms = 0;
static float g_cached_amb_c = NAN;
static float g_cached_rh = NAN;

// ----------------------------------------------------------------------------
// Helpers
// ----------------------------------------------------------------------------
static uint8_t crc8_sensirion(const uint8_t *data, size_t len) {
  uint8_t crc = 0xFF;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int b = 0; b < 8; ++b) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

static bool i2c_write_cmd16(uint8_t addr, uint16_t cmd) {
  Wire.beginTransmission(addr);
  Wire.write((uint8_t)(cmd >> 8));
  Wire.write((uint8_t)(cmd & 0xFF));
  return Wire.endTransmission() == 0;
}

static const char *reset_reason_str(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXT_PIN";
    case ESP_RST_SW:        return "SW_RESET";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "OTHER_WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    case ESP_RST_SDIO:      return "SDIO";
    case ESP_RST_USB:       return "USB_RESET";
    default:                return "UNKNOWN";
  }
}

static void detach_pwm_if_needed() {
  if (g_pwm_attached) {
    ledcDetach(PIN_PWM_CH1);
    ledcDetach(PIN_PWM_CH2);
    pinMode(PIN_PWM_CH1, OUTPUT);
    pinMode(PIN_PWM_CH2, OUTPUT);
    g_pwm_attached = false;
  }
}

static void apply_static_outputs() {
  detach_pwm_if_needed();
  digitalWrite(PIN_PWM_CH1, g_ch1_on ? HIGH : LOW);
  digitalWrite(PIN_PWM_CH2, g_ch2_on ? HIGH : LOW);
  digitalWrite(PIN_DATA_CH1, g_data_high ? HIGH : LOW);
  digitalWrite(PIN_DATA_CH2, g_data_high ? HIGH : LOW);
}

static float read_vbus_mv() {
  uint32_t sum_mv = 0;
  for (int i = 0; i < 32; ++i) {
    sum_mv += analogReadMilliVolts(PIN_VBUS_ADC);
    delayMicroseconds(200);
  }
  return (sum_mv / 32.0f) * 2.0f;  // 10k / 10k divider -> 2x
}

struct Gxhtc3Reading {
  bool present = false;
  bool id_ok = false;
  uint16_t id = 0;
  bool meas_ok = false;
  float temp_c = NAN;
  float rh_pct = NAN;
};

static Gxhtc3Reading read_gxhtc3() {
  Gxhtc3Reading res;
  Wire.beginTransmission(GXHTC3_ADDR);
  if (Wire.endTransmission() != 0) {
    return res;
  }
  res.present = true;

  if (i2c_write_cmd16(GXHTC3_ADDR, 0x3517)) {  // Wake
    delay(2);
  }

  if (i2c_write_cmd16(GXHTC3_ADDR, 0xEFC8)) {  // Read ID
    delay(2);
    if (Wire.requestFrom((int)GXHTC3_ADDR, 3) == 3) {
      uint8_t buf[3] = {(uint8_t)Wire.read(), (uint8_t)Wire.read(), (uint8_t)Wire.read()};
      res.id = ((uint16_t)buf[0] << 8) | buf[1];
      res.id_ok = (crc8_sensirion(buf, 2) == buf[2]);
    }
  }

  if (i2c_write_cmd16(GXHTC3_ADDR, 0x7866)) {  // Normal T+RH, no clock stretch
    delay(20);
    if (Wire.requestFrom((int)GXHTC3_ADDR, 6) == 6) {
      uint8_t b[6];
      for (int i = 0; i < 6; ++i) b[i] = (uint8_t)Wire.read();
      bool crc_t = (crc8_sensirion(b, 2) == b[2]);
      bool crc_h = (crc8_sensirion(b + 3, 2) == b[5]);
      if (crc_t && crc_h) {
        uint16_t raw_t = ((uint16_t)b[0] << 8) | b[1];
        uint16_t raw_h = ((uint16_t)b[3] << 8) | b[4];
        res.temp_c = -45.0f + 175.0f * (raw_t / 65535.0f);
        res.rh_pct = 100.0f * (raw_h / 65535.0f);
        res.meas_ok = (res.temp_c >= -10.0f && res.temp_c <= 60.0f && res.rh_pct >= 0.0f && res.rh_pct <= 100.0f);
      }
    }
  }

  i2c_write_cmd16(GXHTC3_ADDR, 0xB098);  // Sleep to minimize self-heating
  return res;
}

static void print_menu() {
  Serial.println();
  Serial.println("=== INTERACTIVE PROBE & DIAGNOSTIC MENU ===");
  Serial.println("  a : Re-run full auto-diagnostic suite");
  Serial.println("  p : Probe Pulse Mode (0.5 Hz toggle Q1/Q2 + U4/U5 5V data outputs)");
  Serial.println("  1 : Toggle CH1 MOSFET Q1 static ON/OFF  (probe TP1->TP2 = 5V / 0V, TP2->GND <0.2R)");
  Serial.println("  2 : Toggle CH2 MOSFET Q2 static ON/OFF  (probe TP1->TP3 = 5V / 0V, TP3->GND <0.2R)");
  Serial.println("  d : Toggle BOTH 5V Data Shifters U4/U5  (probe J3 Pin2 D1 & Pin5 D2 vs Pin3 G = 5.0V / 0V)");
  Serial.println("  s : Smooth 12-bit gamma PWM sweep (0% <-> 100%, 8s triangle) + live VBUS sag & temp");
  Serial.println("  i : Continuous 1 Hz GXHTC3C + VBUS + Die Temp telemetry (any key stops)");
  Serial.println("  w : Wi-Fi 2.4 GHz RF scan");
  Serial.println("  l : Toggle red STS LED D4 (GPIO4)");
  Serial.println("  h : Print this menu & test points");
  Serial.println("Tip: Press SW1 (BOOT) anytime to verify button edge detection.");
  Serial.println();
}

static void runFullDiagnostics() {
  int pass_count = 0;
  int total_checks = 0;
  auto record = [&](const char *name, bool ok, const char *detail) {
    ++total_checks;
    if (ok) ++pass_count;
    Serial.printf("  [%s] %-26s %s\n", ok ? "PASS" : "FAIL", name, detail);
  };

  Serial.println();
  Serial.println("====================================================================");
  Serial.println("  UNBOXED ELECTRONICS - ESP32-C3 5V LED CTRL v1.4 DIAGNOSTIC REPORT");
  Serial.println("====================================================================");

  // 1. MCU & Flash Info
  esp_chip_info_t chip;
  esp_chip_info(&chip);
  uint32_t flash_bytes = 0;
  esp_flash_get_size(NULL, &flash_bytes);
  float die_c = temperatureRead();
  Serial.printf("[MCU]  Model: %s rev v%d.%d | Cores: %d | CPU: %lu MHz | Flash: %lu MB\n",
                ESP.getChipModel(), chip.revision / 100, chip.revision % 100,
                chip.cores, (unsigned long)ESP.getCpuFreqMHz(), (unsigned long)(flash_bytes / (1024 * 1024)));
  Serial.printf("[MCU]  MAC: %s | Heap Free: %lu B | Reset: %s | Die Temp: %.1f C\n",
                WiFi.macAddress().c_str(), (unsigned long)ESP.getFreeHeap(),
                reset_reason_str(esp_reset_reason()), die_c);
  record("MCU & 4MB Flash", flash_bytes == (4UL * 1024 * 1024),
         flash_bytes == (4UL * 1024 * 1024) ? "4 MB detected" : "Unexpected flash size");

  // 2. Pre-Output Strapping & Pull-Resistor Audit
  detach_pwm_if_needed();
  pinMode(PIN_STRAP_IO2, INPUT);
  pinMode(PIN_STRAP_IO8, INPUT);
  pinMode(PIN_BOOT_BTN, INPUT_PULLUP);
  pinMode(PIN_PWM_CH1, INPUT);
  pinMode(PIN_PWM_CH2, INPUT);
  pinMode(PIN_DATA_CH1, INPUT);
  pinMode(PIN_DATA_CH2, INPUT);
  pinMode(PIN_I2C_SDA, INPUT);
  pinMode(PIN_I2C_SCL, INPUT);
  delay(2);

  int io2  = digitalRead(PIN_STRAP_IO2);
  int io8  = digitalRead(PIN_STRAP_IO8);
  int io9  = digitalRead(PIN_BOOT_BTN);
  int io10 = digitalRead(PIN_PWM_CH1);
  int io3  = digitalRead(PIN_PWM_CH2);
  int io1  = digitalRead(PIN_DATA_CH1);
  int io5  = digitalRead(PIN_DATA_CH2);
  int sda  = digitalRead(PIN_I2C_SDA);
  int scl  = digitalRead(PIN_I2C_SCL);

  char buf[160];
  snprintf(buf, sizeof(buf), "IO2=%d IO8=%d IO9(BOOT)=%d (expect 1,1,1)", io2, io8, io9);
  record("Strapping Pull-Ups", (io2 == HIGH && io8 == HIGH && io9 == HIGH), buf);

  snprintf(buf, sizeof(buf), "IO10=%d IO3=%d IO1=%d IO5=%d (10k PDs, expect all 0)", io10, io3, io1, io5);
  record("Gate/Data 10k Pull-Downs", (io10 == LOW && io3 == LOW && io1 == LOW && io5 == LOW), buf);

  snprintf(buf, sizeof(buf), "SDA(IO6)=%d SCL(IO7)=%d (10k PUs, expect 1,1)", sda, scl);
  record("I2C Idle Pull-Ups", (sda == HIGH && scl == HIGH), buf);

  // Configure outputs LOW safely now that pull-down check is complete
  pinMode(PIN_PWM_CH1, OUTPUT);
  pinMode(PIN_PWM_CH2, OUTPUT);
  pinMode(PIN_DATA_CH1, OUTPUT);
  pinMode(PIN_DATA_CH2, OUTPUT);
  g_ch1_on = g_ch2_on = g_data_high = false;
  apply_static_outputs();

  // 3. VBUS ADC Check
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_VBUS_ADC, ADC_11db);
  float vbus_mv = read_vbus_mv();
  bool vbus_ok = (vbus_mv >= 4400.0f && vbus_mv <= 5500.0f);
  snprintf(buf, sizeof(buf), "%.0f mV (%.2f V; expect 4.40-5.50 V)", vbus_mv, vbus_mv / 1000.0f);
  record("VBUS 10k/10k Sense (IO0)", vbus_ok, buf);

  // 4. I2C Scan + GXHTC3C CRC-8 Verification
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 100000);
  int found = 0;
  Serial.print("[I2C]  Bus scan (IO6=SDA, IO7=SCL):");
  for (uint8_t addr = 0x08; addr <= 0x77; ++addr) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf(" 0x%02X", addr);
      ++found;
    }
  }
  if (found == 0) Serial.print(" (none)");
  Serial.println();

  Gxhtc3Reading sht = read_gxhtc3();
  bool sht_ok = sht.present && sht.id_ok && sht.meas_ok;
  snprintf(buf, sizeof(buf), "addr=0x70 ACK=%d ID=0x%04X(CRC=%s) T=%.2fC RH=%.1f%% (die-sensor=%.1fC)",
           sht.present ? 1 : 0, sht.id, sht.id_ok ? "OK" : "BAD",
           sht.temp_c, sht.rh_pct, die_c - sht.temp_c);
  record("GXHTC3C U3 + CRC-8", sht_ok, buf);

  // 5. Status LED Pulse
  pinMode(PIN_STS_LED, OUTPUT);
  for (int i = 0; i < 3; ++i) {
    digitalWrite(PIN_STS_LED, HIGH);
    delay(90);
    digitalWrite(PIN_STS_LED, LOW);
    delay(90);
  }
  record("STS LED D4 Driven (IO4)", true, "Pulsed 3x (visually confirm red D4 blinked)");

  // 6. Wi-Fi 2.4 GHz Scan + Post-TX VBUS Check
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true, true);
  delay(80);
  int net_n = WiFi.scanNetworks(false, true);
  float vbus_post_rf = read_vbus_mv();
  int best_rssi = -127;
  for (int i = 0; i < net_n; ++i) {
    if (WiFi.RSSI(i) > best_rssi) best_rssi = WiFi.RSSI(i);
  }
  snprintf(buf, sizeof(buf), "%d APs found, best RSSI=%d dBm, VBUS post-RF=%.0f mV",
           net_n, best_rssi, vbus_post_rf);
  record("Wi-Fi RF & 3V3 Stability", (net_n >= 1 && vbus_post_rf >= 4300.0f), buf);

  int show_n = min(net_n, 8);
  for (int i = 0; i < show_n; ++i) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) ssid = "<hidden>";
    Serial.printf("    AP[%d]: ch=%2ld  %4ld dBm  %s\n",
                  i + 1, (long)WiFi.channel(i), (long)WiFi.RSSI(i), ssid.c_str());
  }
  WiFi.scanDelete();

  Serial.println("--------------------------------------------------------------------");
  Serial.printf("  OVERALL AUTO-DIAGNOSTIC: %s (%d/%d checks passed)\n",
                (pass_count == total_checks) ? "PASS" : "FAIL", pass_count, total_checks);
  Serial.println("====================================================================");
  print_menu();
}

static void handle_serial_cmd(char ch) {
  if (ch == '\r' || ch == '\n') return;

  // Stop continuous mode if another key is pressed (except pressing 'i' again)
  if (g_mode == MODE_TELEMETRY && ch != 'i') {
    g_mode = MODE_IDLE;
    Serial.println("[MODE] Telemetry stopped.");
  }

  switch (ch) {
    case 'a':
    case 'A':
      g_mode = MODE_IDLE;
      runFullDiagnostics();
      break;
    case 'p':
    case 'P':
      if (g_mode == MODE_PROBE_PULSE) {
        g_mode = MODE_IDLE;
        g_ch1_on = g_ch2_on = g_data_high = false;
        apply_static_outputs();
        Serial.println("[MODE] Probe Pulse OFF (all outputs LOW).");
      } else {
        g_mode = MODE_PROBE_PULSE;
        g_pulse_state = false;
        g_last_mode_tick = 0;
        Serial.println("[MODE] Probe Pulse ON (0.5 Hz toggling Q1/Q2 + U4/U5 5V D1/D2). Press 'p' to stop.");
      }
      break;
    case '1':
      g_mode = MODE_IDLE;
      g_ch1_on = !g_ch1_on;
      apply_static_outputs();
      Serial.printf("[OUT] CH1 MOSFET Q1 (IO10): %s  -> Probe TP1(+5V) to TP2(L1-): expect %s\n",
                    g_ch1_on ? "ON (HIGH)" : "OFF (LOW)", g_ch1_on ? "~5.0V" : "0.0V");
      break;
    case '2':
      g_mode = MODE_IDLE;
      g_ch2_on = !g_ch2_on;
      apply_static_outputs();
      Serial.printf("[OUT] CH2 MOSFET Q2 (IO3) : %s  -> Probe TP1(+5V) to TP3(L2-): expect %s\n",
                    g_ch2_on ? "ON (HIGH)" : "OFF (LOW)", g_ch2_on ? "~5.0V" : "0.0V");
      break;
    case 'd':
    case 'D':
      g_mode = MODE_IDLE;
      g_data_high = !g_data_high;
      apply_static_outputs();
      Serial.printf("[OUT] BOTH 5V Data Shifters U4/U5 (IO1,IO5): %s -> Probe J3 D1/D2 vs G: expect %s\n",
                    g_data_high ? "HIGH (~5.0V)" : "LOW (0.0V)", g_data_high ? "~5.0V" : "0.0V");
      break;
    case 's':
    case 'S':
      if (g_mode == MODE_PWM_SWEEP) {
        g_mode = MODE_IDLE;
        g_ch1_on = g_ch2_on = g_data_high = false;
        apply_static_outputs();
        Serial.println("[MODE] Smooth PWM Sweep stopped (outputs LOW).");
      } else {
        g_ch1_on = g_ch2_on = g_data_high = false;
        apply_static_outputs();
        delay(30);
        g_vbus_idle_mv = read_vbus_mv();
        Gxhtc3Reading amb = read_gxhtc3();
        if (amb.meas_ok) {
          g_cached_amb_c = amb.temp_c;
          g_cached_rh = amb.rh_pct;
        }
        g_last_amb_ms = millis();
        if (!g_pwm_attached) {
          ledcAttach(PIN_PWM_CH1, PWM_FREQ_HZ, PWM_RES_BITS);
          ledcAttach(PIN_PWM_CH2, PWM_FREQ_HZ, PWM_RES_BITS);
          g_pwm_attached = true;
        }
        ledcWrite(PIN_PWM_CH1, 0);
        ledcWrite(PIN_PWM_CH2, 0);
        g_mode = MODE_PWM_SWEEP;
        g_sweep_start_ms = millis();
        g_last_mode_tick = 0;
        g_last_sweep_print_ms = 0;
        Serial.printf("[MODE] Smooth 12-bit PWM Sweep ON (5 kHz, gamma=2.2, idle VBUS=%.0f mV). Press 's' to stop.\n",
                      g_vbus_idle_mv);
      }
      break;
    case 'i':
    case 'I':
      g_mode = MODE_TELEMETRY;
      g_last_mode_tick = 0;
      Serial.println("[MODE] Continuous 1 Hz Telemetry ON (press any key to stop)...");
      break;
    case 'w':
    case 'W': {
      Serial.println("[WIFI] Scanning 2.4 GHz...");
      int n = WiFi.scanNetworks(false, true);
      Serial.printf("[WIFI] Found %d networks (VBUS=%.0f mV)\n", n, read_vbus_mv());
      for (int i = 0; i < min(n, 8); ++i) {
        Serial.printf("  AP[%d]: ch=%2ld  %4ld dBm  %s\n",
                      i + 1, (long)WiFi.channel(i), (long)WiFi.RSSI(i), WiFi.SSID(i).c_str());
      }
      WiFi.scanDelete();
      break;
    }
    case 'l':
    case 'L':
      g_led_on = !g_led_on;
      digitalWrite(PIN_STS_LED, g_led_on ? HIGH : LOW);
      Serial.printf("[LED] STS LED D4 (IO4): %s\n", g_led_on ? "ON" : "OFF");
      break;
    case 'h':
    case 'H':
    case '?':
      print_menu();
      break;
    default:
      Serial.printf("[WARN] Unknown key '%c' (press 'h' for menu)\n", ch);
      break;
  }
}

void setup() {
  pinMode(PIN_STS_LED, OUTPUT);
  digitalWrite(PIN_STS_LED, LOW);

  Serial.begin(115200);
  // Wait up to 2.5s for USB CDC serial host while blinking D4 at 5 Hz for instant visual proof
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0 < 2500)) {
    digitalWrite(PIN_STS_LED, ((millis() - t0) / 100) % 2 ? HIGH : LOW);
    delay(20);
  }
  digitalWrite(PIN_STS_LED, LOW);
  delay(150);

  runFullDiagnostics();
  g_last_boot_pressed = (digitalRead(PIN_BOOT_BTN) == LOW);
}

void loop() {
  while (Serial.available() > 0) {
    handle_serial_cmd((char)Serial.read());
  }
  uint32_t now = millis();

  // Live SW1 BOOT button detector (IO9)
  bool pressed = (digitalRead(PIN_BOOT_BTN) == LOW);
  if (pressed != g_last_boot_pressed) {
    delay(15);  // simple debounce
    pressed = (digitalRead(PIN_BOOT_BTN) == LOW);
    if (pressed != g_last_boot_pressed) {
      g_last_boot_pressed = pressed;
      Serial.printf("[%s] SW1 BOOT button (GPIO9): %s\n",
                    pressed ? "PASS" : "INFO", pressed ? "PRESSED (LOW)" : "RELEASED (HIGH)");
    }
  }

  if (g_mode == MODE_PROBE_PULSE && (now - g_last_mode_tick >= 1000)) {
    g_last_mode_tick = now;
    g_pulse_state = !g_pulse_state;
    g_ch1_on = g_ch2_on = g_data_high = g_pulse_state;
    apply_static_outputs();
    Serial.printf("[PULSE] Q1/Q2 & U4/U5 D1/D2 = %s (probe TP1->TP2/TP3 & J3 D1/D2->G)\n",
                  g_pulse_state ? "HIGH (~5.0V)" : "LOW (0.0V)");
  } else if (g_mode == MODE_PWM_SWEEP && (now - g_last_mode_tick >= 20)) {
    g_last_mode_tick = now;
    uint32_t phase_ms = (now - g_sweep_start_ms) % 8000UL;
    float level = (phase_ms < 4000UL) ? (phase_ms / 4000.0f) : ((8000UL - phase_ms) / 4000.0f);
    float gamma_val = powf(level, 2.2f);
    uint32_t duty = (uint32_t)lroundf(4095.0f * gamma_val);
    ledcWrite(PIN_PWM_CH1, duty);
    ledcWrite(PIN_PWM_CH2, duty);

    if (now - g_last_sweep_print_ms >= 500) {
      g_last_sweep_print_ms = now;
      if (now - g_last_amb_ms >= 2000) {
        g_last_amb_ms = now;
        Gxhtc3Reading amb = read_gxhtc3();
        if (amb.meas_ok) {
          g_cached_amb_c = amb.temp_c;
          g_cached_rh = amb.rh_pct;
        }
      }
      float vbus_mv = read_vbus_mv();
      float sag_mv = vbus_mv - g_vbus_idle_mv;
      Serial.printf("[SWEEP] pct=%5.1f%% | duty=%4lu/4095 | VBUS=%.0f mV (sag %+.0f mV) | Die=%.1f C | Amb=%.2f C %.1f%%\n",
                    level * 100.0f, (unsigned long)duty, vbus_mv, sag_mv,
                    temperatureRead(), g_cached_amb_c, g_cached_rh);
    }
  } else if (g_mode == MODE_TELEMETRY && (now - g_last_mode_tick >= 1000)) {
    g_last_mode_tick = now;
    Gxhtc3Reading s = read_gxhtc3();
    Serial.printf("[TELEM] VBUS=%.0f mV | Die=%.1f C | GXHTC3C=%s T=%.2f C RH=%.1f%%\n",
                  read_vbus_mv(), temperatureRead(),
                  s.meas_ok ? "OK" : "FAIL", s.temp_c, s.rh_pct);
  }

  // Gentle 1 Hz heartbeat blink when in interactive idle/pulse modes unless user toggled LED manually
  if (!g_led_on && (now - g_last_hb_tick >= 1000)) {
    g_last_hb_tick = now;
    digitalWrite(PIN_STS_LED, HIGH);
    delay(25);
    digitalWrite(PIN_STS_LED, LOW);
  }

  delay(5);
}
