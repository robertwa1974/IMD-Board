#include "can_bus.h"
#include <Arduino.h>

#if defined(FDCAN1) && defined(HAL_FDCAN_MODULE_ENABLED)

// The core's shared TIM16/TIM17/FDCAN interrupt handlers (HardwareTimer.cpp) reference these.
// We poll and never enable FDCAN interrupts, so they stay null.
extern "C" {
FDCAN_HandleTypeDef* phfdcan1 = nullptr;
#if defined(FDCAN2)
FDCAN_HandleTypeDef* phfdcan2 = nullptr;
#endif
}

namespace canbus {

namespace {
FDCAN_HandleTypeDef h;
bool up = false;
uint32_t tRecover = 0;

const uint32_t kDlc[9] = {FDCAN_DLC_BYTES_0, FDCAN_DLC_BYTES_1, FDCAN_DLC_BYTES_2,
                          FDCAN_DLC_BYTES_3, FDCAN_DLC_BYTES_4, FDCAN_DLC_BYTES_5,
                          FDCAN_DLC_BYTES_6, FDCAN_DLC_BYTES_7, FDCAN_DLC_BYTES_8};
}  // namespace

bool begin(uint32_t bitrate, uint16_t rxId) {
  end();
  // Kernel clock = PCLK (64 MHz on this board). 16 time quanta per bit, sample point 87.5 %
  // (seg1 13 + sync 1, seg2 2) - the usual automotive setting at 250 k and 500 k.
  RCC_PeriphCLKInitTypeDef pc = {};
  pc.PeriphClockSelection = RCC_PERIPHCLK_FDCAN;
  pc.FdcanClockSelection = RCC_FDCANCLKSOURCE_PCLK1;
  if (HAL_RCCEx_PeriphCLKConfig(&pc) != HAL_OK) return false;
  const uint32_t clk = HAL_RCC_GetPCLK1Freq();
  const uint32_t tq = bitrate * 16u;
  if (bitrate == 0 || clk % tq != 0 || clk / tq < 1 || clk / tq > 512) return false;

  __HAL_RCC_FDCAN_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  GPIO_InitTypeDef g = {};
  g.Pin = GPIO_PIN_8 | GPIO_PIN_9;
  g.Mode = GPIO_MODE_AF_PP;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  g.Alternate = GPIO_AF3_FDCAN1;
  HAL_GPIO_Init(GPIOB, &g);

  h = FDCAN_HandleTypeDef();
  h.Instance = FDCAN1;
  h.Init.ClockDivider = FDCAN_CLOCK_DIV1;
  h.Init.FrameFormat = FDCAN_FRAME_CLASSIC;
  h.Init.Mode = FDCAN_MODE_NORMAL;
  h.Init.AutoRetransmission = ENABLE;
  h.Init.TransmitPause = DISABLE;
  h.Init.ProtocolException = DISABLE;
  h.Init.NominalPrescaler = clk / tq;
  h.Init.NominalSyncJumpWidth = 2;
  h.Init.NominalTimeSeg1 = 13;
  h.Init.NominalTimeSeg2 = 2;
  h.Init.DataPrescaler = 1;
  h.Init.DataSyncJumpWidth = 1;
  h.Init.DataTimeSeg1 = 1;
  h.Init.DataTimeSeg2 = 1;
  h.Init.StdFiltersNbr = 1;
  h.Init.ExtFiltersNbr = 0;
  h.Init.TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION;
  if (HAL_FDCAN_Init(&h) != HAL_OK) return false;

  FDCAN_FilterTypeDef f = {};
  f.IdType = FDCAN_STANDARD_ID;
  f.FilterIndex = 0;
  f.FilterType = FDCAN_FILTER_MASK;
  f.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
  f.FilterID1 = rxId;
  f.FilterID2 = 0x7FF;
  if (HAL_FDCAN_ConfigFilter(&h, &f) != HAL_OK) return false;
  if (HAL_FDCAN_ConfigGlobalFilter(&h, FDCAN_REJECT, FDCAN_REJECT, FDCAN_REJECT_REMOTE,
                                   FDCAN_REJECT_REMOTE) != HAL_OK)
    return false;
  if (HAL_FDCAN_Start(&h) != HAL_OK) return false;
  up = true;
  return true;
}

void end() {
  if (up) {
    HAL_FDCAN_Stop(&h);
    HAL_FDCAN_DeInit(&h);
  }
  up = false;
}

bool available() { return up; }

bool send(uint16_t id, const uint8_t* data, uint8_t len) {
  if (!up || len > 8 || HAL_FDCAN_GetTxFifoFreeLevel(&h) == 0) return false;
  FDCAN_TxHeaderTypeDef th = {};
  th.Identifier = id & 0x7FFu;
  th.IdType = FDCAN_STANDARD_ID;
  th.TxFrameType = FDCAN_DATA_FRAME;
  th.DataLength = kDlc[len];
  th.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  th.BitRateSwitch = FDCAN_BRS_OFF;
  th.FDFormat = FDCAN_CLASSIC_CAN;
  th.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  th.MessageMarker = 0;
  uint8_t buf[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  for (uint8_t i = 0; i < len; i++) buf[i] = data[i];
  return HAL_FDCAN_AddMessageToTxFifoQ(&h, &th, buf) == HAL_OK;
}

bool receive(uint16_t* id, uint8_t* data, uint8_t* len) {
  if (!up || HAL_FDCAN_GetRxFifoFillLevel(&h, FDCAN_RX_FIFO0) == 0) return false;
  FDCAN_RxHeaderTypeDef rh;
  uint8_t buf[64];
  if (HAL_FDCAN_GetRxMessage(&h, FDCAN_RX_FIFO0, &rh, buf) != HAL_OK) return false;
  uint32_t n = rh.DataLength;
  if (n > 15) n >>= 16;  // older HAL versions encode the DLC in bits 16..19
  if (n > 8) n = 8;
  for (uint32_t i = 0; i < n; i++) data[i] = buf[i];
  *len = (uint8_t)n;
  *id = (uint16_t)rh.Identifier;
  return rh.IdType == FDCAN_STANDARD_ID && rh.RxFrameType == FDCAN_DATA_FRAME;
}

void poll(uint32_t nowMs) {
  if (!up) return;
  FDCAN_ProtocolStatusTypeDef ps;
  if (HAL_FDCAN_GetProtocolStatus(&h, &ps) != HAL_OK) return;
  // Bus-off leaves the controller in INIT; clearing INIT starts the 128 x 11 recessive-bit
  // recovery sequence. Rate-limited so a shorted bus does not keep it busy.
  if (ps.BusOff && nowMs - tRecover >= 1000) {
    tRecover = nowMs;
    CLEAR_BIT(h.Instance->CCCR, FDCAN_CCCR_INIT);
  }
}

bool faulty() {
  if (!up) return false;
  FDCAN_ProtocolStatusTypeDef ps;
  if (HAL_FDCAN_GetProtocolStatus(&h, &ps) != HAL_OK) return true;
  return ps.BusOff || ps.ErrorPassive;
}

}  // namespace canbus

#else  // no FDCAN on this part (STM32G031 bench build)

namespace canbus {
bool begin(uint32_t, uint16_t) { return false; }
void end() {}
bool available() { return false; }
bool send(uint16_t, const uint8_t*, uint8_t) { return false; }
bool receive(uint16_t*, uint8_t*, uint8_t*) { return false; }
void poll(uint32_t) {}
bool faulty() { return false; }
}  // namespace canbus

#endif
