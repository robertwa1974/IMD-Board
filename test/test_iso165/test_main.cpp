// Host tests for lib/imd_core/imd_iso165 (iso165C-compatible CAN messages).
// Run: pio test -e native
#include <unity.h>
#include <math.h>
#include "imd_iso165.h"

using namespace iso165;

void setUp() {}
void tearDown() {}

static Snapshot healthy() {
  Snapshot s;
  s.haveResult = true;
  s.firstCycle = false;
  s.riso = 19.87e6f;
  s.rp = 20.41e6f;
  s.rn = 19.87e6f;
  s.vbus = 398.4f;
  s.cycles = 300;
  s.errThrOhm = 39840.0f;
  s.warnThrOhm = 199200.0f;
  s.mean = 2;
  return s;
}

static uint16_t w(const Frame& f, int i) { return (uint16_t)(f.data[i] | (f.data[i + 1] << 8)); }

static Frame req(Server& srv, Snapshot s, Settings* set, uint8_t cmd, uint16_t dw1 = 0, uint16_t dw2 = 0) {
  const uint8_t d[5] = {cmd, (uint8_t)dw1, (uint8_t)(dw1 >> 8), (uint8_t)dw2, (uint8_t)(dw2 >> 8)};
  return srv.handle(d, 5, s, set);
}

static void test_info_frame_healthy() {
  Server srv;
  const Frame f = srv.info(healthy());
  TEST_ASSERT_EQUAL_HEX16(kIdInfo, f.id);
  TEST_ASSERT_EQUAL_UINT8(6, f.len);
  TEST_ASSERT_EQUAL_UINT16(19870, w(f, 0));
  TEST_ASSERT_EQUAL_HEX16(0, w(f, 2));
  TEST_ASSERT_EQUAL_HEX16(0, w(f, 4));
}

static void test_info_frame_faults_and_saturation() {
  Server srv;
  Snapshot s = healthy();
  s.riso = INFINITY;
  TEST_ASSERT_EQUAL_UINT16(50000, w(srv.info(s), 0));
  s.riso = 60e6f;
  TEST_ASSERT_EQUAL_UINT16(50000, w(srv.info(s), 0));
  s.riso = 30e3f;
  s.insFault = s.insWarn = true;
  const Frame f = srv.info(s);
  TEST_ASSERT_EQUAL_UINT16(30, w(f, 0));
  TEST_ASSERT_EQUAL_HEX16(kImcInsFault | kImcInsWarning, w(f, 2));

  Snapshot none;  // power-up: no result yet
  const Frame g = srv.info(none);
  TEST_ASSERT_EQUAL_UINT16(0, w(g, 0));
  TEST_ASSERT_EQUAL_HEX16(kImcSelfTest, w(g, 2));
  TEST_ASSERT_EQUAL_HEX16(kVifcOutdated, w(g, 4));

  s = healthy();
  s.earthFault = s.systemFailure = s.calibrating = true;
  s.stale = true;
  s.inhibited = true;
  const Frame h = srv.info(s);
  TEST_ASSERT_EQUAL_HEX16(kImcChassisFault | kImcSystemFailure | kImcCalibrating, w(h, 2));
  TEST_ASSERT_EQUAL_HEX16(kVifcMeasOff | kVifcOutdated, w(h, 4));
}

static void test_detail_frame() {
  Server srv;
  Snapshot s = healthy();
  s.rp = INFINITY;
  s.diag = 0x0081;
  const Frame f = srv.detail(s);
  TEST_ASSERT_EQUAL_HEX16(kIdDetail, f.id);
  TEST_ASSERT_EQUAL_UINT8(8, f.len);
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, w(f, 0));
  TEST_ASSERT_EQUAL_UINT16(19870, w(f, 2));
  TEST_ASSERT_EQUAL_UINT16(3984, w(f, 4));
  TEST_ASSERT_EQUAL_HEX16(0x0081, w(f, 6));
  Snapshot none;
  TEST_ASSERT_EQUAL_HEX16(0xFFFE, w(srv.detail(none), 0));
}

static void test_get_commands() {
  Server srv;
  Settings set;
  const Snapshot s = healthy();
  Frame r = req(srv, s, &set, kCmdGetRiso);
  TEST_ASSERT_EQUAL_HEX16(kIdResponse, r.id);
  TEST_ASSERT_EQUAL_UINT8(5, r.len);
  TEST_ASSERT_EQUAL_HEX8(kCmdGetRiso, r.data[0]);
  TEST_ASSERT_EQUAL_UINT16(19870, w(r, 1));
  TEST_ASSERT_EQUAL_UINT8(0, r.data[3]);               // balanced
  TEST_ASSERT_EQUAL_UINT8(300 & 0xFF, r.data[4]);

  Snapshot lowN = s;
  lowN.rn = lowN.riso = 50e3f;
  TEST_ASSERT_EQUAL_UINT8(1, req(srv, lowN, &set, kCmdGetRiso).data[3]);  // HV- side
  Snapshot lowP = s;
  lowP.rp = lowP.riso = 50e3f;
  TEST_ASSERT_EQUAL_UINT8(2, req(srv, lowP, &set, kCmdGetRiso).data[3]);  // HV+ side

  TEST_ASSERT_EQUAL_UINT16(40, w(req(srv, s, &set, kCmdGetErrThr), 1));
  TEST_ASSERT_EQUAL_UINT16(199, w(req(srv, s, &set, kCmdGetWrnThr), 1));
  TEST_ASSERT_EQUAL_UINT16(2, w(req(srv, s, &set, kCmdGetMean), 1));
  TEST_ASSERT_EQUAL_UINT16(398, w(req(srv, s, &set, kCmdGetHv1), 1));
  TEST_ASSERT_EQUAL_UINT16(0, w(req(srv, s, &set, kCmdGetHv2), 1));
  r = req(srv, s, &set, kCmdGetVersion, 3);
  TEST_ASSERT_EQUAL_UINT16(3, w(r, 1));
  TEST_ASSERT_EQUAL_UINT8(kFwMinor, r.data[3]);
  TEST_ASSERT_EQUAL_UINT8(kFwMajor, r.data[4]);
  TEST_ASSERT_EQUAL_UINT8('O', req(srv, s, &set, kCmdGetMfr, 0).data[3]);
  TEST_ASSERT_EQUAL_UINT8('p', req(srv, s, &set, kCmdGetMfr, 1).data[3]);
  TEST_ASSERT_EQUAL_UINT8('D', req(srv, s, &set, kCmdGetMfr, 6).data[3]);
  TEST_ASSERT_EQUAL_UINT8(0, req(srv, s, &set, kCmdGetMfr, 40).data[3]);
  TEST_ASSERT_EQUAL_UINT16(0, w(req(srv, s, &set, kCmdGetAlive), 1));
  TEST_ASSERT_EQUAL_UINT16(0, w(req(srv, s, &set, kCmdGetStatus), 1));
  TEST_ASSERT_EQUAL_HEX8(kCmdDummy, req(srv, s, &set, kCmdDummy).data[0]);

  Snapshot bad = s;
  bad.systemFailure = true;
  bad.diag = 0x0080 | 0x0001 | 0x0004;
  r = req(srv, bad, &set, kCmdGetStatus);
  TEST_ASSERT_EQUAL_HEX16(kImcSystemFailure, w(r, 1));
  TEST_ASSERT_EQUAL_HEX16(kExtCalParam | kExtHwFailure | kExtPlus12V, w(r, 3));
  TEST_ASSERT_EQUAL_UINT16(1, w(req(srv, bad, &set, kCmdGetAlive), 1));
}

static void test_set_thresholds_ranges_and_lock() {
  Server srv;
  Settings set;
  const Snapshot s = healthy();
  Frame r = req(srv, s, &set, kCmdSetErrThr, 250);
  TEST_ASSERT_EQUAL_HEX8(kCmdSetErrThr, r.data[0]);
  TEST_ASSERT_EQUAL_UINT16(250, set.errThrK);
  TEST_ASSERT_TRUE(srv.takeSettingsChanged());
  TEST_ASSERT_FALSE(srv.takeSettingsChanged());
  req(srv, s, &set, kCmdSetWrnThr, 400);
  TEST_ASSERT_EQUAL_UINT16(400, set.warnThrK);
  req(srv, s, &set, kCmdSetMean, 3);
  TEST_ASSERT_EQUAL_UINT8(3, set.mean);

  // Out of range -> error frame 0xFF, code 1034, failed command, settings untouched.
  r = req(srv, s, &set, kCmdSetErrThr, 29);
  TEST_ASSERT_EQUAL_HEX8(0xFF, r.data[0]);
  TEST_ASSERT_EQUAL_UINT16(kErrInvalidParam, w(r, 1));
  TEST_ASSERT_EQUAL_HEX8(kCmdSetErrThr, r.data[3]);
  TEST_ASSERT_EQUAL_UINT16(250, set.errThrK);
  TEST_ASSERT_TRUE(srv.vifcStatus(s) & kVifcCmdError);
  req(srv, s, &set, kCmdDummy);
  TEST_ASSERT_FALSE(srv.vifcStatus(s) & kVifcCmdError);  // cleared by the next good command
  TEST_ASSERT_EQUAL_HEX8(0xFF, req(srv, s, &set, kCmdSetWrnThr, 2001).data[0]);
  TEST_ASSERT_EQUAL_HEX8(0xFF, req(srv, s, &set, kCmdSetMean, 0).data[0]);
  TEST_ASSERT_EQUAL_HEX8(0xFF, req(srv, s, &set, kCmdSetMean, 21).data[0]);

  // Lock as sent in the field: CA 01 FF FF 00 (DW1 = 0xFF01).
  const uint8_t lock[5] = {kCmdLock, 0x01, 0xFF, 0xFF, 0x00};
  r = srv.handle(lock, 5, s, &set);
  TEST_ASSERT_EQUAL_HEX8(kCmdLock, r.data[0]);
  TEST_ASSERT_TRUE(srv.locked());
  TEST_ASSERT_EQUAL_UINT16(1, w(req(srv, s, &set, kCmdGetLock), 1));
  r = req(srv, s, &set, kCmdSetErrThr, 100);
  TEST_ASSERT_EQUAL_HEX8(0xFF, r.data[0]);
  TEST_ASSERT_EQUAL_UINT16(kErrLocked, w(r, 1));
  TEST_ASSERT_EQUAL_UINT16(250, set.errThrK);
  TEST_ASSERT_EQUAL_UINT16(19870, w(req(srv, s, &set, kCmdGetRiso), 1));  // gets still work
  req(srv, s, &set, kCmdLock, 0, 0);
  TEST_ASSERT_FALSE(srv.locked());
  req(srv, s, &set, kCmdSetErrThr, 100);
  TEST_ASSERT_EQUAL_UINT16(100, set.errThrK);
}

static void test_measurement_mode_and_relays() {
  Server srv;
  Settings set;
  const Snapshot s = healthy();
  TEST_ASSERT_TRUE(srv.measurementEnabled());
  req(srv, s, &set, kCmdMeasMode, 0);
  TEST_ASSERT_FALSE(srv.measurementEnabled());
  TEST_ASSERT_TRUE(w(srv.info(s), 4) & kVifcMeasOff);
  req(srv, s, &set, kCmdMeasMode, 1);
  TEST_ASSERT_TRUE(srv.measurementEnabled());

  req(srv, s, &set, kCmdSetRelay, 1, 0);  // open HV+ relay
  TEST_ASSERT_FALSE(srv.measurementEnabled());
  Frame r = req(srv, s, &set, kCmdGetRelay, 1);
  TEST_ASSERT_EQUAL_UINT16(1, w(r, 1));
  TEST_ASSERT_EQUAL_UINT16(0, w(r, 3));
  TEST_ASSERT_EQUAL_UINT16(1, w(req(srv, s, &set, kCmdGetRelay, 0), 3));
  req(srv, s, &set, kCmdSetRelay, 1, 1);
  TEST_ASSERT_TRUE(srv.measurementEnabled());
  TEST_ASSERT_EQUAL_HEX8(0xFF, req(srv, s, &set, kCmdSetRelay, 2, 1).data[0]);

  // Measurement off and no result yet: R_ISO unavailable.
  Server srv2;
  req(srv2, s, &set, kCmdMeasMode, 0);
  r = req(srv2, Snapshot(), &set, kCmdGetRiso);
  TEST_ASSERT_EQUAL_UINT16(kErrUnavailable, w(r, 1));
}

static void test_selftest_reset_and_unknown() {
  Server srv;
  Settings set;
  const Snapshot s = healthy();
  req(srv, s, &set, kCmdSelfTest, 1);
  TEST_ASSERT_TRUE(srv.takeSelfTest());
  TEST_ASSERT_FALSE(srv.takeSelfTest());
  req(srv, s, &set, kCmdSelfTest, 1);
  TEST_ASSERT_EQUAL_UINT16(2, w(req(srv, s, &set, kCmdGetTestCount), 1));
  req(srv, s, &set, kCmdReset);
  TEST_ASSERT_TRUE(srv.takeReset());
  Frame r = req(srv, s, &set, 0x77);
  TEST_ASSERT_EQUAL_HEX8(0xFF, r.data[0]);
  TEST_ASSERT_EQUAL_UINT16(kErrUnknownCmd, w(r, 1));
  TEST_ASSERT_EQUAL_HEX8(0x77, r.data[3]);
  // Short request (DLC 1): missing bytes read as 0.
  const uint8_t one[1] = {kCmdGetMean};
  TEST_ASSERT_EQUAL_UINT16(2, w(srv.handle(one, 1, s, &set), 1));
}

// ------------------------------------------------------------------ a real client: foxBMS
// Replays the start-up and running sequence of the foxBMS 2 iso165C driver (BSD-3-Clause,
// src/app/driver/imd/bender/iso165c/bender_iso165c.c) against the emulation, with its own
// checks on the replies. The board side is simulated: measuring advances only while the bus
// allows it, like the firmware (measurement off / relay open = inhibit).
struct FoxBoard {
  Server srv;
  Settings set;
  uint32_t cycles = 0;
  Snapshot snap() const {
    Snapshot s = healthy();
    s.cycles = cycles;
    s.haveResult = cycles > 0;
    s.firstCycle = cycles == 0;
    s.inhibited = false;   // INHIBIT input not wired
    return s;
  }
  void measure(uint32_t n) {
    if (srv.measurementEnabled()) cycles += n;
  }
  Frame request(uint8_t cmd, uint16_t dw1 = 0, uint16_t dw2 = 0) {
    // foxBMS sends 8-byte requests (unused bytes 0).
    const uint8_t d[8] = {cmd, (uint8_t)dw1, (uint8_t)(dw1 >> 8), (uint8_t)dw2, (uint8_t)(dw2 >> 8), 0, 0, 0};
    return srv.handle(d, 8, snap(), &set);
  }
};

static bool bit(const Frame& f, int b) { return (f.data[b / 8] >> (b % 8)) & 1; }

// foxBMS helpers, same bit numbers as can_cbs_rx_imd_bender-iso165c-info.c
static bool foxSelfTestExecuted(const Frame& info) { return !bit(info, 44) || !bit(info, 45); }
static bool foxSelfTestFinished(const Frame& info) {
  if (bit(info, 20)) return false;           // IMC self test running
  if (!bit(info, 32)) return false;          // insulation measurement active
  return foxSelfTestExecuted(info);
}

static void expectAck(const Frame& r, uint8_t cmd) {
  TEST_ASSERT_EQUAL_HEX16(kIdResponse, r.id);
  TEST_ASSERT_EQUAL_HEX8_MESSAGE(cmd, r.data[0], "expected an acknowledge, got an error frame");
}

static void test_foxbms_startup_and_running_sequence() {
  FoxBoard b;
  // Power-up: the VCU starts talking before our first cycle has finished.
  expectAck(b.request(kCmdLock, 0, 0x0000), kCmdLock);            // unlock
  // foxBMS compares VIFC bit 0 with "enable" = 1 and so always sends the enable: must be harmless.
  expectAck(b.request(kCmdMeasMode, 1), kCmdMeasMode);
  b.request(kCmdSetRelay, 0, 0);                                    // open HV- relay
  b.request(kCmdSetRelay, 1, 0);                                    // open HV+ relay
  Frame r = b.request(kCmdGetRelay, 0);
  TEST_ASSERT_EQUAL_UINT16(0, w(r, 1));
  TEST_ASSERT_EQUAL_UINT16(0, w(r, 3));                             // open
  r = b.request(kCmdGetRelay, 1);
  TEST_ASSERT_EQUAL_UINT16(1, w(r, 1));
  TEST_ASSERT_EQUAL_UINT16(0, w(r, 3));
  // Self test: requested whether or not one is reported as executed, then waited for.
  expectAck(b.request(kCmdSelfTest, 1), kCmdSelfTest);
  bool finished = false;
  for (int i = 0; i < 50 && !finished; i++) {                       // foxBMS gives up after 50 infos
    b.measure(1);                                                   // relays open: nothing measured
    finished = foxSelfTestFinished(b.srv.info(b.snap()));
  }
  TEST_ASSERT_TRUE_MESSAGE(finished, "self test never reported finished while the relays are open");
  expectAck(b.request(kCmdSetMean, 10), kCmdSetMean);               // Bender's EV recommendation
  expectAck(b.request(kCmdSetErrThr, 100), kCmdSetErrThr);
  expectAck(b.request(kCmdSetWrnThr, 500), kCmdSetWrnThr);
  expectAck(b.request(kCmdMeasMode, 0), kCmdMeasMode);             // end of initialisation
  TEST_ASSERT_EQUAL_UINT8(10, b.set.mean);
  TEST_ASSERT_EQUAL_UINT8(kMaxTripCycles, tripCyclesForMean(b.set.mean));
  TEST_ASSERT_EQUAL_UINT16(100, b.set.errThrK);
  TEST_ASSERT_EQUAL_UINT16(500, b.set.warnThrK);

  // Enable: close both relays, check them, start measuring.
  b.request(kCmdSetRelay, 0, 1);
  b.request(kCmdSetRelay, 1, 1);
  TEST_ASSERT_EQUAL_UINT16(1, w(b.request(kCmdGetRelay, 0), 3));
  TEST_ASSERT_EQUAL_UINT16(1, w(b.request(kCmdGetRelay, 1), 3));
  expectAck(b.request(kCmdMeasMode, 1), kCmdMeasMode);
  TEST_ASSERT_TRUE(b.srv.measurementEnabled());

  // Running: reads R_ISO and judges the info frame like foxBMS (device flags valid = no system
  // failure, IMD running = VIFC bit 0 clear, up to date = VIFC bit 8 clear).
  b.measure(1);
  r = b.request(kCmdGetRiso);
  expectAck(r, kCmdGetRiso);
  TEST_ASSERT_EQUAL_UINT16(19870, w(r, 1));
  const Frame info = b.srv.info(b.snap());
  TEST_ASSERT_FALSE(bit(info, 18));
  TEST_ASSERT_FALSE(bit(info, 32));
  TEST_ASSERT_FALSE(bit(info, 40));
  TEST_ASSERT_FALSE(bit(info, 20));
  TEST_ASSERT_EQUAL_UINT16(19870, w(info, 0));
}

static void test_mean_factor_maps_to_capped_trip_cycles() {
  TEST_ASSERT_EQUAL_UINT8(1, tripCyclesForMean(0));
  TEST_ASSERT_EQUAL_UINT8(1, tripCyclesForMean(1));
  TEST_ASSERT_EQUAL_UINT8(3, tripCyclesForMean(3));
  TEST_ASSERT_EQUAL_UINT8(4, tripCyclesForMean(4));
  TEST_ASSERT_EQUAL_UINT8(4, tripCyclesForMean(10));
  TEST_ASSERT_EQUAL_UINT8(4, tripCyclesForMean(20));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_info_frame_healthy);
  RUN_TEST(test_info_frame_faults_and_saturation);
  RUN_TEST(test_detail_frame);
  RUN_TEST(test_get_commands);
  RUN_TEST(test_set_thresholds_ranges_and_lock);
  RUN_TEST(test_measurement_mode_and_relays);
  RUN_TEST(test_selftest_reset_and_unknown);
  RUN_TEST(test_mean_factor_maps_to_capped_trip_cycles);
  RUN_TEST(test_foxbms_startup_and_running_sequence);
  return UNITY_END();
}
