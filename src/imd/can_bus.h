// Classic CAN on FDCAN1 (STM32G0B1: PB8 = RX, PB9 = TX, AF3) through the ISO1042 isolated
// transceiver. Polled, no interrupts. On parts without FDCAN (the G031 bench Nucleo) every call
// is a no-op that reports "not available".
#pragma once
#include <stdint.h>

namespace canbus {

// bitrate 250000 or 500000. Only standard ID rxId is received (everything else is filtered out
// in hardware). Returns false if CAN is not available or the timing does not fit the clock.
bool begin(uint32_t bitrate, uint16_t rxId);
void end();
bool available();   // begin() succeeded

// Queues one classic data frame (11-bit ID, 0..8 bytes). False if the TX FIFO is full / bus off.
bool send(uint16_t id, const uint8_t* data, uint8_t len);
// Takes one received frame. False if none.
bool receive(uint16_t* id, uint8_t* data, uint8_t* len);

// Call often: restarts the controller after bus-off (at most once a second).
void poll(uint32_t nowMs);
// Bus-off or error-passive right now (no ACK / wiring / termination problem).
bool faulty();

}  // namespace canbus
