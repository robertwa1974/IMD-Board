// IMD board firmware (STM32G0B1KB on the PCB, HV side). Pin map: DESIGN_NOTES.md "MCU pin map".
// Also builds for a Nucleo-G031K8 (no CAN) and a Nucleo-G0B1RE (CAN) for bench tests.
//
// Loop: ADS1220 round-robin VBUS / VE / VKE (single-shot, 90 SPS) -> imd::Monitor -> R0 switches,
// MHS PWM, OKHS / IMD_OK. The independent watchdog resets the MCU if the loop stalls; reset
// releases every output low.
//
// UART (PA2/PA3, through the ISO7721 to the stacking header; on a Nucleo: the ST-Link USB port):
//   every 500 ms  "$IMD,..." status frame for the economizer (lib/imd_core/imd_proto.h)
//   every 1 s     "# IMD ..." human status line (LOG OFF to silence it)
//   replies       plain text
// CAN (FDCAN1 PB8/PB9 through the ISO1042, G0B1 only): Bender iso165C-compatible messages
//   (lib/imd_core/imd_iso165.h), 500 kbit/s by default.
// Commands, one per line:
//   LOG ON | LOG OFF  human status line on / off (frames are always sent)
//   CFG               show the settings
//   CFG CONT1|CONT2 HIGH|LOW   active level of the contactor inputs (stand-alone J2 wiring)
//   CFG ERR <n>/V | <n>k       error threshold (OKHS): ohms per volt of VBUS, or fixed kOhm
//   CFG WARN <n>/V | <n>k      warning threshold (status only)
//   CFG MEAN <1..20>           iso165C mean factor: low cycles in a row before a trip (max 4)
//   CFG CAN OFF|250|500        CAN bit rate (kbit/s) or off
//   CFG CAN DETAIL ON|OFF      extra 0x38 frame (Rp, Rn, VBUS, diag)
//   CAL               show the stored calibration
//   CAL GAIN <volts>  E and KE tied to HV+, <volts> = HV+ to HV- read on a meter
//   CAL BRIDGE <ohms> known resistor from HV+ to the floating E/KE node (k / M suffix allowed)
//   CAL ABORT         stop a running step
//   CAL CLEAR         forget the calibration (back to nominal values)
// While a CAL step runs the board is NOT monitoring: MHS shows device error (40 Hz), OKHS/IMD_OK low.
#include <Arduino.h>
#include <SPI.h>
#include <IWatchdog.h>
#include <stdlib.h>
#include <string.h>
#include <EEPROM.h>   // STM32duino flash emulation; the buffered API below avoids one erase per byte
#include "ads1220.h"
#include "can_bus.h"
#include "imd_cal.h"
#include "imd_iso165.h"
#include "imd_monitor.h"
#include "imd_proto.h"

#if defined(FDCAN1)
#define IMD_HAS_CAN 1
#else
#define IMD_HAS_CAN 0
#endif

namespace pins {
constexpr uint32_t VISO_MON = PA0;
constexpr uint32_t ADC_CS = PA4, ADC_SCK = PA5, ADC_MISO = PA6, ADC_MOSI = PA7, ADC_DRDY = PB0;
constexpr uint32_t R0P_EN = PB1, R0N_EN = PB2;
constexpr uint32_t MHS = PA8;  // TIM1_CH1
constexpr uint32_t OKHS = PA11, IMD_OK = PA12;
constexpr uint32_t CONT1 = PB4, CONT2 = PB5, INHIBIT = PB6;
constexpr uint32_t LED_HB = PB7;
// CAN_RX = PB8, CAN_TX = PB9 (FDCAN1, AF3) - set up in can_bus.cpp
}  // namespace pins

// Sense divider: 4 x 1.2 MOhm over 18 kOhm (all three channels identical; calibration trims it).
constexpr float kDivGain = (4.8e6f + 18.0e3f) / 18.0e3f;
constexpr uint32_t kAdcTimeoutMs = 50;      // 90 SPS single-shot is ~11 ms
constexpr uint32_t kMhsTickHz = 100000;     // PWM timer tick: 10 Hz = 10000 ticks (16-bit OK)
constexpr uint32_t kAvddPeriodMs = 10000;   // ADC supply check interval
constexpr float kAvddMin = 3.0f, kAvddMax = 3.6f;   // LP5907 3.3 V

enum class Mode : uint8_t { Run, CalGain, CalBridge };

static Ads1220 adc(SPI, pins::ADC_CS, pins::ADC_DRDY);
static imd::Calibration cal;
static imd::Monitor monitor;
static imd::GainCal gainCal;
static imd::BridgeCal bridgeCal;
static Mode mode = Mode::Run;
static HardwareTimer* mhsTimer = nullptr;
static imd::PwmCmd mhsNow;
static bool adcOk = false;
static bool adcFaultSeen = false;   // last sample set failed (cleared by the next good one)
static bool avddBad = false;
static float avddV = 0.0f;
static bool wdtReset = false;       // the last reset came from the watchdog
static bool settingsBad = false;    // stored settings record was corrupt
static bool inhibitIn = false;      // INHIBIT input level (for the CAN status)
#if IMD_HAS_CAN
static iso165::Server isoSrv;
#endif

// ---------------------------------------------------------------- outputs

static void applyMhs(const imd::PwmCmd& c) {
  if (c == mhsNow) return;
  mhsNow = c;
  if (c.freqHz == 0) {
    mhsTimer->setCaptureCompare(1, 0, TICK_COMPARE_FORMAT);  // PWM1 with CCR = 0: constantly low
    return;
  }
  const uint32_t period = kMhsTickHz / c.freqHz;
  mhsTimer->setOverflow(period, TICK_FORMAT);
  mhsTimer->setCaptureCompare(1, (uint32_t)(period * c.dutyPct / 100.0f + 0.5f), TICK_COMPARE_FORMAT);
}

// Latched if anything ever asks for both R0 switches at once (the state machine never does).
static bool r0Interlock = false;

static void setR0(bool p, bool n) {
  // Interlock: never both on. Not dangerous (~0.45 mA through 2 x R0), but every reading taken
  // like that is meaningless, so it latches a device error until reset.
  if (p && n) {
    p = n = false;
    if (!r0Interlock) Serial.println("R0 INTERLOCK: both switches requested - device error until reset");
    r0Interlock = true;
  }
  // Break before make.
  if (!p) digitalWrite(pins::R0P_EN, LOW);
  if (!n) digitalWrite(pins::R0N_EN, LOW);
  if (p) digitalWrite(pins::R0P_EN, HIGH);
  if (n) digitalWrite(pins::R0N_EN, HIGH);
}

static bool logOn = true;      // human "# IMD ..." line; the $IMD frames are always sent
static bool okDriven = false;  // what OKHS / IMD_OK actually show (for the status frame)

static void setOk(bool ok) {
  okDriven = ok;
  digitalWrite(pins::OKHS, ok ? HIGH : LOW);
  digitalWrite(pins::IMD_OK, ok ? HIGH : LOW);
}

// ---------------------------------------------------------------- flash storage
// One 2 kB page (EEPROM emulation): calibration at offset 0, settings at offset 64.

static void loadCal() {
  eeprom_buffer_fill();
  uint8_t* p = reinterpret_cast<uint8_t*>(&cal);
  for (uint32_t i = 0; i < sizeof cal; i++) p[i] = eeprom_buffered_read_byte(i);
  if (!imd::calValid(cal)) cal = imd::Calibration();   // erased / corrupt: nominal values, flags 0
}

static void saveCal() {
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&cal);
  for (uint32_t i = 0; i < sizeof cal; i++) eeprom_buffered_write_byte(i, p[i]);
  eeprom_buffer_flush();   // one page erase + write (~tens of ms, well inside the watchdog)
}

// User settings. CONT1/CONT2 can be inverted for a low-side VCU output (pulled up to 12 V
// externally: low = on). INHIBIT is deliberately not invertible: inverted and left unwired it
// would stop all measuring. Stacked on the economizer both must stay "high".
struct Settings {
  static constexpr uint32_t kMagic = 0x53444D49;  // "IMDS"
  uint32_t magic = kMagic;
  uint8_t invert = 0;          // bit 0 CONT1, bit 1 CONT2
  uint8_t canKbps = 0;         // 0 off, 1 = 250, 2 = 500
  uint8_t canDetail = 0;       // 0x38 frame on / off
  uint8_t mean = 2;            // trip cycles
  uint16_t errOhmPerV = 150, warnOhmPerV = 500;   // see imd_monitor.h responseOhmPerV
  uint16_t errK = 0, warnK = 0;   // fixed thresholds in kOhm; 0 = use the ohm-per-volt values
  uint32_t crc = 0;
};
static Settings set;
constexpr uint32_t kSetOffset = 64;
static_assert(sizeof(imd::Calibration) <= kSetOffset, "calibration record overlaps the settings");

static Settings defaultSettings() {
  Settings s;
  s.canKbps = IMD_HAS_CAN ? 2 : 0;
  return s;
}

static bool settingsSane(const Settings& s) {
  return s.invert <= 3 && s.canKbps <= 2 && s.canDetail <= 1 && s.mean >= 1 && s.mean <= 20 &&
         s.errOhmPerV >= 50 && s.errOhmPerV <= 2000 && s.warnOhmPerV >= 50 && s.warnOhmPerV <= 5000 &&
         (s.errK == 0 || (s.errK >= 30 && s.errK <= 1000)) &&
         (s.warnK == 0 || (s.warnK >= 40 && s.warnK <= 2000));
}

static void loadSettings() {
  uint8_t raw[sizeof(Settings)];
  for (uint32_t i = 0; i < sizeof raw; i++) raw[i] = eeprom_buffered_read_byte(kSetOffset + i);   // after loadCal's fill
  Settings s;
  memcpy(&s, raw, sizeof s);
  if (s.magic == Settings::kMagic && s.crc == imd::crc32(&s, offsetof(Settings, crc)) && settingsSane(s)) {
    set = s;
    return;
  }
  set = defaultSettings();
  // Firmware v1 record ("IMDI": magic, invert, 3 pad, crc): keep the input polarity.
  uint32_t magic, crc;
  memcpy(&magic, raw, 4);
  memcpy(&crc, raw + 8, 4);
  if (magic == 0x49444D49 && crc == imd::crc32(raw, 8) && raw[4] <= 3) {
    set.invert = raw[4];
    return;
  }
  // Anything other than an erased page means the record was damaged.
  settingsBad = magic != 0xFFFFFFFFu;
}

static void saveSettings() {
  set.crc = imd::crc32(&set, offsetof(Settings, crc));
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&set);
  for (uint32_t i = 0; i < sizeof set; i++) eeprom_buffered_write_byte(kSetOffset + i, p[i]);
  eeprom_buffer_flush();
  settingsBad = false;
}

static imd::Config buildConfig() {
  imd::Config c = imd::applyCal(imd::Config(), cal);
  c.responseOhmPerV = set.errOhmPerV;
  c.warnOhmPerV = set.warnOhmPerV;
  c.errAbsOhm = set.errK * 1000.0f;
  c.warnAbsOhm = set.warnK * 1000.0f;
  c.tripCycles = iso165::tripCyclesForMean(set.mean);
  return c;
}

static void restartMonitor() { monitor = imd::Monitor(buildConfig()); }
static void applySettings() { monitor.setConfig(buildConfig()); }   // keeps the measurement

static uint32_t canBitrate() { return set.canKbps == 1 ? 250000 : set.canKbps == 2 ? 500000 : 0; }

static void startCan() {
#if IMD_HAS_CAN
  canbus::end();
  if (set.canKbps && !canbus::begin(canBitrate(), iso165::kIdRequest))
    Serial.println("CAN start FAILED (clock / bit rate)");
#endif
}

static void showSettings() {
  char e[12], w[12];
  if (set.errK) snprintf(e, sizeof e, "%uk", set.errK); else snprintf(e, sizeof e, "%u/V", set.errOhmPerV);
  if (set.warnK) snprintf(w, sizeof w, "%uk", set.warnK); else snprintf(w, sizeof w, "%u/V", set.warnOhmPerV);
  Serial.printf("CFG CONT1=%s CONT2=%s INHIBIT=HIGH ERR=%s WARN=%s MEAN=%u (trips after %u) CAN=%s DETAIL=%s%s\n",
                (set.invert & 1) ? "LOW" : "HIGH", (set.invert & 2) ? "LOW" : "HIGH", e, w, set.mean,
                iso165::tripCyclesForMean(set.mean),
                !IMD_HAS_CAN ? "n/a" : set.canKbps == 1 ? "250" : set.canKbps == 2 ? "500" : "OFF",
                set.canDetail ? "ON" : "OFF", settingsBad ? " (stored settings were corrupt: defaults)" : "");
}

// ---------------------------------------------------------------- serial helpers (integer printf only)

// Ohms -> "1234k" / "inf" for the status line.
static const char* kohm(float ohms, char* buf) {
  if (isinf(ohms) || ohms > 1e9f) return "inf";
  snprintf(buf, 12, "%luk", (unsigned long)(ohms / 1000.0f + 0.5f));
  return buf;
}

static long ppm(float gain) { return lroundf((gain - 1.0f) * 1e6f); }

static void showCal() {
  Serial.printf("CAL steps=%s%s gain_ppm vbus=%+ld ve=%+ld vke=%+ld r0=%lu rdiv=%lu %s\n",
                (cal.flags & imd::Calibration::kGain) ? "G" : "-",
                (cal.flags & imd::Calibration::kBridge) ? "B" : "-",
                ppm(cal.gVbus), ppm(cal.gVe), ppm(cal.gVke),
                (unsigned long)lroundf(cal.r0), (unsigned long)lroundf(cal.rdiv),
                cal.flags ? "" : "(nominal values: run CAL GAIN, then CAL BRIDGE)");
}

static void endCal(const imd::CalResult& r) {
  setR0(false, false);
  if (r.ok) saveCal();
  Serial.printf("CAL %s: %s\n", r.ok ? "OK" : "FAILED", r.msg);
  showCal();
  mode = Mode::Run;
  restartMonitor();
}

// Minimal decimal parser ("250", "250.3"): newlib's strtof costs ~20 kB of a 64 kB part.
// Returns the value and leaves *s after the number; 0 if there is no number.
static float parseNum(const char** s) {
  const char* p = *s;
  while (*p == ' ') p++;
  float v = 0.0f, scale = 0.0f;
  bool any = false;
  for (; *p; p++) {
    if (*p >= '0' && *p <= '9') {
      any = true;
      if (scale == 0.0f) {
        v = v * 10.0f + (float)(*p - '0');
      } else {
        v += (float)(*p - '0') * scale;
        scale *= 0.1f;
      }
    } else if (*p == '.' && scale == 0.0f) {
      scale = 0.1f;
    } else {
      break;
    }
  }
  *s = p;
  return any ? v : 0.0f;
}

// "1000000", "1000k", "1M", "1.002M" -> ohms; 0 on error.
static float parseOhms(const char* s) {
  float v = parseNum(&s);
  if (*s == 'k' || *s == 'K') v *= 1e3f;
  else if (*s == 'M') v *= 1e6f;
  return v;
}

// "CFG ERR 150/V" or "CFG ERR 250k". Returns false on a bad value.
static bool parseThreshold(const char* a, bool warn) {
  const float v = parseNum(&a);
  const uint32_t n = (uint32_t)(v + 0.5f);
  if (a[0] == '/' && (a[1] == 'V' || a[1] == 'v') && !a[2]) {
    if (warn ? (n < 50 || n > 5000) : (n < 50 || n > 2000)) return false;
    (warn ? set.warnOhmPerV : set.errOhmPerV) = (uint16_t)n;
    (warn ? set.warnK : set.errK) = 0;
    return true;
  }
  if ((a[0] == 'k' || a[0] == 'K') && !a[1]) {
    if (warn ? (n < iso165::kWrnThrMin || n > iso165::kWrnThrMax)
             : (n < iso165::kErrThrMin || n > iso165::kErrThrMax))
      return false;
    (warn ? set.warnK : set.errK) = (uint16_t)n;
    return true;
  }
  return false;
}

static void cfgCommand(const char* line) {
  const char* a = line + 3;
  while (*a == ' ') a++;
  bool ok = true, can = false;
  if (!*a) {
    showSettings();
    return;
  } else if (!strncmp(a, "CONT1 ", 6) || !strncmp(a, "CONT2 ", 6)) {
    const uint8_t bit = a[4] == '1' ? 1 : 2;
    if (!strcmp(a + 6, "LOW")) set.invert |= bit;
    else if (!strcmp(a + 6, "HIGH")) set.invert &= (uint8_t)~bit;
    else ok = false;
  } else if (!strncmp(a, "ERR ", 4)) {
    ok = parseThreshold(a + 4, false);
  } else if (!strncmp(a, "WARN ", 5)) {
    ok = parseThreshold(a + 5, true);
  } else if (!strncmp(a, "MEAN ", 5)) {
    const char* q = a + 5;
    const uint32_t n = (uint32_t)parseNum(&q);
    ok = !*q && n >= 1 && n <= 20;
    if (ok) set.mean = (uint8_t)n;
  } else if (!strcmp(a, "CAN DETAIL ON") || !strcmp(a, "CAN DETAIL OFF")) {
    set.canDetail = a[12] == 'N';
  } else if (!strcmp(a, "CAN OFF") || !strcmp(a, "CAN 250") || !strcmp(a, "CAN 500")) {
    set.canKbps = a[4] == 'O' ? 0 : a[4] == '2' ? 1 : 2;
    can = true;
  } else {
    ok = false;
  }
  if (!ok) {
    Serial.println("? CFG | CFG CONT1|CONT2 HIGH|LOW | CFG ERR|WARN <n>/V|<n>k | CFG MEAN <1-20> | "
                   "CFG CAN OFF|250|500 | CFG CAN DETAIL ON|OFF");
    return;
  }
  saveSettings();
  applySettings();
  if (can) startCan();
  showSettings();
}

static void command(char* line) {
  // Upper-case the command words only; the argument keeps its case ("k" vs "M" suffix).
  for (char* c = line; *c && !(*c >= '0' && *c <= '9'); c++)
    if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
  char* arg = strchr(line, ' ');
  if (!strncmp(line, "CFG", 3)) {
    cfgCommand(line);
    return;
  }
  if (!strcmp(line, "LOG ON") || !strcmp(line, "LOG OFF")) {
    logOn = line[5] == 'N';
    Serial.println(logOn ? "LOG on" : "LOG off (frames continue)");
    return;
  }
  if (strncmp(line, "CAL", 3) != 0) {
    Serial.println("? commands: LOG ON|OFF | CFG ... | CAL | CAL GAIN <V> | CAL BRIDGE <ohms> | CAL ABORT | CAL CLEAR");
    return;
  }
  while (arg && *arg == ' ') arg++;
  if (!arg || !*arg) {
    showCal();
  } else if (strncmp(arg, "GAIN", 4) == 0) {
    const char* p = arg + 4;
    const float v = parseNum(&p);
    gainCal.start(v);
    mode = Mode::CalGain;
    Serial.println("CAL GAIN running (~4 s): E and KE must be tied to HV+");
  } else if (strncmp(arg, "BRIDGE", 6) == 0) {
    char* p = arg + 6;
    while (*p == ' ') p++;
    bridgeCal.start(parseOhms(p), imd::applyCal(imd::Config(), cal));
    mode = Mode::CalBridge;
    Serial.println("CAL BRIDGE running (~10-30 s): Rcal from HV+ to E/KE, nothing else connected");
  } else if (strncmp(arg, "ABORT", 5) == 0) {
    if (mode != Mode::Run) {
      imd::CalResult r;
      r.msg = "aborted";
      endCal(r);
    }
  } else if (strncmp(arg, "CLEAR", 5) == 0) {
    cal = imd::Calibration();
    imd::calSeal(&cal);
    saveCal();
    restartMonitor();
    Serial.println("CAL cleared");
    showCal();
  } else {
    Serial.println("? CAL GAIN <V> | CAL BRIDGE <ohms> | CAL ABORT | CAL CLEAR");
  }
}

static void pollSerial() {
  static char buf[48];
  static uint8_t n = 0;
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (n) {
        buf[n] = 0;
        command(buf);
        n = 0;
      }
    } else if (n < sizeof buf - 1) {
      buf[n++] = c;
    }
  }
}

// ---------------------------------------------------------------- status: diag word, frame, CAN

static bool canMeasOff() {
#if IMD_HAS_CAN
  return !isoSrv.measurementEnabled();
#else
  return false;
#endif
}

static uint16_t diagWord() {
  const imd::Status& s = monitor.status();
  uint16_t d = 0;
  if (!adcOk || adcFaultSeen) d |= imdproto::kDiagAdc;
  if (avddBad) d |= imdproto::kDiagAdcSupply;
  if (s.visoBad) d |= imdproto::kDiagViso;
  if (s.noHv && !(d & (imdproto::kDiagAdc | imdproto::kDiagAdcSupply))) d |= imdproto::kDiagNoHv;
  if (s.badCount > 0) d |= imdproto::kDiagBridge;
  if (r0Interlock) d |= imdproto::kDiagInterlock;
  if (s.earthCount > 0 || s.mode == imd::MhsMode::EarthFault) d |= imdproto::kDiagEarth;
  if ((cal.flags & (imd::Calibration::kGain | imd::Calibration::kBridge)) !=
      (imd::Calibration::kGain | imd::Calibration::kBridge))
    d |= imdproto::kDiagNoCal;
  if (s.stale) d |= imdproto::kDiagStale;
  if (wdtReset) d |= imdproto::kDiagWdtReset;
  if (settingsBad) d |= imdproto::kDiagSettings;
#if IMD_HAS_CAN
  if (set.canKbps && (!canbus::available() || canbus::faulty())) d |= imdproto::kDiagCan;
#endif
  if (canMeasOff()) d |= imdproto::kDiagMeasOff;
  return d;
}

static imdproto::Mode protoMode(imd::MhsMode m) {
  switch (m) {
    case imd::MhsMode::Off:            return imdproto::Mode::Off;
    case imd::MhsMode::Normal:         return imdproto::Mode::Normal;
    case imd::MhsMode::Undervoltage:   return imdproto::Mode::Undervoltage;
    case imd::MhsMode::SpeedStartGood: return imdproto::Mode::SstGood;
    case imd::MhsMode::SpeedStartBad:  return imdproto::Mode::SstBad;
    case imd::MhsMode::DeviceError:    return imdproto::Mode::DeviceError;
    case imd::MhsMode::EarthFault:     return imdproto::Mode::EarthFault;
  }
  return imdproto::Mode::DeviceError;
}

static void sendFrame() {
  static uint8_t seq = 0;
  const imd::Status& s = monitor.status();
  imdproto::Frame f;
  f.seq = seq++;
  f.ok = okDriven;
  // Report what MHS actually shows: calibration and the interlock override the monitor.
  if (mode != Mode::Run) {
    f.state = imdproto::State::Calibrating;
    f.mode = imdproto::Mode::DeviceError;
  } else if (r0Interlock) {
    f.state = imdproto::State::Interlock;
    f.mode = imdproto::Mode::DeviceError;
  } else {
    f.state = s.stale ? imdproto::State::Degraded : imdproto::State::Ok;
    // Stale: MHS shows device error and OKHS is low (imd_monitor.h staleMs).
    f.mode = s.stale ? imdproto::Mode::DeviceError : protoMode(s.mode);
  }
  if (s.haveResult) {
    f.rpK = imdproto::ohmsToField(s.rp);
    f.rnK = imdproto::ohmsToField(s.rn);
  }
  f.vbusDv = s.vbus > 0.0f ? (uint32_t)(s.vbus * 10.0f + 0.5f) : 0;
  f.ageS = s.ageMs / 1000;
  f.flags = (s.systemScope ? imdproto::kSystemScope : 0) | (s.lastSettled ? imdproto::kSettled : 0) |
            (s.lastRelaxed ? imdproto::kRelaxed : 0) |
            (s.phase == imd::Phase::Inhibited ? imdproto::kInhibited : 0) |
            ((cal.flags & imd::Calibration::kGain) ? imdproto::kCalGain : 0) |
            ((cal.flags & imd::Calibration::kBridge) ? imdproto::kCalBridge : 0) |
            (s.haveResult ? imdproto::kHaveResult : 0) |
            (s.haveResult && s.insWarn ? imdproto::kWarning : 0);
  f.diag = diagWord();
  char buf[imdproto::kMaxLine];
  if (imdproto::format(f, buf, sizeof buf)) Serial.write(buf);
}

#if IMD_HAS_CAN
static iso165::Snapshot snapshot() {
  const imd::Status& s = monitor.status();
  const imd::Config& c = monitor.config();
  iso165::Snapshot n;
  n.haveResult = s.haveResult;
  n.stale = s.stale;
  n.insFault = !s.insOk;
  n.insWarn = s.insWarn;
  n.earthFault = s.mode == imd::MhsMode::EarthFault;
  n.systemFailure = r0Interlock || !adcOk || adcFaultSeen || avddBad ||
                    (s.mode == imd::MhsMode::DeviceError && !s.noHv);
  n.calibrating = mode != Mode::Run;
  n.firstCycle = s.cycles == 0;
  n.inhibited = inhibitIn;
  n.riso = s.riso;
  n.rp = s.rp;
  n.rn = s.rn;
  n.vbus = s.vbus;
  n.cycles = s.cycles;
  n.diag = diagWord();
  n.errThrOhm = c.errThreshold(s.vbus);
  n.warnThrOhm = c.warnThreshold(s.vbus);
  n.mean = set.mean;   // as set; the effective trip count is capped
  return n;
}

static void serviceCan() {
  const uint32_t now = millis();
  canbus::poll(now);
  if (!canbus::available()) return;

  uint16_t id;
  uint8_t d[8], len;
  for (uint8_t i = 0; i < 4 && canbus::receive(&id, d, &len); i++) {
    if (id != iso165::kIdRequest) continue;
    iso165::Settings cs;
    cs.errThrK = set.errK;
    cs.warnThrK = set.warnK;
    cs.mean = set.mean;
    const iso165::Frame r = isoSrv.handle(d, len, snapshot(), &cs);
    canbus::send(r.id, r.data, r.len);
    if (isoSrv.takeSettingsChanged() &&
        (cs.errThrK != set.errK || cs.warnThrK != set.warnK || cs.mean != set.mean)) {
      // Saved only when a value really changes, so a node that repeats its settings at every
      // start-up does not wear the flash page.
      set.errK = cs.errThrK;
      set.warnK = cs.warnThrK;
      set.mean = cs.mean;
      saveSettings();
      applySettings();
    }
    if (isoSrv.takeReset()) {
      const uint32_t t0 = millis();
      while (millis() - t0 < 20) {}   // let the response go out
      NVIC_SystemReset();
    }
    isoSrv.takeSelfTest();   // acknowledged and counted only; see imd_iso165.h
  }

  static uint32_t tInfo = 0;
  if (now - tInfo >= 1000) {
    tInfo = now;
    const iso165::Snapshot s = snapshot();
    const iso165::Frame f = isoSrv.info(s);
    canbus::send(f.id, f.data, f.len);
    if (set.canDetail) {
      const iso165::Frame g = isoSrv.detail(s);
      canbus::send(g.id, g.data, g.len);
    }
  }
}
#endif

// ---------------------------------------------------------------- setup / loop

static float readViso() {
  return analogRead(pins::VISO_MON) * (3.3f / 4095.0f) * 2.0f;  // 10k/10k divider
}

void setup() {
  // Everything off first: switches open, outputs "not OK".
  pinMode(pins::R0P_EN, OUTPUT);
  pinMode(pins::R0N_EN, OUTPUT);
  setR0(false, false);
  pinMode(pins::OKHS, OUTPUT);
  pinMode(pins::IMD_OK, OUTPUT);
  setOk(false);
  pinMode(pins::LED_HB, OUTPUT);
  pinMode(pins::CONT1, INPUT);
  pinMode(pins::CONT2, INPUT);
  pinMode(pins::INHIBIT, INPUT);
  analogReadResolution(12);

  mhsTimer = new HardwareTimer(TIM1);
  mhsTimer->setPrescaleFactor(mhsTimer->getTimerClkFreq() / kMhsTickHz);
  mhsTimer->setMode(1, TIMER_OUTPUT_COMPARE_PWM1, pins::MHS);
  mhsTimer->setOverflow(kMhsTickHz / 10, TICK_FORMAT);
  mhsTimer->setCaptureCompare(1, 0, TICK_COMPARE_FORMAT);
  mhsTimer->resume();

  wdtReset = IWatchdog.isReset(true);
  Serial.begin(115200);
  loadCal();
  loadSettings();
  restartMonitor();
  SPI.setMOSI(pins::ADC_MOSI);
  SPI.setMISO(pins::ADC_MISO);
  SPI.setSCLK(pins::ADC_SCK);
  SPI.begin();
  adcOk = adc.begin();
  Serial.printf("OpenIMD fw %u.%u start%s, ADS1220 %s\n", iso165::kFwMajor, iso165::kFwMinor,
                wdtReset ? " after WATCHDOG reset" : "", adcOk ? "ok" : "NOT RESPONDING");
  showCal();
  showSettings();
  startCan();

  IWatchdog.begin(1000000);  // 1 s
}

void loop() {
  IWatchdog.reload();
  pollSerial();
#if IMD_HAS_CAN
  serviceCan();
#endif

  // ---- ADC round robin: one sample set = VBUS, VE, VKE, VBUS (~45 ms). VBUS is read before and
  // after the chassis channels: their mean is VBUS at the moment of VE/VKE, and their difference
  // tells the monitor that the pack voltage moved during the set. Every 10 s one extra conversion
  // between sets checks the ADC's own supply against its internal reference.
  static const Ads1220::Channel order[4] = {Ads1220::AIN0, Ads1220::AIN1, Ads1220::AIN2, Ads1220::AIN0};
  static float v[4];
  static uint8_t idx = 0;
  static bool busy = false, avddBusy = false;
  static uint32_t tStart = 0, tAvdd = 0, tRetry = 0;
  bool setDone = false;
  bool adcFault = !adcOk;

  if (!adcOk && millis() - tRetry >= 5000) {   // try to bring a dead ADC back
    tRetry = millis();
    adcOk = adc.begin();
    busy = avddBusy = false;
    idx = 0;
  }
  if (adcOk) {
    if (!busy) {
      avddBusy = idx == 0 && millis() - tAvdd >= kAvddPeriodMs;
      adc.start(avddBusy ? Ads1220::AVDD_MON : order[idx]);
      tStart = millis();
      busy = true;
    } else if (adc.ready()) {
      const float x = adc.readVolts();
      busy = false;
      if (avddBusy) {
        avddBusy = false;
        tAvdd = millis();
        avddV = x * 4.0f;
        avddBad = avddV < kAvddMin || avddV > kAvddMax;
      } else {
        v[idx] = x * kDivGain;
        if (++idx == 4) {
          idx = 0;
          setDone = true;
          adcFaultSeen = false;
        }
      }
    } else if (millis() - tStart > kAdcTimeoutMs) {
      busy = avddBusy = false;
      idx = 0;
      adcFault = true;
      adcFaultSeen = true;
    }
  }

  if (setDone || adcFault) {
    imd::Inputs in;
    const float vbusRaw = 0.5f * (v[0] + v[3]);
    // The monitor sees VBUS 0 for an ADC fault or a bad ADC supply -> device error.
    in.vbus = (adcFault || avddBad) ? 0.0f : vbusRaw * cal.gVbus;
    in.vbusDelta = fabsf(v[3] - v[0]) * cal.gVbus;
    in.ve = v[1] * cal.gVe;
    in.vke = v[2] * cal.gVke;
    in.viso = readViso();
    in.cont1 = digitalRead(pins::CONT1) ^ (set.invert & 1);
    in.cont2 = digitalRead(pins::CONT2) ^ ((set.invert >> 1) & 1);
    inhibitIn = digitalRead(pins::INHIBIT);
    // Measurement switched off over CAN acts exactly like the INHIBIT input.
    in.inhibit = inhibitIn || canMeasOff();

    if (mode == Mode::Run) {
      const imd::Outputs out = monitor.step(millis(), in);
      setR0(out.r0p, out.r0n);
      if (r0Interlock) {
        setR0(false, false);
        applyMhs(imd::encodeMhs(imd::MhsMode::DeviceError, 0));
        setOk(false);
      } else {
        applyMhs(out.mhs);
        setOk(out.okhs);
      }
    } else {
      // Calibrating: not monitoring, so report a device error and never "OK".
      applyMhs(imd::encodeMhs(imd::MhsMode::DeviceError, 0));
      setOk(false);
      if (adcFault) {
        imd::CalResult r;
        r.msg = "ADC fault";
        endCal(r);
      } else if (mode == Mode::CalGain) {
        setR0(false, false);
        if (gainCal.add(vbusRaw, v[1], v[2])) endCal(gainCal.finish(&cal));   // raw: before gains
      } else {
        const imd::Outputs out = bridgeCal.step(millis(), in);              // with current gains
        setR0(out.r0p, out.r0n);
        if (bridgeCal.done()) endCal(bridgeCal.finish(&cal));
      }
    }
  }

  // ---- Status frame for the economizer, every 500 ms.
  static uint32_t tFrame = 0;
  if (millis() - tFrame >= 500) {
    tFrame = millis();
    sendFrame();
  }

  // ---- Human status line and heartbeat, once a second.
  static uint32_t tLog = 0;
  static char bufP[12], bufN[12];
  if (millis() - tLog >= 1000) {
    tLog = millis();
    digitalWrite(pins::LED_HB, !digitalRead(pins::LED_HB));
    if (!logOn) return;
    if (mode != Mode::Run) {
      Serial.printf("# CAL %s running, Vbus=%ld\n", mode == Mode::CalGain ? "GAIN" : "BRIDGE",
                    (long)(v[0] * cal.gVbus));
      return;
    }
    const imd::Status& s = monitor.status();
    // state: ok | DEGRADED (no valid reading for 60 s: outputs show device error) | INTERLOCK
    const char* state = r0Interlock ? "INTERLOCK" : s.stale ? "DEGRADED" : "ok";
    Serial.printf("# IMD mode=%s ok=%d warn=%d state=%s age=%lus Rp=%s Rn=%s Vbus=%ld.%01ld fP=%ldppm fN=%ldppm "
                  "scope=%s cyc=%lu settled=%d relaxed=%d restarts=%lu err=%u/%u Cy=%ldnF tau=%ldms avdd=%ldmV diag=%04X cal=%s%s\n",
                  imd::mhsModeName(s.mode), (int)okDriven, (int)(s.haveResult && s.insWarn),
                  state, (unsigned long)(s.ageMs / 1000),
                  kohm(s.rp, bufP), kohm(s.rn, bufN), (long)s.vbus, labs((long)(s.vbus * 10.0f)) % 10,
                  (long)(s.fP * 1e6f), (long)(s.fN * 1e6f),
                  s.systemScope ? "system" : "pack", (unsigned long)s.cycles, (int)s.lastSettled,
                  (int)s.lastRelaxed, (unsigned long)s.transientRestarts,
                  s.badCount, s.earthCount, isnan(s.cy) ? -1L : (long)(s.cy * 1e9f + 0.5f),
                  isnan(s.tauMs) ? -1L : (long)(s.tauMs + 0.5f), (long)(avddV * 1000.0f), diagWord(),
                  (cal.flags & imd::Calibration::kGain) ? "G" : "-",
                  (cal.flags & imd::Calibration::kBridge) ? "B" : "-");
  }
}
