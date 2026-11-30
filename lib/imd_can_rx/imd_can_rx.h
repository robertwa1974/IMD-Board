// Receiver side of the IMD's CAN messages (no hardware dependencies, host-testable).
//
// For any node that wants to watch the IMD: feed it every received CAN frame, ask it for the
// overall level. It only listens; it never sends requests. Message definitions:
// lib/imd_core/imd_iso165.h (Bender iso165C-compatible).
//
//   0x37 IMD_Info    every 1 s, DLC 6: R_ISO kOhm, IMC_STATUS, VIFC_STATUS (little-endian)
//   0x38 IMD_Detail  every 1 s if enabled on the IMD (CFG CAN DETAIL ON), DLC 8:
//                    Rp kOhm, Rn kOhm, VBUS 0.1 V, diag word
#pragma once
#include <stdint.h>

namespace imdcan {

constexpr uint16_t kIdInfo = 0x37, kIdDetail = 0x38;
constexpr uint16_t kOpenK = 0xFFFF;      // detail: Rp / Rn above 65.5 MOhm (no measurable leakage)
constexpr uint16_t kNoResultK = 0xFFFE;  // detail: no result yet

// Overall picture, most severe first.
enum class Level : uint8_t {
  Lost,          // no 0x37 for timeoutMs (IMD off, unplugged, bus problem)
  DeviceError,   // IMD reports a system failure or a broken chassis (E/KE) wire
  Fault,         // insulation below the IMD's error threshold
  Warning,       // insulation below the IMD's warning threshold
  NotMeasuring,  // measurement switched off (CAN / INHIBIT) or calibrating: last result held
  Stale,         // no fresh measurement (starting up, or none for 60 s): R_ISO not current
  Ok,
};

struct Status {
  bool haveInfo = false;
  uint32_t infoMs = 0;          // when the last 0x37 arrived
  uint32_t infoCount = 0;
  uint16_t risoK = 0;           // 50000 = 50 MOhm or more
  uint16_t imc = 0, vifc = 0;   // raw status words
  bool haveDetail = false;
  uint32_t detailMs = 0;
  uint16_t rpK = kNoResultK, rnK = kNoResultK;
  uint16_t vbusDv = 0;          // 0.1 V
  uint16_t diag = 0;            // imd_proto.h Diag bits
};

class Receiver {
 public:
  // Any frame may be fed; returns true if it was an IMD frame (and long enough to use).
  bool feed(uint16_t id, const uint8_t* data, uint8_t len, uint32_t nowMs);
  Level level(uint32_t nowMs) const;
  const Status& status() const { return st_; }
  // Detail values are only shown while fresh (the 0x38 frame may be switched off).
  bool detailFresh(uint32_t nowMs) const;

  uint32_t timeoutMs = 3000;    // three missed 1 s frames

 private:
  Status st_;
};

const char* levelName(Level l);

// IMC_STATUS / VIFC_STATUS bits (same values as imd_iso165.h).
enum : uint16_t {
  kImcInsFault = 1u << 0, kImcChassisFault = 1u << 1, kImcSystemFailure = 1u << 2,
  kImcCalibrating = 1u << 3, kImcSelfTest = 1u << 4, kImcInsWarning = 1u << 5,
  kVifcMeasOff = 1u << 0, kVifcCmdError = 1u << 4, kVifcOutdated = 1u << 8,
};

}  // namespace imdcan
