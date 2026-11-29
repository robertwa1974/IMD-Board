#include "imd_iso165.h"
#include <math.h>

namespace iso165 {

namespace {

void put16(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}

uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

Frame response(uint8_t cmd, uint16_t dw1, uint16_t dw2) {
  Frame f;
  f.id = kIdResponse;
  f.len = 5;
  f.data[0] = cmd;
  put16(f.data + 1, dw1);
  put16(f.data + 3, dw2);
  return f;
}

uint16_t clampK(float ohms) {
  const uint16_t k = kohm16(ohms, 0xFFFF);
  return k ? k : 1;
}

}  // namespace

uint16_t kohm16(float ohms, uint16_t sat) {
  if (isnan(ohms) || ohms < 0.0f) return 0;
  if (isinf(ohms) || ohms / 1000.0f >= (float)sat) return sat;
  return (uint16_t)(ohms / 1000.0f + 0.5f);
}

uint16_t Server::imcStatus(const Snapshot& s) const {
  uint16_t v = 0;
  if (s.haveResult && s.insFault) v |= kImcInsFault;
  if (s.earthFault) v |= kImcChassisFault;
  if (s.systemFailure) v |= kImcSystemFailure;
  if (s.calibrating) v |= kImcCalibrating;
  // "Self test running" only while the first cycle is really being measured. Reported while the
  // bus holds measuring off (as a VCU does during its start-up), it would never clear, and a
  // client that waits for the self test to finish (foxBMS does) would give up.
  if (s.firstCycle && measurementEnabled() && !s.inhibited && !s.calibrating) v |= kImcSelfTest;
  if (s.haveResult && s.insWarn) v |= kImcInsWarning;
  return v;
}

uint16_t Server::statusExt(const Snapshot& s) const {
  // Diag bit values from imd_proto.h, repeated here to keep this module stand-alone.
  uint16_t v = 0;
  if (s.diag & 0x0080) v |= kExtCalParam;
  if (s.diag & (0x0001 | 0x0002 | 0x0010 | 0x0020)) v |= kExtHwFailure;
  if (s.diag & 0x0400) v |= kExtEeprom;
  if (s.diag & 0x0004) v |= kExtPlus12V;
  return v;
}

uint16_t Server::vifcStatus(const Snapshot& s) const {
  uint16_t v = 0;
  if (!measurementEnabled() || s.inhibited) v |= kVifcMeasOff;
  if (cmdError_) v |= kVifcCmdError;
  if (!s.haveResult || s.stale) v |= kVifcOutdated;
  return v;
}

Frame Server::info(const Snapshot& s) const {
  Frame f;
  f.id = kIdInfo;
  f.len = 6;
  // No result yet: 0 kOhm with "outdated" and "self test running" set (fails safe on receivers
  // that only look at the value).
  put16(f.data, s.haveResult ? kohm16(s.riso, 50000) : 0);
  put16(f.data + 2, imcStatus(s));
  put16(f.data + 4, vifcStatus(s));
  return f;
}

Frame Server::detail(const Snapshot& s) const {
  Frame f;
  f.id = kIdDetail;
  f.len = 8;
  put16(f.data, s.haveResult ? kohm16(s.rp, 0xFFFF) : 0xFFFE);
  put16(f.data + 2, s.haveResult ? kohm16(s.rn, 0xFFFF) : 0xFFFE);
  const float dv = s.vbus * 10.0f + 0.5f;
  put16(f.data + 4, dv <= 0.0f ? 0 : dv >= 65535.0f ? 65535 : (uint16_t)dv);
  put16(f.data + 6, s.diag);
  return f;
}

Frame Server::error(uint8_t cmd, uint16_t code) {
  cmdError_ = true;
  Frame f;
  f.id = kIdResponse;
  f.len = 5;
  f.data[0] = 0xFF;
  put16(f.data + 1, code);
  f.data[3] = cmd;
  f.data[4] = 0;
  return f;
}

Frame Server::handle(const uint8_t* data, uint8_t len, const Snapshot& s, Settings* set) {
  uint8_t d[5] = {0, 0, 0, 0, 0};
  for (uint8_t i = 0; i < len && i < 5; i++) d[i] = data[i];
  const uint8_t cmd = d[0];
  const uint16_t dw1 = get16(d + 1), dw2 = get16(d + 3);
  if (len == 0) return error(0, kErrInvalidParam);

  const bool isSet = cmd == kCmdSetErrThr || cmd == kCmdSetWrnThr || cmd == kCmdSetMean ||
                     cmd == kCmdSetRelay;
  if (isSet && locked_) return error(cmd, kErrLocked);

  Frame r;
  switch (cmd) {
    // ---- control
    case kCmdSelfTest:
      selfTest_ = true;
      testCount_++;
      r = response(cmd, dw1, 0);
      break;
    case kCmdReset:
      reset_ = true;
      r = response(cmd, 0, 0);
      break;
    case kCmdLock:
      // DW1 low byte: 0 unlock, 1 lock. The password word is not checked (seen as 0xFFFF / 0x0000
      // in the field, sometimes in the other byte order).
      if ((dw1 & 0xFF) > 1) return error(cmd, kErrInvalidParam);
      locked_ = (dw1 & 0xFF) == 1;
      r = response(cmd, locked_ ? 1 : 0, dw2);
      break;
    case kCmdMeasMode:
      if ((dw1 & 0xFF) > 1) return error(cmd, kErrInvalidParam);
      measOn_ = (dw1 & 0xFF) == 1;
      r = response(cmd, measOn_ ? 1 : 0, 0);
      break;

    // ---- set
    case kCmdSetErrThr:
      if (dw1 < kErrThrMin || dw1 > kErrThrMax) return error(cmd, kErrInvalidParam);
      set->errThrK = dw1;
      changed_ = true;
      r = response(cmd, dw1, 0);
      break;
    case kCmdSetWrnThr:
      if (dw1 < kWrnThrMin || dw1 > kWrnThrMax) return error(cmd, kErrInvalidParam);
      set->warnThrK = dw1;
      changed_ = true;
      r = response(cmd, dw1, 0);
      break;
    case kCmdSetMean:
      if (dw1 < kMeanMin || dw1 > kMeanMax) return error(cmd, kErrInvalidParam);
      set->mean = (uint8_t)dw1;
      changed_ = true;
      r = response(cmd, dw1, 0);
      break;
    case kCmdSetRelay:
      if (dw1 > 1 || dw2 > 1) return error(cmd, kErrInvalidParam);
      relay_[dw1] = dw2 == 1;
      r = response(cmd, dw1, dw2);
      break;

    // ---- get
    case kCmdDummy:
      r = response(cmd, 0, 0);
      break;
    case kCmdGetStatus:
      r = response(cmd, imcStatus(s), statusExt(s));
      break;
    case kCmdGetRiso: {
      if (!measurementEnabled() && !s.haveResult) return error(cmd, kErrUnavailable);
      // DW2 low byte: where the fault is (1 HV-, 2 HV+, 0 balanced / unknown), high byte: count.
      uint8_t bias = 0;
      if (s.haveResult) {
        if (s.rn < 0.8f * s.rp) bias = 1;
        else if (s.rp < 0.8f * s.rn) bias = 2;
      }
      r = response(cmd, s.haveResult ? kohm16(s.riso, 50000) : 0,
                   (uint16_t)(bias | ((s.cycles & 0xFF) << 8)));
      break;
    }
    case kCmdGetErrThr:
      r = response(cmd, clampK(s.errThrOhm), 0);
      break;
    case kCmdGetWrnThr:
      r = response(cmd, clampK(s.warnThrOhm), 0);
      break;
    case kCmdGetMean:
      r = response(cmd, s.mean, 0);
      break;
    case kCmdGetHv1: {
      const float v = s.vbus + 0.5f;
      r = response(cmd, v <= 0.0f ? 0 : v >= 65535.0f ? 65535 : (uint16_t)v, 0);
      break;
    }
    case kCmdGetHv2:
      r = response(cmd, 0, 0);
      break;
    case kCmdGetVersion:
    case kCmdGetVifcVersion:
      // DW1 echoes the index, b3 minor, b4 major.
      r = response(cmd, dw1, (uint16_t)(kFwMinor | (kFwMajor << 8)));
      break;
    case kCmdGetTestCount:
      r = response(cmd, testCount_, 0);
      break;
    case kCmdGetMfr: {
      // DW1 index, b3 the character (0 past the end).
      uint16_t n = 0;
      while (kManufacturer[n]) n++;
      r = response(cmd, dw1, dw1 < n ? (uint8_t)kManufacturer[dw1] : 0);
      break;
    }
    case kCmdGetVifc:
      r = response(cmd, vifcStatus(s), 0);
      break;
    case kCmdGetRelay:
      if (dw1 > 1) return error(cmd, kErrInvalidParam);
      r = response(cmd, dw1, relay_[dw1] ? 1 : 0);
      break;
    case kCmdGetLock:
      r = response(cmd, locked_ ? 1 : 0, 0);
      break;
    case kCmdGetAlive:
      // 0 running, 1 error.
      r = response(cmd, s.systemFailure ? 1 : 0, 0);
      break;
    default:
      return error(cmd, kErrUnknownCmd);
  }
  cmdError_ = false;
  return r;
}

}  // namespace iso165
