// Host tests for lib/imd_can_rx: frames produced by the IMD's own CAN layer (lib/imd_core/imd_iso165)
// decoded by the receiver, so both ends are checked against each other.
// Run: pio test -e native
#include <unity.h>
#include <math.h>
#include "imd_can_rx.h"
#include "imd_iso165.h"

using imdcan::Level;

void setUp() {}
void tearDown() {}

static iso165::Snapshot healthy() {
  iso165::Snapshot s;
  s.haveResult = true;
  s.firstCycle = false;
  s.riso = 19.87e6f;
  s.rp = 20.41e6f;
  s.rn = 19.87e6f;
  s.vbus = 398.4f;
  s.cycles = 300;
  s.diag = 0;
  return s;
}

static void feed(imdcan::Receiver& rx, const iso165::Frame& f, uint32_t t) {
  TEST_ASSERT_TRUE(rx.feed(f.id, f.data, f.len, t));
}

static void test_healthy_info_and_detail() {
  iso165::Server srv;
  imdcan::Receiver rx;
  TEST_ASSERT_TRUE(rx.level(0) == Level::Lost);  // nothing heard yet
  feed(rx, srv.info(healthy()), 1000);
  feed(rx, srv.detail(healthy()), 1000);
  TEST_ASSERT_TRUE(rx.level(1500) == Level::Ok);
  const imdcan::Status& s = rx.status();
  TEST_ASSERT_EQUAL_UINT16(19870, s.risoK);
  TEST_ASSERT_EQUAL_UINT16(20410, s.rpK);
  TEST_ASSERT_EQUAL_UINT16(19870, s.rnK);
  TEST_ASSERT_EQUAL_UINT16(3984, s.vbusDv);
  TEST_ASSERT_TRUE(rx.detailFresh(1500));
}

static void test_levels_in_priority_order() {
  iso165::Server srv;
  struct Case {
    void (*set)(iso165::Snapshot&);
    Level want;
  };
  const Case cases[] = {
      {[](iso165::Snapshot& s) { s.insWarn = true; }, Level::Warning},
      {[](iso165::Snapshot& s) { s.insWarn = s.insFault = true; }, Level::Fault},
      {[](iso165::Snapshot& s) { s.insWarn = s.insFault = s.earthFault = true; }, Level::DeviceError},
      {[](iso165::Snapshot& s) { s.systemFailure = true; }, Level::DeviceError},
      {[](iso165::Snapshot& s) { s.inhibited = true; }, Level::NotMeasuring},
      {[](iso165::Snapshot& s) { s.calibrating = true; }, Level::NotMeasuring},
      {[](iso165::Snapshot& s) { s.stale = true; }, Level::Stale},
      {[](iso165::Snapshot& s) { s.inhibited = true; s.insWarn = true; }, Level::Warning},  // held result still counts
  };
  for (const Case& c : cases) {
    imdcan::Receiver rx;
    iso165::Snapshot s = healthy();
    c.set(s);
    feed(rx, srv.info(s), 0);
    TEST_ASSERT_EQUAL_STRING(imdcan::levelName(c.want), imdcan::levelName(rx.level(100)));
  }
}

static void test_start_up_is_stale_not_ok() {
  iso165::Server srv;
  imdcan::Receiver rx;
  feed(rx, srv.info(iso165::Snapshot()), 0);       // IMD just powered: no result yet
  TEST_ASSERT_TRUE(rx.level(10) == Level::Stale);
  feed(rx, srv.detail(iso165::Snapshot()), 0);
  TEST_ASSERT_EQUAL_HEX16(imdcan::kNoResultK, rx.status().rpK);
}

static void test_timeouts() {
  iso165::Server srv;
  imdcan::Receiver rx;
  feed(rx, srv.info(healthy()), 1000);
  feed(rx, srv.detail(healthy()), 1000);
  TEST_ASSERT_TRUE(rx.level(4000) == Level::Ok);     // 3 s: still fine
  TEST_ASSERT_TRUE(rx.level(4001) == Level::Lost);   // more: lost
  TEST_ASSERT_FALSE(rx.detailFresh(4001));
  feed(rx, srv.info(healthy()), 4500);               // back
  TEST_ASSERT_TRUE(rx.level(4600) == Level::Ok);
  TEST_ASSERT_FALSE(rx.detailFresh(4600));           // detail switched off meanwhile
  // Works across the 32-bit millis() wrap.
  imdcan::Receiver w;
  feed(w, srv.info(healthy()), 0xFFFFFF00u);
  TEST_ASSERT_TRUE(w.level(0x00000100u) == Level::Ok);
}

static void test_ignores_other_and_short_frames() {
  imdcan::Receiver rx;
  const uint8_t d[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  TEST_ASSERT_FALSE(rx.feed(0x123, d, 8, 0));
  TEST_ASSERT_FALSE(rx.feed(0x23, d, 5, 0));       // IMD response: not for us
  TEST_ASSERT_FALSE(rx.feed(imdcan::kIdInfo, d, 5, 0));
  TEST_ASSERT_FALSE(rx.feed(imdcan::kIdDetail, d, 7, 0));
  TEST_ASSERT_TRUE(rx.level(0) == Level::Lost);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_healthy_info_and_detail);
  RUN_TEST(test_levels_in_priority_order);
  RUN_TEST(test_start_up_is_stale_not_ok);
  RUN_TEST(test_timeouts);
  RUN_TEST(test_ignores_other_and_short_frames);
  return UNITY_END();
}
