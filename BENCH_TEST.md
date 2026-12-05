# Bench test: IMD firmware on a Nucleo-G031K8 (no HV)

Runs the real IMD firmware (`pio run -e imd_nucleo_g031`) on a Nucleo-G031K8 (the rev A MCU; the
board now uses the pin-compatible STM32G0B1, which adds CAN) against a **scaled low-voltage model** of
the measurement bridge. Nothing here is above 5 V. Section 7 repeats it on a Nucleo-G0B1RE to test CAN.

What it proves before any IMD board exists: the ADS1220 driver, the P/N measurement cycle, the
bridge solve, speed start, OKHS trip and recovery, earth-connection (E/KE) detection, dead-switch
detection, inhibit, contactor scope, VBUS-transient handling and the 60 s stale warning, both
calibration steps, the MHS PWM encoding (cross-checked with the M5Dial decoder), the `$IMD`
status frames with the warning flag and diagnostic word, the threshold settings and (section 7) the
iso165C-compatible CAN messages.

What it does not prove: anything HV (isolation, creepage, the TPSI2140, the dividers' voltage
coefficient), the isolated supply, the IR155-style 12 V output stage.

## 1. The scaling trick

The firmware multiplies every ADC reading by the divider gain 4.818 M / 18 k = **267.67**. On the
bench the ADC reads the model's nodes directly, so:

- a **1.5 V AA cell** is a ~400 V pack (1.5 x 267.67 = 401.5 V);
- every **resistance** in the model is the real value **/ 100**, every **capacitance x 100** (same
  time constants). Readings and `CAL BRIDGE` values are in real-board units, i.e. bench ohms x 100.

| Real board | Bench model |
|---|---|
| Pack 400 V | AA cell, 1.5 V |
| R0 480 k (each side) | 4.7 k + the 4066 switch (~50-100 ohm) |
| E divider 4.818 M, KE divider 4.818 M | 47 k + 1.2 k each |
| Y-capacitance 200 nF | 22 uF (electrolytic is fine) |
| Leakage Rp / Rn | test resistor / 100 (table in section 5) |
| Rcal 1 M | 10 k, measured with the Fluke |
| TPSI2140 x 2 | 74HC4066 (two of its four switches) |

## 2. Parts

- Nucleo-G031K8 or Nucleo-G0B1RE (section 3.1b; needed for the CAN test), USB cable (power,
  programming and serial all over the ST-Link USB).
- For CAN: a 3.3 V CAN transceiver module (SN65HVD230 type) and a USB-CAN adapter (CANable / PCAN).
- ADS1220 breakout module, 3.3 V. Check its schematic: **CLK tied to DGND** (internal oscillator),
  REFP0/REFN0 not tied to anything that would load the inputs, no input dividers on AIN0-2.
- 74HC4066 (DIP-14; a CD74HCT4066 also works, powered from 5 V: section 3.1b), breadboard, jumper wires.
- 1 % resistors: 2 x 4.7 k, 2 x 47 k, 2 x 1.2 k, 2 x 10 k (VISO divider), 10 k (Rcal), 100 ohm,
  1 k, 3 x 10 k pull-downs, 3 x 1 k (LEDs), and the leakage set in section 5.
- 22 uF capacitor, 3 LEDs, AA cell + holder, a push button, the Fluke.
- Optional: oscilloscope or the M5Dial (section 6.9).

## 3. Wiring

### 3.1 Nucleo to the rest

| Nucleo pin | Port | Firmware use | Connect to |
|---|---|---|---|
| A2 | PA4 | ADC_CS | ADS1220 CS |
| A3 | PA5 | SPI SCK | ADS1220 SCLK |
| A6 | PA6 | SPI MISO | ADS1220 DOUT/DRDY |
| A7 | PA7 | SPI MOSI | ADS1220 DIN |
| D6 | PB0 | ADC_DRDY | ADS1220 DRDY |
| 3V3, GND | | | ADS1220 AVDD+DVDD, AVSS+DGND; 74HC4066 VDD (pin 14), VSS (pin 7) |
| D3 | PB1 | R0P_EN | 74HC4066 control 1 (pin 13) |
| D7 | PB2 | R0N_EN | 74HC4066 control 2 (pin 5) |
| A0 | PA0 | VISO_MON | middle of 10 k / 10 k from the Nucleo **5V** pin to GND (reads as VISO 5.0 V) |
| D9 | PA8 | MHS PWM | LED + 1 k to GND, and/or scope / M5Dial (section 6.9) |
| A5 | PA11 | OKHS | LED + 1 k to GND |
| A4 | PA12 | IMD_OK | LED + 1 k to GND |
| D12 | PB4 | CONT1 in | 10 k to GND; jumper to 3V3 = "contactor 1 closed" |
| D11 | PB5 | CONT2 in | 10 k to GND; jumper to 3V3 = "contactor 2 closed" |
| D1 | PB6 | INHIBIT in | 10 k to GND; jumper to 3V3 = inhibit |
| D0 | PB7 | heartbeat | (optional LED + 1 k) |

Serial is PA2/PA3 = the ST-Link USB port: `pio device monitor -b 115200`.
Nucleo-32 boards can have A4/A5 bridged to D4/D5 by solder bridges; check the Nucleo-G031K8 user
manual (UM2591) and leave D4/D5 unconnected.

### 3.1b Nucleo-G0B1RE instead (`pio run -e imd_nucleo_g0b1`, adds CAN)

Same firmware ports, different header positions (UM2324 Rev 5, figure 17). Most are on the
Arduino-style sockets (labelled on the board); five are only on the long ST morpho pin rows: **CN7**
is the left double row, **CN10** the right one, pin 1 at the end nearest the ST-LINK USB
connector. Every morpho pin used here is in the **outer** column (nearest the board edge): CN7 pin 21
(odd pins are outer on CN7) and CN10 pins 12, 14, 22, 24 (even pins are outer on CN10). Count in
twos from the top: CN10 pin 12 is the 6th outer pin, 14 the 7th, 22 the 11th, 24 the 12th; CN7
pin 21 is the 11th outer pin. Female-to-male jumpers fit the morpho pins.

| Firmware port | Use | Nucleo-G0B1RE pin | Connect to |
|---|---|---|---|
| PA4 | ADC_CS | A2 | ADS1220 CS |
| PA5 | SPI SCK | D13 | ADS1220 SCLK (also drives the green LED LD4: it flickers, harmless) |
| PA6 | SPI MISO | D12 | ADS1220 DOUT/DRDY |
| PA7 | SPI MOSI | D11 | ADS1220 DIN |
| PB0 | ADC_DRDY | D10 | ADS1220 DRDY |
| PB1 | R0P_EN | A3 | 74HC4066 pin 13 (control 1) |
| PB2 | R0N_EN | **CN10 pin 22** | 74HC4066 pin 5 (control 2) |
| PA0 | VISO_MON | A0 | middle of 10 k / 10 k from **+5V** to GND |
| PA8 | MHS PWM | D7 | LED + 1 k to GND (and/or scope / M5Dial) |
| PA11 | OKHS | **CN10 pin 14** | LED + 1 k to GND |
| PA12 | IMD_OK | **CN10 pin 12** | LED + 1 k to GND |
| PB4 | CONT1 in | D5 | 10 k to GND; jumper to 3V3 = contactor 1 closed |
| PB5 | CONT2 in | D4 | 10 k to GND; jumper to 3V3 = contactor 2 closed |
| PB6 | INHIBIT in | **CN10 pin 24** | 10 k to GND; jumper to 3V3 = inhibit |
| PB7 | heartbeat | **CN7 pin 21** | optional LED + 1 k |
| PB8 | CAN RX | D15 | CAN transceiver module RX (CRX / R) |
| PB9 | CAN TX | D14 | CAN transceiver module TX (CTX / D) |
| | 3.3 V | +3V3 (power socket) | ADS1220 AVDD + DVDD, 74HC4066 pin 14, CAN module VCC, input jumpers |
| | 5 V | +5V (power socket) | top of the VISO 10 k / 10 k only |
| | GND | GND (power socket) | everything else |

Leave A4/A5 unconnected: on this board they can be bridged to PB9/PB8 (the CAN pins). Serial is
PA2/PA3 = the ST-Link USB port, as on the G031.

**74HC4066 (DIP-14)**, notch to the left, pin 1 bottom-left, counting anticlockwise:

```
            14  13  12  11  10   9   8
           VCC  1C  4C  4A  4B  3B  3A
          +--------------------------+
          |)  74HC4066               |
          +--------------------------+
            1A  1B  2B  2A  2C  3C  GND
             1   2   3   4   5   6   7
```

- Pin 14 to 3V3, pin 7 to GND, 100 nF across them right at the chip.
- **CD74HCT4066 (HCT, e.g. Digi-Key 296-2122-5-ND) instead: pin 14 to +5V, not 3V3.** HCT parts are
  only specified at 4.5-5.5 V. Same pinout. The 3.3 V control signals still work (HCT reads above
  2.0 V as high), the 1.5 V bench signals are well inside a 0-5 V supply, and the ~70 ohm switch
  resistance matches the HC part (`CAL BRIDGE` absorbs it). Everything else stays as written; the
  ADS1220 stays on 3V3.
- Switch 1 (R0P): pin 1 to the 4.7 k from HVP, pin 2 to E. Control pin 13 from A3.
- Switch 2 (R0N): pin 4 to E, pin 3 to the 4.7 k to GND. Control pin 5 from CN10 pin 22.
- **Tie the unused controls (pins 6 and 12) to GND**: floating CMOS inputs switch at random. Pins
  8-11 (switches 3 and 4) stay unconnected.
- A switch conducts both ways, so which side is "A" or "B" does not matter.

**ADS1220 breakout**: the common purple module has DRDY, MISO (= DOUT), MOSI (= DIN), SCLK, CS, CLK,
DVDD, DGND on one side and AIN0-AIN3, REFN0, REFP0, AVDD, AGND on the other, no regulator, separate
analog / digital supplies: **DVDD and AVDD both to 3V3**, DGND and AGND to GND, CLK to GND, AIN3 /
REFN0 / REFP0 unconnected. Before wiring, check with the meter (unpowered) that AIN0-AIN2 read open
to AGND (a slowly rising reading = a small capacitor, fine; a steady kOhm value = a resistor that
would load the bridge). Other modules: names vary (check the silkscreen and schematic). Wire CS, SCLK,
DIN, DOUT (sometimes DOUT/DRDY or MISO) and DRDY as in the table. If the module brings out CLK, tie
it to GND (internal oscillator). AIN0 = HVP, AIN1 = E, AIN2 = KE, AIN3 unconnected. If it has an
on-board 3.3 V regulator, feed its VCC from 3V3 anyway (or 5V if it requires it; the logic is then
still 3.3 V only if the module says so - **check before connecting a 5 V-powered module to the
Nucleo**).

### 3.2 The bridge model

```
   AA (+) ── HVP ───────────────┬──────────────┬───────────── AIN0  (VBUS)
   AA (-) ── GND (= HV-)        │              │
                               4.7k (R0P)     Rp (socket)
                                │              │
                    4066 sw1 (ctrl D3)         │
                                │              │
           AIN1 ── E ───────────┴──[JE]── CH ──┴──[JKE]── KE ── AIN2
                   │                      │                │
            47k+1.2k                  Rn (socket)      47k+1.2k
                   │                   22 uF               │
                  GND                     │               GND
                   │                     GND
            4066 sw2 (ctrl D7) from E, then 4.7k (R0N) to GND
```

- CH is the "chassis". JE and JKE are jumpers: the two chassis wires. Pulling one = a broken wire.
- R0P: HVP -> 4.7 k -> 4066 switch 1 -> E. R0N: E -> 4066 switch 2 -> 4.7 k -> GND.
- Rp from HVP to CH, Rn from CH to GND: leave empty for "no leakage".
- Optional for the transient test (6.8): 100 ohm in series between the cell and HVP, plus a push
  button that puts 1 k from HVP to GND (a ~9 % "acceleration" sag while pressed).

## 4. Build and flash

```
pio run -e imd_nucleo_g031 -t upload
pio device monitor -b 115200
```

You should see the banner (`OpenIMD fw 2.0 start, ADS1220 ok`), the calibration and settings lines
(`CFG ... ERR=150/V WARN=500/V MEAN=2 (trips after 2) CAN=n/a`), a `$IMD,2,...` frame every 0.5 s and a `# IMD ...`
line every second. `LOG OFF` silences the `#` lines. Until both calibration steps are done the frame's
last field (diag) shows `0080` (not calibrated).

## 5. Expected readings

Firmware readings are real-board units (bench x 100). With the AA cell (~400 V equivalent):

The `Cy=` field of the status line is the bench capacitance / 100 (resistances are scaled down 100
times, capacitances up 100 times for the same time constants): with nothing fitted it shows -1 (too
small to resolve); a 22 uF electrolytic from CH to GND should read about 220 nF.

| Bench Rp | Bench Rn | Expect Rp | Expect Rn | ohm/V at 400 V | OKHS |
|---|---|---|---|---|---|
| open | open | INF or very high | INF or very high | - | on |
| 200 k | 200 k | ~20 M | ~20 M | 50 k | on |
| 10 k | open | ~1 M | high | 2.5 k | on |
| 2 k | open | ~200 k | high | 500 | on; warning flag 80 / `warn=1` (right at the 500 ohm/V warning level: may toggle) |
| 1 k | open | ~100 k | high | 250 | on, `warn=1` |
| 680 ohm | open | ~68 k | high | 170 | stays on if it was on; does **not** come on from a cold start (needs 187.5 ohm/V = 75 k): hysteresis |
| 470 ohm | open | ~47 k | high | 117 | **off** after 2 cycles (error threshold 150 ohm/V = 60 k) |
| open | 470 ohm | high | ~47 k | 117 | **off** |

High values (> ~5 M real) are imprecise by design: the board's own 2.4 M dividers dominate there.

## 6. Tests

Tick each one; note the status line / frame when something looks wrong.

1. **No ADC.** Before wiring the ADS1220: banner says `NOT RESPONDING`; frames show `DEV`, MHS LED
   flickers at 40 Hz (looks steadily half-lit), OKHS and IMD_OK LEDs off.
2. **No pack.** ADS1220 wired, cell out: `DEV` (Vbus below 20 V), OKHS off.
3. **Healthy start.** Cell in, Rp/Rn open: the first cycle (~1.2 s) gives `SSTG` (30 Hz), OKHS still
   off; then `NORM`, OKHS on. Vbus ~400 (cell voltage x 267.67).
4. **Calibration** (DESIGN_NOTES "Calibration", bench units):
   - Measure the cell with the Fluke, e.g. 1.502 V -> 1.502 x 267.67 = 402.0.
   - Jumper E and KE to HVP (JE/JKE stay in): `CAL GAIN 402.0` -> `CAL OK`.
   - Remove that jumper. Rcal 10 k from HVP to CH, Rp/Rn empty. Measure Rcal, e.g. 9.98 k ->
     `CAL BRIDGE 998k` -> `CAL OK`, R0 ~470-480 k (the 4066's on-resistance is included: that is
     what calibration is for), Rdiv ~2.41 M.
   - `CAL` shows `steps=GB`. Remove Rcal.
5. **Leakage table.** Work down section 5. Rp/Rn should be within a few % (better at the low
   values). OKHS must drop for the 470 ohm rows and come back once the resistor is removed.
6. **Broken chassis wire.** Pull JE: within two cycles `EARTH`, MHS 50 Hz, OKHS off. Refit, it
   recovers. Same with JKE.
7. **Dead R0 switch.** Unplug the D3 wire and tie 4066 pin 13 to GND: after 3 unsolvable cycles
   `DEV`. Restore.
8. **Inhibit / scope / transients.**
   - D1 jumper to 3V3: both 4066 controls go low (meter on pins 13 and 5), last state held, flag 08
     in the frame. Remove: measuring resumes, no `DEG`.
   - D12 jumper to 3V3: the cycle restarts and the next result is labelled `scope=system` (frame
     flag 01). Remove.
   - Fit the 100 ohm series resistor. Press the button for a second now and then: `restarts=`
     counts up, no result is taken across a press. Keep pressing on and off for over 60 s:
     `state=DEGRADED` / frame state `DEG`, OKHS keeps its last value. Stop: it clears.
9. **MHS against the decoder.** D9 to the M5Dial input (G1) directly (3.3 V logic, common GND) with
   `INPUT_INVERTED = false` in `src/m5dial/main.cpp`. The M5Dial should print the same mode and
   about the same R as the `# IMD` line, for every row of section 5.
10. **Frames.** Copy a few `$IMD` lines from the monitor. Each should match the `# IMD` line, `seq`
    should go up by one, and the checksum must be right (the economizer's `imd` command will count
    `bad=` frames once stacked).
11. **Thresholds and diagnostics.**
    - 1 k from HVP to CH: `warn=1`, frame flags include 80, OKHS stays on. Remove: it clears.
    - `CFG ERR 150k`: with the 1 k still in (~100 k real) OKHS drops within 2 cycles although
      100 k is above the default 150 ohm/V (60 k); `CFG ERR 150/V` restores it. `CFG WARN 400k`, `CFG MEAN 3`: shown
      by `CFG`, kept after a reset (power-cycle the Nucleo).
    - Pull the cell: diag `0008` (no HV). Pull the ADS1220 VDD wire: `0001` within a cycle, back when
      reconnected (the firmware retries every 5 s).

Not testable here: the R0 interlock (no command can request both switches; it guards against a code
bug), the watchdog (needs a deliberately hung build), anything on the HV side of the real board.

## 7. CAN on a Nucleo-G0B1RE

Same bridge model, same firmware with CAN: `pio run -e imd_nucleo_g0b1 -t upload`, wired as in
section 3.1b.

- CAN: PB8 = D15 (RX), PB9 = D14 (TX) to a 3.3 V CAN transceiver module (SN65HVD230 or similar),
  and that to a USB-CAN adapter (CANable / PCAN) at 500 kbit/s, 120 ohm at each end of the short bus.
- Every second an ID 0x37 frame, 6 bytes: R_ISO kOhm (little-endian), IMC_STATUS, VIFC_STATUS. With
  the 1 k row: ~100 (0x64 0x00) and IMC_STATUS bit 5 (warning). With 470 ohm: ~47 and bit 0.
- Send ID 0x22 `35 00 00 00 00` (get R_ISO): reply 0x23 `35 <kOhm lo> <kOhm hi> <side> <count>`.
- Send `28 FA 00 00 00` (error threshold 250 k): reply echoes it, `CFG` shows `ERR=250k`.
  `CA 01 FF FF 00` locks: the same set command now returns `FF E8 03 28 00` (error 1000). `CA 00 00 00 00`
  unlocks.
- Send `CB 00 00 00 00` (measurement off): R0 switches stop, VIFC_STATUS bit 0 set, diag 1000.
  `CB 01 00 00 00` resumes.
- `CFG CAN DETAIL ON`: an extra ID 0x38 frame (Rp, Rn, VBUS, diag). Unplug the adapter: after the
  transmit errors diag bit 0800 appears; plug it back and it clears.

## 8. After the bench

Record Rp/Rn for each row, the CAL result and anything odd in an issue or in `DESIGN_NOTES.md`.
Once the truck's Y-capacitance is measured (bus-side test), set `maxPhaseMs` from it and repeat the
healthy and 470 ohm rows with that capacitance scaled onto the bench: C_bench = C_truck x 100.
