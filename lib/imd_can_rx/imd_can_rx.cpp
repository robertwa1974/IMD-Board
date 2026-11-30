#include "imd_can_rx.h"

namespace imdcan {

namespace {
uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
}  // namespace

bool Receiver::feed(uint16_t id, const uint8_t* d, uint8_t len, uint32_t nowMs) {
  if (id == kIdInfo && len >= 6) {
    st_.risoK = get16(d);
    st_.imc = get16(d + 2);
    st_.vifc = get16(d + 4);
    st_.infoMs = nowMs;
    st_.infoCount++;
    st_.haveInfo = true;
    return true;
  }
  if (id == kIdDetail && len >= 8) {
    st_.rpK = get16(d);
    st_.rnK = get16(d + 2);
    st_.vbusDv = get16(d + 4);
    st_.diag = get16(d + 6);
    st_.detailMs = nowMs;
    st_.haveDetail = true;
    return true;
  }
  return false;
}

bool Receiver::detailFresh(uint32_t nowMs) const {
  return st_.haveDetail && nowMs - st_.detailMs <= timeoutMs;
}

Level Receiver::level(uint32_t nowMs) const {
  if (!st_.haveInfo || nowMs - st_.infoMs > timeoutMs) return Level::Lost;
  if (st_.imc & (kImcSystemFailure | kImcChassisFault)) return Level::DeviceError;
  if (st_.imc & kImcInsFault) return Level::Fault;
  if (st_.imc & kImcInsWarning) return Level::Warning;
  if ((st_.vifc & kVifcMeasOff) || (st_.imc & kImcCalibrating)) return Level::NotMeasuring;
  if (st_.vifc & kVifcOutdated) return Level::Stale;
  return Level::Ok;
}

const char* levelName(Level l) {
  switch (l) {
    case Level::Lost:         return "LOST";
    case Level::DeviceError:  return "DEVICE_ERROR";
    case Level::Fault:        return "FAULT";
    case Level::Warning:      return "WARNING";
    case Level::NotMeasuring: return "NOT_MEASURING";
    case Level::Stale:        return "STALE";
    case Level::Ok:           return "OK";
  }
  return "?";
}

}  // namespace imdcan
