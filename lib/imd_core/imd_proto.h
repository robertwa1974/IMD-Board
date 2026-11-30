// IMD -> economizer status frame over the stacking-header UART (no hardware dependencies).
//
// This file and imd_proto.cpp are the source of truth; the economizer repo carries a copy in
// lib/imd_proto/ - change both together (bump kVersion if the field list changes).
//
// The UART carries INFORMATION only. The safety path stays hard-wired (IMD_OK, IMD_INHIBIT,
// CONTx_CLOSED), so a dead, noisy or misconfigured UART can never block or open a contactor.
//
// 115200 8N1, 3.3 V, one ASCII line per frame, NMEA style, every 500 ms:
//
//   $IMD,<ver>,<seq>,<mode>,<ok>,<state>,<rp>,<rn>,<vbus>,<age>,<flags>*<cs>\r\n
//
//   ver    protocol version, 1
//   seq    0..255, +1 per frame (gaps = lost frames)
//   mode   what MHS shows: OFF NORM UV SSTG SSTB DEV EARTH
//   ok     OKHS / IMD_OK level as driven: 0 / 1
//   state  OK, DEG (no valid measurement for 60 s: mode DEV, ok 0, rp/rn are the last result),
//          INT (R0 interlock tripped),
//          CAL (calibrating, not monitoring)
//   rp rn  insulation HV+ / HV- to chassis in kOhm (integer), INF = no measurable leakage,
//          - = no result yet
//   vbus   pack voltage in 0.1 V
//   age    seconds since the last valid measurement
//   flags  2 hex digits: 01 system scope (a contactor was closed), 02 last cycle settled,
//          04 last cycle relaxed (VBUS ripple), 08 inhibited, 10 gain-calibrated,
//          20 bridge-calibrated, 40 has a result, 80 insulation warning (below the warning
//          threshold; OKHS is only affected by the error threshold)
//   diag   4 hex digits, self-test / diagnostic bits (enum Diag), 0000 = all good
//   cs     XOR of every character between '$' and '*', 2 hex digits
//
// Example: $IMD,2,42,NORM,1,OK,20410,19870,3984,0,72,0000*40
//          (normal, OK, Rp 20.4 MOhm, Rn 19.9 MOhm, 398.4 V, fresh, settled + both calibrations + result,
//          no diagnostics)
// Other lines on the same UART: replies to commands (plain text) and the human status line
// (starts with '#'). A receiver only acts on lines that start with "$IMD," and pass the checksum.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace imdproto {

constexpr uint8_t kVersion = 2;
constexpr uint32_t kNoValue = 0xFFFFFFFFu;  // "-"   no result yet
constexpr uint32_t kOpen = 0xFFFFFFFEu;     // "INF" no measurable leakage
constexpr size_t kMaxLine = 96;             // longest frame incl. "\r\n" and terminator

enum class Mode : uint8_t { Off, Normal, Undervoltage, SstGood, SstBad, DeviceError, EarthFault };
enum class State : uint8_t { Ok, Degraded, Interlock, Calibrating };

enum Flags : uint8_t {
  kSystemScope = 0x01,
  kSettled = 0x02,
  kRelaxed = 0x04,
  kInhibited = 0x08,
  kCalGain = 0x10,
  kCalBridge = 0x20,
  kHaveResult = 0x40,
  kWarning = 0x80,
};

// Self-test / diagnostics. Several of these also show as a device error on MHS; the word says why.
enum Diag : uint16_t {
  kDiagAdc = 0x0001,        // ADS1220 not responding or conversion timeout
  kDiagAdcSupply = 0x0002,  // ADC AVDD (3.3 V, measured against its own 2.048 V reference) out of range
  kDiagViso = 0x0004,       // isolated 5 V supply out of its window
  kDiagNoHv = 0x0008,       // VBUS below the minimum: HV off or HV sense lost
  kDiagBridge = 0x0010,     // last cycle unsolvable (R0 switch or divider fault suspected)
  kDiagInterlock = 0x0020,  // R0 interlock latched (both switches requested)
  kDiagEarth = 0x0040,      // E / KE mismatch: chassis wire broken
  kDiagNoCal = 0x0080,      // gain or bridge calibration missing: nominal values in use
  kDiagStale = 0x0100,      // no valid measurement for 60 s while HV live (state DEG)
  kDiagWdtReset = 0x0200,   // the last reset was the watchdog
  kDiagSettings = 0x0400,   // stored settings were corrupt: defaults in use
  kDiagCan = 0x0800,        // CAN bus-off or error-passive
  kDiagMeasOff = 0x1000,    // measurement switched off over CAN (iso165C 0xCB / virtual relays)
};

struct Frame {
  uint8_t seq = 0;
  Mode mode = Mode::Off;
  bool ok = false;
  State state = State::Ok;
  uint32_t rpK = kNoValue;   // kOhm, or kOpen / kNoValue
  uint32_t rnK = kNoValue;
  uint32_t vbusDv = 0;       // 0.1 V
  uint32_t ageS = 0;
  uint8_t flags = 0;
  uint16_t diag = 0;
};

const char* modeCode(Mode m);
const char* stateCode(State s);

// Ohms -> the kOhm field value (rounded; INFINITY or > 4e12 -> kOpen; NaN / negative -> kNoValue).
uint32_t ohmsToField(float ohms);

// Writes the frame including the trailing "\r\n" and a terminating 0. Returns the length without
// the terminator, or 0 if the buffer is too small (kMaxLine is always enough).
size_t format(const Frame& f, char* buf, size_t size);

// Parses one line (with or without the trailing "\r\n"). Strict: "$IMD,", version 1, exactly
// eleven fields, valid numbers and codes, and a matching checksum. Returns false otherwise.
bool parse(const char* line, Frame* out);

}  // namespace imdproto
