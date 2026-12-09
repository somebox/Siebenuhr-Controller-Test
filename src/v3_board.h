// Controller v3 (ESP32-S3-MINI-1-N8) support for the test program.
//
// Pin map and rules: siebenuhr-controller-hw (v3.2.1), docs/design/firmware-notes.md and
// docs/design/mcu-ui.md §3, and soliddifference/siebenuhr hardware/controller-v3.md.
//
// The LED rail is off at boot: 06h = 0x30 (OE = 0) first thing, the "LED rail off first" rule.
// It comes on only when asked ('L' on the console), through v3RailOnGuarded(), with a small
// bring-up current limit, and a watch turns it off on anything unexpected. The CH224A is only
// read, never written.
#pragma once
#ifdef BOARD_V3

#include <Arduino.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <esp_system.h>
#include <esp_rom_sys.h>

// --- Pins (v3.2.1 netlist) ---
#define V3_LED_DATA_PIN 39     // WS2812B data through U7; R36 holds it low at reset
#define V3_HB_LED_PIN 38       // heartbeat (orange)
#define V3_PD_LED_PIN 7        // PD LED (yellow-green)
#define V3_PD_SDA_PIN 14       // CH224A bus, no pull-ups on the S3 side
#define V3_PD_SCL_PIN 13
#define V3_PD_PG_PIN 15        // CH224A PG, active low (10k pull-up on the board)
#define V3_EFUSE_FLT_PIN 16    // both eFuses' FLT, active low (10k pull-up). Input only.
#define V3_PWR_INT_PIN 17      // TPS55288 INT, active low (10k pull-up)
#define V3_QWIIC_EN_PIN 18     // pulled up on the board: left alone
#define V3_QWIIC_FLT_PIN 6     // TPS2553 FAULT, active low, internal pull-up
#define V3_VIN_SENSE_PIN 8     // VIN / 11.0
#define V3_USB_ILM_PIN 9       // 0.110 V/A
#define V3_DC_ILM_PIN 10       // 0.137 V/A
#define V3_NTC_PIN 1           // 10k NTC (B 3434) under 4.7k to 3.3 V
#define V3_SPARE_IO2_PIN 2     // TP17
#define V3_SPARE_IO4_PIN 4     // TP18

// --- I2C addresses ---
#define V3_ADDR_BH1750 0x23
#define V3_ADDR_INA226 0x41
#define V3_ADDR_TPS55288 0x74
#define V3_ADDR_DISPLAY 0x3C

static uint8_t v3U5ModeBefore = 0xFF;  // 06h as found at boot
static uint8_t v3U5ModeAfter = 0xFF;   // 06h after the OE-off write
static bool v3U5BootWriteOk = false;

// --- Small I2C helpers (main bus = Wire) ---
static bool v3ReadReg8(TwoWire &bus, uint8_t addr, uint8_t reg, uint8_t &val) {
    bus.beginTransmission(addr);
    bus.write(reg);
    if (bus.endTransmission(false) != 0) return false;
    if (bus.requestFrom((int)addr, 1) != 1) return false;
    val = bus.read();
    return true;
}

static bool v3WriteReg8(TwoWire &bus, uint8_t addr, uint8_t reg, uint8_t val) {
    bus.beginTransmission(addr);
    bus.write(reg);
    bus.write(val);
    return bus.endTransmission() == 0;
}

static bool v3ReadReg16(uint8_t addr, uint8_t reg, uint16_t &val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)addr, 2) != 2) return false;
    val = ((uint16_t)Wire.read() << 8) | Wire.read();
    return true;
}

static bool v3WriteReg16(uint8_t addr, uint8_t reg, uint16_t val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(val >> 8);
    Wire.write(val & 0xFF);
    return Wire.endTransmission() == 0;
}

static bool v3Probe(TwoWire &bus, uint8_t addr) {
    bus.beginTransmission(addr);
    return bus.endTransmission() == 0;
}

// --- Boot: LED rail off before anything else (firmware-notes rule 11) ---
// Call first thing in setup(), before Serial. Results are printed later by v3PrintBootSafety().
static void v3BootSafety(int sdaPin, int sclPin) {
    pinMode(V3_LED_DATA_PIN, OUTPUT);
    digitalWrite(V3_LED_DATA_PIN, LOW);
    Wire.begin(sdaPin, sclPin, 100000);
    for (int attempt = 0; attempt < 3 && !v3U5BootWriteOk; attempt++) {
        uint8_t before;
        if (v3ReadReg8(Wire, V3_ADDR_TPS55288, 0x06, before)) v3U5ModeBefore = before;
        if (v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x06, 0x30)) {  // OE = 0, HICCUP = 1, DISCHG = 1
            uint8_t after;
            if (v3ReadReg8(Wire, V3_ADDR_TPS55288, 0x06, after)) v3U5ModeAfter = after;
            v3U5BootWriteOk = true;
        }
        if (!v3U5BootWriteOk) delay(5);
    }
}

static void v3PrintBootSafety() {
    Serial.println("--- v3 boot safety ---");
    Serial.println("GPIO39 (LED data) driven low.");
    if (v3U5BootWriteOk) {
        Serial.printf("TPS55288 06h: 0x%02X at boot (reset value 0x20), wrote 0x30 (OE=0), reads 0x%02X\n",
                      v3U5ModeBefore, v3U5ModeAfter);
    } else {
        Serial.println("TPS55288 at 0x74 did not answer: OE-off write NOT done (converter EN low, or a bus fault).");
    }
}

// --- Pins ---
static void v3InitPins() {
    pinMode(V3_HB_LED_PIN, OUTPUT);
    digitalWrite(V3_HB_LED_PIN, LOW);
    pinMode(V3_PD_LED_PIN, OUTPUT);
    digitalWrite(V3_PD_LED_PIN, LOW);
    pinMode(V3_PD_PG_PIN, INPUT);
    pinMode(V3_EFUSE_FLT_PIN, INPUT);    // never driven
    pinMode(V3_PWR_INT_PIN, INPUT);
    pinMode(V3_QWIIC_FLT_PIN, INPUT_PULLUP);
    pinMode(V3_SPARE_IO2_PIN, INPUT_PULLDOWN);
    pinMode(V3_SPARE_IO4_PIN, INPUT_PULLDOWN);
    pinMode(V3_PD_SDA_PIN, INPUT);       // Hi-Z until the CH224A is seen alive
    pinMode(V3_PD_SCL_PIN, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(V3_VIN_SENSE_PIN, ADC_11db);
    analogSetPinAttenuation(V3_USB_ILM_PIN, ADC_0db);
    analogSetPinAttenuation(V3_DC_ILM_PIN, ADC_0db);
    analogSetPinAttenuation(V3_NTC_PIN, ADC_11db);
}

// --- Analogue inputs ---
static uint32_t v3ReadMv(int pin) {
    uint32_t sum = 0;
    for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(pin);
    return sum / 16;
}

struct V3Analog {
    uint32_t vinMv, usbIlmMv, dcIlmMv, ntcMv;
    float vin, usbA, dcA, ntcC;
};

static V3Analog v3ReadAnalog() {
    V3Analog a;
    a.vinMv = v3ReadMv(V3_VIN_SENSE_PIN);
    a.usbIlmMv = v3ReadMv(V3_USB_ILM_PIN);
    a.dcIlmMv = v3ReadMv(V3_DC_ILM_PIN);
    a.ntcMv = v3ReadMv(V3_NTC_PIN);
    a.vin = a.vinMv * 11.0f / 1000.0f;
    a.usbA = a.usbIlmMv / 110.0f;
    a.dcA = a.dcIlmMv / 137.0f;
    float v = a.ntcMv / 1000.0f;
    if (v > 0.01f && v < 3.29f) {
        float r = 4700.0f * v / (3.3f - v);
        a.ntcC = 1.0f / (1.0f / 298.15f + logf(r / 10000.0f) / 3434.0f) - 273.15f;
    } else {
        a.ntcC = NAN;
    }
    return a;
}

static void v3PrintPower() {
    V3Analog a = v3ReadAnalog();
    Serial.printf("VIN %.2f V (%u mV) | USB_ILM %.3f A (%u mV) | DC_ILM %.3f A (%u mV) | NTC %.1f C (%u mV)\n",
                  a.vin, a.vinMv, a.usbA, a.usbIlmMv, a.dcA, a.dcIlmMv, a.ntcC, a.ntcMv);
    Serial.printf("PD_PG %s | EFUSE_FLT %s | PWR_INT %s | QWIIC_FLT %s\n",
                  digitalRead(V3_PD_PG_PIN) ? "high (no PD contract)" : "LOW (PD contract)",
                  digitalRead(V3_EFUSE_FLT_PIN) ? "high (ok)" : "LOW (fault)",
                  digitalRead(V3_PWR_INT_PIN) ? "high" : "LOW (TPS55288 flags)",
                  digitalRead(V3_QWIIC_FLT_PIN) ? "high (ok)" : "LOW (fault)");
}

// --- TPS55288 (U5), read only ---
static void v3PrintConverter() {
    uint8_t r[8];
    bool ok = true;
    for (uint8_t i = 0; i < 8; i++) ok &= v3ReadReg8(Wire, V3_ADDR_TPS55288, i, r[i]);
    if (!ok) {
        Serial.println("TPS55288 at 0x74: no answer (its I2C is unpowered while its EN is low).");
        return;
    }
    Serial.print("TPS55288 00h-07h:");
    for (uint8_t i = 0; i < 8; i++) Serial.printf(" %02X", r[i]);
    Serial.println("   (07h STATUS clears on read)");
    Serial.printf("  REF 0x%03X | IOUT_LIMIT 02h=0x%02X: %s, %.1f A | VOUT_FS 04h=0x%02X: %s FB, INTFB=%u\n",
                  ((r[1] & 0x07) << 8) | r[0], r[2], (r[2] & 0x80) ? "on" : "off", (r[2] & 0x7F) * 0.1f,
                  r[4], (r[4] & 0x80) ? "external" : "internal", r[4] & 0x03);
    Serial.printf("  MODE 06h=0x%02X: OE=%u FSWDBL=%u HICCUP=%u DISCHG=%u VCC=%u I2CADD=%u PFM=%u MODE=%u | STATUS 07h=0x%02X\n",
                  r[6], (r[6] >> 7) & 1, (r[6] >> 6) & 1, (r[6] >> 5) & 1, (r[6] >> 4) & 1, (r[6] >> 3) & 1,
                  (r[6] >> 2) & 1, (r[6] >> 1) & 1, r[6] & 1, r[7]);
}

// --- INA226 (U6), LED output current over 5 mOhm ---
static bool v3Ina226Init() {
    uint16_t mfg = 0, die = 0;
    if (!v3ReadReg16(V3_ADDR_INA226, 0xFE, mfg) || !v3ReadReg16(V3_ADDR_INA226, 0xFF, die)) return false;
    v3WriteReg16(V3_ADDR_INA226, 0x00, 0x4727);  // 64x averaging, 1.1 ms + 1.1 ms, continuous
    v3WriteReg16(V3_ADDR_INA226, 0x05, 0x0800);  // 0.5 mA per bit with 5 mOhm
    Serial.printf("INA226 at 0x41: manufacturer 0x%04X (TI = 0x5449), die 0x%04X (INA226 = 0x2260)\n", mfg, die);
    return true;
}

static bool v3Ina226Read(float &busV, float &shuntUv, float &currentMa) {
    uint16_t shunt, bus;
    if (!v3ReadReg16(V3_ADDR_INA226, 0x01, shunt) || !v3ReadReg16(V3_ADDR_INA226, 0x02, bus)) return false;
    shuntUv = (int16_t)shunt * 2.5f;
    busV = bus * 0.00125f;
    currentMa = shuntUv / 5.0f;  // uV / 5 mOhm = mA
    return true;
}

// --- CH224A (U1) on the PD bus: read only ---
static bool v3PdLinesHigh() {
    pinMode(V3_PD_SDA_PIN, INPUT);
    pinMode(V3_PD_SCL_PIN, INPUT);
    for (int i = 0; i < 10; i++) {  // about 50 ms
        if (!digitalRead(V3_PD_SDA_PIN) || !digitalRead(V3_PD_SCL_PIN)) return false;
        delay(5);
    }
    return true;
}

static void v3PrintPd() {
    if (!v3PdLinesHigh()) {
        Serial.println("USB PD: PD_SDA/PD_SCL not both high, so the CH224A is unpowered (no USB VBUS). Bus left Hi-Z.");
        return;
    }
    Wire1.begin(V3_PD_SDA_PIN, V3_PD_SCL_PIN, 100000);
    gpio_pullup_dis((gpio_num_t)V3_PD_SDA_PIN);  // the CH224A's own pull-ups are the bus pull-ups
    gpio_pullup_dis((gpio_num_t)V3_PD_SCL_PIN);
    int addr = -1;
    if (v3Probe(Wire1, 0x22)) addr = 0x22;
    else if (v3Probe(Wire1, 0x23)) addr = 0x23;
    if (addr < 0) {
        Serial.println("USB PD: lines high but no answer at 0x22 or 0x23.");
    } else {
        uint8_t st = 0, cur = 0;
        bool okSt = v3ReadReg8(Wire1, addr, 0x09, st);
        bool okCur = v3ReadReg8(Wire1, addr, 0x50, cur);
        Serial.printf("USB PD: CH224A at 0x%02X | 0x09 status ", addr);
        if (okSt) Serial.printf("0x%02X (bit0 BC, bit1 QC2, bit2 QC3, bit3 PD, bit4 EPR)", st);
        else Serial.print("read failed");
        if (okCur) Serial.printf(" | 0x50 = %u -> %u mA (valid with PD only)\n", cur, cur * 50u);
        else Serial.println(" | 0x50 read failed");
        Serial.print("  SRCCAP 0x60-0x8F:");
        for (uint8_t reg = 0x60; reg <= 0x8F; reg++) {
            uint8_t v;
            if ((reg - 0x60) % 16 == 0) Serial.print("\n   ");
            if (v3ReadReg8(Wire1, addr, reg, v)) Serial.printf(" %02X", v);
            else Serial.print(" --");
        }
        Serial.println();
    }
    Wire1.end();
    pinMode(V3_PD_SDA_PIN, INPUT);
    pinMode(V3_PD_SCL_PIN, INPUT);
}

// --- Status LEDs ---
static void v3LedWalk(int led1Pin, int led2Pin, int led3Pin) {
    const int pins[] = {led1Pin, led2Pin, led3Pin, V3_HB_LED_PIN, V3_PD_LED_PIN};
    const char *names[] = {"LED1 (by the light sensor)", "LED2 (BOOT)", "LED3 (USER)", "HB", "PD"};
    for (int i = 0; i < 5; i++) {
        Serial.printf("LED walk: %s on\n", names[i]);
        if (i < 3) {
            ledcDetachPin(pins[i]);
            pinMode(pins[i], OUTPUT);
        }
        digitalWrite(pins[i], HIGH);
        delay(700);
        digitalWrite(pins[i], LOW);
    }
}

// --- Main bus scan with names ---
static const char *v3DeviceName(uint8_t a) {
    switch (a) {
        case V3_ADDR_BH1750: return "BH1750 (U11)";
        case V3_ADDR_INA226: return "INA226 (U6)";
        case V3_ADDR_TPS55288: return "TPS55288 (U5)";
        case V3_ADDR_DISPLAY: return "SSD1306 display (Qwiic)";
        default: return "unknown (Qwiic?)";
    }
}

static int v3ScanMain() {
    int n = 0;
    Serial.print("Main I2C (GPIO41/40):");
    for (uint8_t a = 1; a < 127; a++) {
        if (v3Probe(Wire, a)) {
            Serial.printf(" 0x%02X %s;", a, v3DeviceName(a));
            n++;
        }
    }
    Serial.printf(" %d found (expected 0x23, 0x41, 0x74)\n", n);
    return n;
}

// --- LED rail (TPS55288 U5): guarded bring-up mode ---
// Follows siebenuhr-controller-hw docs/design/firmware-notes.md (rules 1, 3, 6, 9, 10, 11, 12, 17)
// and led-power.md §7's enable sequence. Bring-up limits, far below the 9 A design budget:
// 1.0 A output on a 5 V source (USB without 15 V), 2.0 A from 9 V up (PD 15 V or DC).
#define V3_RAIL_REF 0x3D3            // INTFB = 00: 5.10 V (led-power.md §2.5; firmware maximum 0x3DD)
#define V3_RAIL_ILIM_5V_DA 10        // output limit, 0.1 A steps: 1.0 A
#define V3_RAIL_ILIM_HV_DA 20        // 2.0 A
#define V3_RAIL_FASTLED_MA_5V 600    // FastLED's power cap at 5 V
#define V3_RAIL_FASTLED_MA_HV 1500

static bool v3RailOn = false;
static uint8_t v3RailIlimDa = 0;
static float v3RailVinStart = 0;
static uint32_t v3RailLastCheck = 0;
static uint32_t v3RailLastPrint = 0;
static uint32_t v3RailLowSince = 0;

static void v3RailOff(const char *why) {
    bool ok = false;
    for (int i = 0; i < 3 && !ok; i++) ok = v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x06, 0x30);
    bool wasOn = v3RailOn;
    v3RailOn = false;
    v3RailLowSince = 0;
    Serial.printf("LED rail OFF: %s%s%s\n", why, ok ? "" : " (06h write FAILED: converter unpowered?)",
                  wasOn ? "" : " (it was already off)");
}

static void v3RailShutdownHandler() {  // esp_restart(): rule 11, OE off before a planned restart
    v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x06, 0x30);
}

static bool v3RailCheckReg(uint8_t reg, uint8_t want) {
    uint8_t got = 0;
    if (!v3ReadReg8(Wire, V3_ADDR_TPS55288, reg, got) || got != want) {
        Serial.printf("LED rail: %02Xh reads 0x%02X, expected 0x%02X\n", reg, got, want);
        return false;
    }
    return true;
}

// Returns the FastLED power cap in mA (at 5 V), or 0 if the rail did not come on.
static uint32_t v3RailOnGuarded() {
    if (v3RailOn) {
        Serial.println("LED rail: already on.");
        return 0;
    }
    V3Analog a = v3ReadAnalog();
    Serial.printf("LED rail: VIN %.2f V, NTC %.1f C, EFUSE_FLT %s\n", a.vin, a.ntcC,
                  digitalRead(V3_EFUSE_FLT_PIN) ? "ok" : "LOW");
    if (a.vin < 4.6f) { Serial.println("LED rail: refused, VIN below 4.6 V."); return 0; }
    if (!digitalRead(V3_EFUSE_FLT_PIN)) { Serial.println("LED rail: refused, eFuse fault."); return 0; }
    if (isnan(a.ntcC) || a.ntcC > 50.0f) { Serial.println("LED rail: refused, NTC unreadable or above 50 C."); return 0; }
    uint8_t mode = 0, status = 0;
    if (!v3ReadReg8(Wire, V3_ADDR_TPS55288, 0x06, mode)) { Serial.println("LED rail: refused, TPS55288 not answering."); return 0; }
    if (mode & 0x80) { v3RailOff("OE was already on: turned off, not starting"); return 0; }
    v3ReadReg8(Wire, V3_ADDR_TPS55288, 0x07, status);  // clears STATUS
    bool hv = a.vin >= 9.0f;
    v3RailIlimDa = hv ? V3_RAIL_ILIM_HV_DA : V3_RAIL_ILIM_5V_DA;

    // led-power.md §7: internal feedback first (never INTFB != 00), then REF, then the limit, then OE.
    bool ok = v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x04, 0x00) && v3RailCheckReg(0x04, 0x00);
    ok = ok && v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x00, V3_RAIL_REF & 0xFF)
            && v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x01, V3_RAIL_REF >> 8)  // 01h loads the DAC
            && v3RailCheckReg(0x00, V3_RAIL_REF & 0xFF) && v3RailCheckReg(0x01, V3_RAIL_REF >> 8);
    ok = ok && v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x02, 0x80 | v3RailIlimDa)
            && v3RailCheckReg(0x02, 0x80 | v3RailIlimDa);
    if (!ok) { v3RailOff("a register did not take, not starting"); return 0; }
    v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x05, 0xA0);  // OCP_MASK = 0 while turning on
    Serial.printf("LED rail: REF 0x%03X (5.10 V), INTFB 00, limit %.1f A; OE on\n", V3_RAIL_REF, v3RailIlimDa * 0.1f);
    v3RailOn = true;
    v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x06, 0xB0);  // OE = 1, HICCUP = 1, DISCHG = 1; soft start 4 ms
    delay(10);
    v3WriteReg8(Wire, V3_ADDR_TPS55288, 0x05, 0xE0);
    delay(320);  // two INA226 results (64x averaging, about 141 ms each)
    float busV = 0, shuntUv = 0, mA = 0;
    if (!v3Ina226Read(busV, shuntUv, mA)) { v3RailOff("INA226 not answering"); return 0; }
    if (!v3ReadReg8(Wire, V3_ADDR_TPS55288, 0x06, mode) || !(mode & 0x80)) { v3RailOff("OE dropped during start"); return 0; }
    Serial.printf("LED rail: %.3f V, %.0f mA\n", busV, mA);
    if (busV < 4.9f || busV > 5.25f) { v3RailOff("rail outside 4.90-5.25 V after start"); return 0; }
    v3RailVinStart = v3ReadAnalog().vin;
    v3RailLastCheck = v3RailLastPrint = millis();
    Serial.println("LED rail ON. 'o' turns it off. Status every 2 s while on.");
    return hv ? V3_RAIL_FASTLED_MA_HV : V3_RAIL_FASTLED_MA_5V;
}

// Call every loop pass: checks every 150 ms, turns the rail off on anything unexpected.
static void v3RailWatch() {
    if (!v3RailOn || millis() - v3RailLastCheck < 150) return;
    v3RailLastCheck = millis();
    uint8_t mode = 0;
    bool answered = v3ReadReg8(Wire, V3_ADDR_TPS55288, 0x06, mode);
    if (!answered) answered = v3ReadReg8(Wire, V3_ADDR_TPS55288, 0x06, mode);  // rule 14: one retry on NACK
    if (!answered) { v3RailOff("TPS55288 stopped answering (EN low: UV or OVP cut-off)"); return; }
    if (!(mode & 0x80)) {
        v3RailOn = false;
        Serial.printf("LED rail OFF: found OE = 0 (06h = 0x%02X): converter reset by a UV/OVP cut-off (rule 4)\n", mode);
        return;
    }
    if (!digitalRead(V3_PWR_INT_PIN)) {
        uint8_t st = 0;
        v3ReadReg8(Wire, V3_ADDR_TPS55288, 0x07, st);
        Serial.printf("LED rail: PWR_INT low, STATUS 07h = 0x%02X (bit7 SCP, bit6 OCP, bit5 OVP)\n", st);
        if (st & 0xE0) { v3RailOff("converter flagged SCP/OCP/OVP"); return; }
    }
    float busV = 0, shuntUv = 0, mA = 0;
    if (!v3Ina226Read(busV, shuntUv, mA)) { v3RailOff("INA226 stopped answering"); return; }
    if (busV > 5.35f) { v3RailOff("rail above 5.35 V"); return; }
    if (busV < 4.3f) {  // rule 12: soft short, below 4.3 V for 100 ms
        if (!v3RailLowSince) v3RailLowSince = millis();
        else if (millis() - v3RailLowSince >= 100) { v3RailOff("rail below 4.3 V for 100 ms (soft short or overload)"); return; }
    } else {
        v3RailLowSince = 0;
    }
    V3Analog a = v3ReadAnalog();
    if (a.vin < 4.6f || a.vin < 0.9f * v3RailVinStart) { v3RailOff("VIN sagged more than 10 % or below 4.6 V (rule 3)"); return; }
    if (isnan(a.ntcC) || a.ntcC > 60.0f) { v3RailOff("NTC above 60 C or unreadable (rule 6)"); return; }
    if (millis() - v3RailLastPrint >= 2000) {
        v3RailLastPrint = millis();
        Serial.printf("RAIL %.3f V %.0f mA (limit %.1f A) | VIN %.2f V | USB_ILM %.2f A | DC_ILM %.2f A | NTC %.1f C\n",
                      busV, mA, v3RailIlimDa * 0.1f, a.vin, a.usbA, a.dcA, a.ntcC);
    }
}

static const char *v3ResetReason() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: return "POWERON";
        case ESP_RST_EXT: return "EXT (RESET pin)";
        case ESP_RST_SW: return "SW";
        case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "INT_WDT";
        case ESP_RST_TASK_WDT: return "TASK_WDT";
        case ESP_RST_WDT: return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_SDIO: return "SDIO";
        default: {
            // esp_reset_reason() doesn't name every cause (e.g. a reset over USB): give the ROM's code,
            // as in the boot log's "rst:0x.."
            static char buf[40];
            snprintf(buf, sizeof(buf), "other (ROM rst:0x%02X)", (unsigned)esp_rom_get_reset_reason(0));
            return buf;
        }
    }
}

#endif  // BOARD_V3
