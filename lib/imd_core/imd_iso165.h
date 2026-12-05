// CAN interface emulating the Bender iso165C / iso165C-1 message set (no hardware dependencies).
//
// Source: Bender iso165C manual (CAN protocol chapter), cross-checked against the open-source
// TesLorean IsolationMonitorBender sketch. Classic CAN 2.0A, 11-bit IDs, little-endian words.
//
//   0x37  IMD_Info      IMD -> bus, every 1 s, DLC 6:
//                         b0-1 R_ISO in kOhm (0..50000, 50000 = 50 MOhm or more)
//                         b2-3 IMC_STATUS   b4-5 VIFC_STATUS   (bits below)
//   0x22  IMD_Request   bus -> IMD, DLC 5: b0 command, b1-2 DW1, b3-4 DW2
//   0x23  IMD_Response  IMD -> bus, DLC 5: b0 command echoed, b1-2 DW1, b3-4 DW2
//                         error: b0 0xFF, b1-2 error code, b3 failed command, b4 0
//   0x38  IMD_Detail    IMD -> bus, every 1 s, DLC 8, OFF by default (not an iso165C message):
//                         b0-1 Rp kOhm, b2-3 Rn kOhm (0xFFFF = 65.5 MOhm or more / open,
//                         0xFFFE = no result yet), b4-5 VBUS in 0.1 V, b6-7 diag (imd_proto.h Diag)
//
// What is emulated and what is not:
//   - R_ISO is the lower of Rp and Rn (the value the error threshold is tested against).
//   - Thresholds set over CAN (0x28 / 0x29) are absolute kOhm, like the iso165C. Until one is set
//     the board uses its Ohm-per-volt thresholds and reports their value at the present VBUS.
//   - "Mean factor" (0x2B) sets how many consecutive low cycles trip the error / warning, capped
//     at kMaxTripCycles (the factor is still reported back as set).
//   - Checked against a real client: test_iso165 replays the foxBMS 2 iso165C driver's start-up
//     and running sequence.
//   - Measurement off (0xCB) and opening a virtual HV coupling relay (0xD2) both stop measuring
//     exactly like the INHIBIT input (R0 switches open, last result held, VIFC bit 0 set). The
//     board has no coupling relays: its HV sense strings stay connected (J3 must be unplugged for
//     insulation tests, see DESIGN_NOTES).
//   - Self-test (0x21) is acknowledged and counted but interrupts nothing: the bridge checks itself
//     every cycle (unsolvable cycle, E/KE mismatch, supplies, ADC), see the diag word.
//   - Reset (0xC8) restarts the MCU: outputs drop to "not OK" until the speed-start cycle (~3 s).
//   - HV2 voltage reads 0 (one HV bus only). Factory / password commands are not supported.
// The IR155-style hard-wired outputs (MHS, OKHS, IMD_OK) are unaffected by anything on CAN except
// that a CAN-set error threshold is the threshold OKHS uses.
#pragma once
#include <stdint.h>

namespace iso165 {

constexpr uint16_t kIdRequest = 0x22, kIdResponse = 0x23, kIdInfo = 0x37, kIdDetail = 0x38;

// IMC_STATUS (Info b2-3, Get 0x37 DW1)
enum ImcStatus : uint16_t {
  kImcInsFault = 1u << 0,     // R_ISO below the error threshold
  kImcChassisFault = 1u << 1, // E / KE connection fault
  kImcSystemFailure = 1u << 2,
  kImcCalibrating = 1u << 3,
  kImcSelfTest = 1u << 4,     // first (speed-start) cycle being measured right now
  kImcInsWarning = 1u << 5,   // R_ISO below the warning threshold
};
// STATUS_EXT (Get 0x37 DW2)
enum StatusExt : uint16_t {
  kExtCalParam = 1u << 0,     // not calibrated
  kExtHwFailure = 1u << 1,    // ADC, ADC supply, bridge, interlock
  kExtEeprom = 1u << 2,       // stored settings corrupt
  kExtPlus12V = 1u << 9,      // internal supply (here: the isolated 5 V)
};
// VIFC_STATUS (Info b4-5, Get 0xDC)
enum VifcStatus : uint16_t {
  kVifcMeasOff = 1u << 0,     // measurement deactivated (CAN, virtual relay or INHIBIT input)
  kVifcCmdError = 1u << 4,    // last command failed
  kVifcOutdated = 1u << 8,    // R_ISO is not a fresh measurement
};

enum Cmd : uint8_t {
  kCmdDummy = 0x00, kCmdSelfTest = 0x21, kCmdSetErrThr = 0x28, kCmdSetWrnThr = 0x29,
  kCmdSetMean = 0x2B, kCmdGetErrThr = 0x32, kCmdGetVersion = 0x33, kCmdGetRiso = 0x35,
  kCmdGetHv1 = 0x36, kCmdGetStatus = 0x37, kCmdGetWrnThr = 0x39, kCmdGetHv2 = 0x3A,
  kCmdGetMean = 0x3C, kCmdGetMfr = 0x3D, kCmdGetTestCount = 0x5A, kCmdReset = 0xC8,
  kCmdLock = 0xCA, kCmdMeasMode = 0xCB, kCmdSetRelay = 0xD2, kCmdGetVifc = 0xDC,
  kCmdGetRelay = 0xDD, kCmdGetVifcVersion = 0xDE, kCmdGetLock = 0xE0, kCmdGetAlive = 0xE2,
};

enum Error : uint16_t {
  kErrLocked = 1000, kErrUnavailable = 1002, kErrInvalidParam = 1034, kErrUnknownCmd = 1035,
};

// iso165C setting ranges (kOhm, cycles).
constexpr uint16_t kErrThrMin = 30, kErrThrMax = 1000, kWrnThrMin = 40, kWrnThrMax = 2000;
constexpr uint8_t kMeanMin = 1, kMeanMax = 20;

// "Mean factor" -> consecutive low cycles before the error / warning trips. Capped: one cycle here
// takes 1-8 s, so Bender's EV recommendation of 10 would otherwise mean up to 80 s to trip
// (iso165C: <= 20 s). The factor itself is stored and reported back as set.
constexpr uint8_t kMaxTripCycles = 4;
inline uint8_t tripCyclesForMean(uint8_t mean) {
  return mean < 1 ? 1 : mean > kMaxTripCycles ? kMaxTripCycles : mean;
}

// What the board knows right now (filled in by the firmware before each call).
struct Snapshot {
  bool haveResult = false, stale = false;
  bool insFault = false, insWarn = false, earthFault = false;
  bool systemFailure = false;   // device error / interlock / ADC
  bool calibrating = false, firstCycle = true;
  bool inhibited = false;       // INHIBIT input
  float riso = 0, rp = 0, rn = 0, vbus = 0;   // ohms / volts (INFINITY = open)
  uint32_t cycles = 0;
  uint16_t diag = 0;            // imdproto::Diag
  float errThrOhm = 0, warnThrOhm = 0;        // in force at the present VBUS
  uint8_t mean = 2;            // mean factor as set (not the capped trip count)
};

// Settings the bus may change. 0 kOhm = not set over CAN (Ohm-per-volt thresholds in force).
struct Settings {
  uint16_t errThrK = 0, warnThrK = 0;
  uint8_t mean = 2;
};

struct Frame {
  uint16_t id = 0;
  uint8_t len = 0;
  uint8_t data[8] = {0, 0, 0, 0, 0, 0, 0, 0};
};

constexpr uint8_t kFwMajor = 2, kFwMinor = 0;
constexpr const char* kManufacturer = "OpenIMD";

class Server {
 public:
  Frame info(const Snapshot& s) const;
  Frame detail(const Snapshot& s) const;
  // One IMD_Request (id 0x22). Returns the IMD_Response. *set may change (then settingsChanged()).
  Frame handle(const uint8_t* data, uint8_t len, const Snapshot& s, Settings* set);

  // Measurement allowed by the bus: 0xCB enabled and both virtual relays closed.
  bool measurementEnabled() const { return measOn_ && relay_[0] && relay_[1]; }
  bool locked() const { return locked_; }
  uint16_t vifcStatus(const Snapshot& s) const;
  uint16_t imcStatus(const Snapshot& s) const;
  uint16_t statusExt(const Snapshot& s) const;

  // One-shot requests for the firmware, cleared when read.
  bool takeSelfTest() { const bool r = selfTest_; selfTest_ = false; return r; }
  bool takeReset() { const bool r = reset_; reset_ = false; return r; }
  bool takeSettingsChanged() { const bool r = changed_; changed_ = false; return r; }

 private:
  Frame error(uint8_t cmd, uint16_t code);
  bool locked_ = false, measOn_ = true, relay_[2] = {true, true};
  bool cmdError_ = false, selfTest_ = false, reset_ = false, changed_ = false;
  uint16_t testCount_ = 0;
};

// Ohms -> 16-bit kOhm field, saturating at sat (INFINITY / above -> sat; NaN / negative -> 0).
uint16_t kohm16(float ohms, uint16_t sat);

}  // namespace iso165
