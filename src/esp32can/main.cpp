// ESP32 CAN monitor for the IMD (example): listens for the IMD's 0x37 / 0x38 frames, prints a
// status line once a second and on every change, and drives a flag pin while anything needs
// attention. Copy lib/imd_can_rx into your own ESP32 project to do the same there.
//
// Hardware: any ESP32 with a 3.3 V CAN transceiver (SN65HVD230 / TJA1051T-3 module) on the pins
// below, CANH / CANL to the bus the IMD is on (IMD J2 pins 6 / 5). 500 kbit/s = the IMD default.
//
// Listen-only by default: this node never transmits, not even ACK bits or error frames, so it
// cannot disturb the truck's bus. On a bench bus with only the IMD and this ESP32, set
// LISTEN_ONLY to false, otherwise nobody acknowledges the IMD's frames.
#include <Arduino.h>
#include "driver/twai.h"
#include "imd_can_rx.h"

// ---- settings
constexpr gpio_num_t CAN_TX_PIN = GPIO_NUM_5;
constexpr gpio_num_t CAN_RX_PIN = GPIO_NUM_4;
constexpr int FLAG_PIN = 2;               // high while WARNING or worse (-1 = not used); GPIO2 = LED on many dev boards
constexpr bool LISTEN_ONLY = true;
constexpr bool FLAG_STALE = false;        // also flag "no fresh reading" (start-up, inhibit)

static imdcan::Receiver rx;

static bool needsAttention(imdcan::Level l) {
  switch (l) {
    case imdcan::Level::Lost:
    case imdcan::Level::DeviceError:
    case imdcan::Level::Fault:
    case imdcan::Level::Warning:
      return true;
    case imdcan::Level::NotMeasuring:
    case imdcan::Level::Stale:
      return FLAG_STALE;
    case imdcan::Level::Ok:
      return false;
  }
  return true;
}

static void printKohm(const char* name, uint16_t k) {
  Serial.print(name);
  if (k == imdcan::kOpenK) Serial.print("open");
  else if (k == imdcan::kNoResultK) Serial.print("-");
  else { Serial.print(k); Serial.print('k'); }
}

static void printStatus(uint32_t now) {
  const imdcan::Level l = rx.level(now);
  const imdcan::Status& s = rx.status();
  Serial.print("IMD ");
  Serial.print(imdcan::levelName(l));
  if (s.haveInfo) {
    Serial.print(" Riso=");
    if (s.risoK >= 50000) Serial.print(">50M");
    else { Serial.print(s.risoK); Serial.print('k'); }
    Serial.printf(" imc=%04X vifc=%04X", s.imc, s.vifc);
  }
  if (rx.detailFresh(now)) {
    printKohm(" Rp=", s.rpK);
    printKohm(" Rn=", s.rnK);
    Serial.printf(" Vbus=%u.%u diag=%04X", s.vbusDv / 10, s.vbusDv % 10, s.diag);
  }
  Serial.printf(" frames=%lu\n", (unsigned long)s.infoCount);
}

static bool startCan() {
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(
      CAN_TX_PIN, CAN_RX_PIN, LISTEN_ONLY ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL);
  g.rx_queue_len = 32;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
  // Hardware filter: standard IDs 0x30-0x3F only (0x37 = 0b011_0111 and 0x38 = 0b011_1000 differ
  // in the low four bits, so those are "don't care"); the receiver ignores the other IDs in it.
  // Single-filter layout for standard frames: ID in bits 31..21, a mask bit of 1 = don't care.
  twai_filter_config_t f;
  f.acceptance_code = (uint32_t)0x30 << 21;
  f.acceptance_mask = ~(((uint32_t)0x7F0) << 21);
  f.single_filter = true;
  return twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK;
}

void setup() {
  Serial.begin(115200);
  if (FLAG_PIN >= 0) {
    pinMode(FLAG_PIN, OUTPUT);
    digitalWrite(FLAG_PIN, HIGH);         // flagged until the IMD has been heard
  }
  Serial.printf("IMD CAN monitor, 500 kbit/s, %s\n", LISTEN_ONLY ? "listen-only" : "normal mode");
  if (!startCan()) Serial.println("CAN start FAILED - check the pins / transceiver");
}

void loop() {
  const uint32_t now = millis();

  twai_message_t m;
  while (twai_receive(&m, pdMS_TO_TICKS(10)) == ESP_OK) {
    if (!m.extd && !m.rtr) rx.feed((uint16_t)m.identifier, m.data, m.data_length_code, millis());
  }

  // Bus-off (normal mode only): recover and restart.
  twai_status_info_t st;
  if (twai_get_status_info(&st) == ESP_OK) {
    if (st.state == TWAI_STATE_BUS_OFF) twai_initiate_recovery();
    else if (st.state == TWAI_STATE_STOPPED) twai_start();
  }

  const imdcan::Level l = rx.level(now);
  if (FLAG_PIN >= 0) digitalWrite(FLAG_PIN, needsAttention(l) ? HIGH : LOW);

  static imdcan::Level last = imdcan::Level::Ok;
  static uint32_t tPrint = 0;
  if (l != last || now - tPrint >= 1000) {
    last = l;
    tPrint = now;
    printStatus(now);
  }
}
