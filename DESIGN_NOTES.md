# OpenIMD: design notes (rev A, first pass: schematic, PCB, firmware)

Companion to `HANDOFF.md` (requirements) and `hw/design.py` (the netlist, single source of truth).
Everything here is for a 96S NMC pack (max 403 V), designed to the 450 V class. The 800 V option was
dropped (2026-11-26). Values marked **verify** were not checked against a primary source.

## Workflow

```
cd hw
python gen_lib.py      # imd.kicad_sym (UCC12050, TPSI2140-Q1), imd.pretty (DWQ0011A footprint)
python gen_sch.py      # imd.kicad_sch from design.py  (do not hand-edit the .kicad_sch)
kicad-cli sch export netlist -o imd.net imd.kicad_sch && python check_netlist.py
kicad-cli sch erc -o erc.rpt imd.kicad_sch
kicad-cli sch export pdf -o imd_schematic.pdf imd.kicad_sch
```
Same scripts and conventions as the economizer repo. `design.py` also refuses any non-barrier part
that touches both the LV and HV domains.

State at writing (2026-11-30, peer-review fixes): 143 symbols, 92 nets, netlist matches design.py, ERC 0 violations.

## Domains

| Domain | Reference | Contents |
|---|---|---|
| LV | GND (chassis, via the 12 V system) | Stack header, stand-alone connector, buck, 3.3 V LDO, MHS/OKHS drivers, isolator side 2 |
| HV | GND_HV = HV- terminal | UCC12050 secondary, LP5907, STM32G0B1, ADS1220, sense dividers, TPSI2140 primaries, isolator side 1 |
| E/KE | chassis (separate wires) | Reaches the HV domain only through MOhm strings and the R0 switches |

Barrier parts: U3 UCC12050 (power), U4 ISO7763F, U5 ISO7721, U12 ISO1042 (CAN), and the two TPSI2140
(switch side vs primary side). Package creepage >= 8 mm. On the PCB the pad-to-pad gap under the
SOIC-16W parts (U3, U4) is 7.25 mm, 8.85 mm under the SOIC-8W parts (U5, U12) and 8.1 mm across the
TPSI2140s; milled slots that run past both ends of every barrier pin row make the surface path longer
than that (section "PCB").

## Changes from HANDOFF.md

- **R0 switches: TI TPSI2140-Q1 instead of PhotoMOS.** 1200 V standoff, 130 ohm, avalanche rated
  (2 mA / 5 s), AEC-Q100, made for exactly this job (TI markets it for insulation-resistance
  monitoring). Driven straight from an MCU pin (EN >= 2.1 V), VDD 4.5-20 V from VISO_HV, 9 mA when on,
  no LED resistor. I could not confirm a >= 1000 V PhotoMOS datasheet from here.
- **External ADC (ADS1220)** rather than STM32 oversampling: at the 100 ohm/V threshold the Vp/Vn
  ratio moves by a few percent, so offset/gain drift and reference noise dominate. ADS1220: 24-bit,
  internal 2.048 V reference, 4 single-ended inputs, 50/60 Hz rejection at 20 SPS.
- **Chassis-loss detection via two dividers (E and KE)**, see below.
- **UART pin naming** in the stacking table was reversed in the handoff; fixed (see HANDOFF.md section 6).

## Measurement front end

### Sense dividers
Each: 4 x 1.2 MOhm 1206 + 18 kOhm 0.1 % bottom + 1 k / 100 nF anti-alias.

- Full scale = 2.048 V x 4.818 M / 18 k = **548 V**. 400 V reads 1.49 V.
- 112 V per 1206 at 450 V. The 1.2M sense strings use Yageo's high-voltage RV1206 series (500 V per
  part, C118024) for margin against transients and contamination. The 120k R0 parts are 1206 thick
  film: at 120k any 1206 is power-limited to ~173 V (sqrt(0.25 W x 120k)) and they see 112 V / 0.1 W.
  One shorted part still leaves >= 3.6 MOhm.
- RC corner ~90 Hz (18 k || 4.8 M with 1 k + 100 nF). Inverter noise filtering is mostly digital.
- No input clamps: a failed bottom resistor still leaves 4.8 MOhm in series (<= 94 uA into the ADC's
  ESD structure), so a clamp's leakage error (uA x 18 k = several mV) would cost more than it saves.

| Channel | ADS1220 input | Measures |
|---|---|---|
| VBUS | AIN0 | HV+ to HV- (pack side) |
| VE   | AIN1 | E (chassis wire 1) to HV- |
| VKE  | AIN2 | KE (chassis wire 2) to HV- |
| -    | AIN3 | Unused, floating (the bus-side weld-detect divider was dropped to fit the board) |

### R0 bridge
- R0P: HV+ -> 4 x 120 k -> TPSI2140 (U8) -> E.   R0N: E -> TPSI2140 (U9) -> 4 x 120 k -> HV-.
  (TPSI2140 S1/S2 are interchangeable: back-to-back MOSFETs.)
- R0 = 480 k. With R0N on and both chassis dividers (4.818 M || 4.818 M = 2.409 M) the worst-case
  isolation the IMD itself imposes is 480 k || 2.409 M = 400 k = **889 ohm/V at 450 V** (> 500 ohm/V).
- R0 string worst case (chassis hard-shorted to one rail): 450^2 / 480 k = 0.42 W total,
  105 mW per 1206 (rated 250 mW).
- Settling (handoff example, Y = 200 nF, Rp = Rn = 20 M, Rdiv = 2.4 M): tau ~ 80 ms per phase.
  **Measure the real Y-capacitance before choosing firmware timing.**
- `1/Rn = x - 1/Rdiv` from the handoff with Rdiv = 2.409 M (both dividers).
- **Calibration:** strings and 18k bottoms are 1 % parts, so the three channels match only to ~1 %
  and R0 / Rdiv are only known to ~1 %. A one-time bench calibration fixes both (see "Calibration").
  The Vbus divider is across the pack and does not enter the chassis equations.

### Chassis-connection (E/KE) monitoring
E carries the R0 switches; KE only has its own divider. Both should read the same chassis voltage.
- E wire broken: during the R0P phase, E is pulled towards HV+ through R0 alone (VE ~ 0.9 x Vbus)
  while KE still reads the true chassis -> large mismatch.
- KE wire broken: VKE falls to 0 V while VE does not.
- Mismatch beyond tolerance -> MHS 50 Hz "earth connection fault", OKHS low.
  This meets the handoff requirement that a broken chassis wire never reads as perfect isolation.

### Device self-tests (firmware)
- R0 switch stuck open: VE does not move between phases -> device error (40 Hz).
- R0 switch stuck closed: both phases give the same ratio -> device error.
- VISO monitor (PA0, VISO/2): outside 4.5-5.6 V -> device error.
- ADS1220: registers read back at start (retried every 5 s if dead), conversion timeout, and every
  10 s its own AVDD measured against its internal reference ((AVDD-AVSS)/4 monitor): outside
  3.0-3.6 V means the LDO or the reference is wrong -> device error.
- HV- tap open: the HV domain floats, VBUS reads ~0 -> device error.
- A watchdog reset is reported at start-up (not a fault by itself, but it should never happen).
All of these are bits of the diagnostic word in the UART frame and on CAN (section "UART protocol",
`Diag` in `imd_proto.h`), so a device error says why.

## Barrier and supplies

- **UCC12050** (U3; UCC12051-Q1 for automotive): SEL tied to VISO -> 5.0 V (datasheet: 4.7-5.3 V,
  above the TPSI2140's 4.4 V UVLO). EN pulled up; SYNC (pin 4) tied to GNDP for the internal
  oscillator; ~SYNC_OK (pin 5, open-drain diagnostic) deliberately unconnected. Datasheet: 1697 VDC
  working, ~3.5 pF barrier, no-load input 50 mA at 5 V.
  Input and output caps (C10, C12) are 1206 10 uF 50 V X5R: an 0805 10 uF loses roughly half its value
  at 5 V bias, and the datasheet asks for a real 10 uF on each side. The output has a second one in
  parallel (C35): one keeps ~7 uF at 5 V bias against TI's 5-20 uF effective, two give ~14 uF.
- **12 V input**: the stacking header (12V_STACK, via D1) and the stand-alone J2 (12V_J2, via D8) are
  diode-ORed into VLV, so connecting both can never back-feed the economizer's 12V_PROT through its PTC.
  D2 clamps VLV: SMBJ26A (600 W, breakdown >= 28.9 V, clamp <= 42.1 V). It survives a 24 V jump start
  (ISO 16750-2) and keeps the LMR14206 under its 45 V absolute maximum; the SMAJ24A it replaced
  (breakdown 26.7 V) would have conducted, and failed, on a jump start.
- **ISO7763F** (U4): 3 channels HV->LV (MHS, OKHS, IMD_OK) and 3 LV->HV (CONT1, CONT2, INHIBIT).
  F suffix = outputs default LOW when the other side is dead, so a dead HV side gives MHS = no
  signal, OKHS = low, IMD_OK = low. 1500 Vrms / 2121 VDC working.
- **ISO7721** (U5, non-F so the UART idles high): channel A LV->HV (RX), channel B HV->LV (TX).
- **ISO1042DWVR** (U12, isolated CAN transceiver, reinforced; the ISO1042**B** is the basic-isolation
  version, do not substitute): side 1 (VCC1 3V3_HV, TXD/RXD to PB9/PB8) on the HV side, side 2
  (VCC2 5V_LV) on the LV side. The vehicle CAN sees an ordinary chassis-referenced node and the HV
  domain stays floating. TXD has an internal pull-up: the bus stays recessive while the MCU resets.
- **LMR14206** buck 12 V -> 5 V, values from datasheet Fig. 10: 15 uH, 0.15 uF CBOOT, SS16 catch diode;
  feedback 5.6 k / 1 k (5.05 V, JLCPCB Basic parts instead of the datasheet's 5.62 k / 1.02 k). SHDN via 100 k from VLV (datasheet advice when it may exceed 42 V).
- LV 3.3 V: AP2112K. HV 3.3 V: LP5907 (low noise for MCU + ADC).

Power budget (estimate, 12 V input):

| Load | Estimate |
|---|---|
| UCC12050 no-load | 50 mA @ 5 V |
| HV side (MCU ~3 mA, ADC 0.4 mA, isolators ~6 mA, one TPSI 9-11 mA, LED 1 mA) | ~20 mA @ 5 V -> ~40 mA input at ~50 % |
| LV 3.3 V (isolator side 2, LED) | ~10 mA |
| ISO1042 bus side (5V_LV) | ~10 mA recessive, up to ~70 mA while sending dominant bits (~15 mA average at 2 frames/s) |
| Buck output total | ~115 mA @ 5 V average, ~170 mA peak = 0.6-0.85 W |
| From 12 V (85 % buck) + MHS/OKHS into 2.2 k loads | **~0.8 W, ~70 mA average** |

Within the 1 W budget and the economizer's 0.2 A PTC.

## IR155-style outputs (Q1-Q4)
2N7002 -> BSS84 high-side switch -> 470 ohm 2512 -> output, SMAJ24CA to GND.
- High level into the IR155-standard 2.2 k load: 11.6 V x 2.2/2.67 = **~9.6 V** (IR155: ~Us - 2 V).
- Dead short to GND: 15.6^2 / 470 = 0.52 W in a 1 W 2512, indefinitely. No fuse or electronics needed.
- BSS84 Vgs = -VLV x 10/32: -3.6 V at 11.6 V, -12 V at the 38 V TVS clamp (abs max +/-20 V).
- Backfeed above VLV goes through the BSS84 body diode, limited by the 470 ohm.

## MCU pin map (STM32G0B1KBT6, HV side)

Rev A was drawn with the STM32G031K8; it became the STM32G0B1KBT6 (128 kB flash, FDCAN) for the CAN
interface. In LQFP32 the two are pin-for-pin identical on every pin this board uses (checked against
ST's open pin data, `STM32G0B1K(B-C-E)Tx.xml` vs `STM32G031K(4-6-8)Tx.xml`). **Order the KBT6, not the
KBT6N**: the "N" parts have an alternative pinout (pin 17 and pins 20, 26-29 differ). KiCad 10 has no
G0B1 LQFP32 symbol, so `gen_lib.py` makes one from the pin data.

| Pin | Port | Net | Function |
|---|---|---|---|
| 7 | PA0 | VISO_MON | ADC_IN0, VISO/2 |
| 9/10 | PA2/PA3 | MCU_TX / MCU_RX | USART2 AF1, through ISO7721 |
| 11 | PA4 | ADC_CS | GPIO |
| 12-14 | PA5/6/7 | ADC_SCK/MISO/MOSI | SPI1 AF0 (ADS1220 SPI mode 1) |
| 15 | PB0 | ADC_DRDY | EXTI |
| 16/17 | PB1/PB2 | R0P_EN / R0N_EN | TPSI2140 EN, 100 k pull-downs |
| 18 | PA8 | MHS_HV | TIM1_CH1 AF2, 10-50 Hz PWM |
| 22/23 | PA11/PA12 | OKHS_HV / IMD_OK_HV | GPIO |
| 28-30 | PB4/5/6 | CONT1/CONT2/INHIBIT_HV | inputs |
| 31 | PB7 | LED_HB | heartbeat |
| 32/1 | PB8/PB9 | CAN_RX_HV / CAN_TX_HV | FDCAN1 AF3, through the ISO1042 |
| 24/25, 6 | PA13/PA14, NRST | SWD | J5, **HV-referenced** |

## Connectors

| Ref | Part | Pins |
|---|---|---|
| J1 | 2x6 elevated male header | Matches economizer J4 (table in HANDOFF.md section 6) |
| J2 | Micro-Fit 3.0 2x6 (43045-1200) | Harness plug: 1 +12 V, 2/10 GND, 3 MHS, 4 OKHS, 5 CANL, 6 CANH, 7 CONT1, 8 CONT2, 9 INHIBIT (12 V level), 11 UART in, 12 UART out (3.3 V). CAN is only on J2: a stacked board that uses CAN takes just the CAN pair on J2. 12 V is diode-ORed with J1, so both may be connected (section "Stand-alone use") |
| J3 | Micro-Fit 3.0 1x3 (600 V rated) | 1 HV+ (pack side, after the pack fuse), 3 HV-. Pin 2 unloaded, no copper |
| J4 | Micro-Fit 3.0 1x2 | E, KE: two separate wires to **two separate chassis points with separate fixings** (as for the IR155). If both land on one ring terminal or one bolt, losing that one joint is undetectable and reads as perfect insulation (fault matrix E-04) |
| J5 | 1x5 2.54 mm | SWD (HV side) |

HV tap leads get a fuse each in the harness, as close to the tap point as possible (a fuse protects
the wire after it): 10 x 38 mm gPV, 1 A, 1000 V DC. Suggested: Eaton Bussmann PV-1A10F (50 kA breaking)
or Littelfuse 0SPF001.T (20 kA), in DIN-rail holders (Bussmann CHPV1U, Littelfuse LPHV001). Wire from
the fuses to J3 with >= 600 V insulation; the E/KE leads need no fuse.

## PCB (rev A, first pass)

`python hw/gen_lib.py`, then with KiCad's python: `gen_pcb.py place` -> Freerouting -> `gen_pcb.py finish`,
then `python hw/fab.py`. Freerouting 2.4.1 comes with Rob's KiCad plugin:

```
java -jar %USERPROFILE%/Documents/KiCad/10.0/3rdparty/plugins/app_freerouting_kicad-plugin/jar/freerouting-2.4.1.jar      -de imd.dsn -dr imd.rules -do imd.ses -mp 150 --gui.enabled=false
```

State: DRC 0 errors, 0 unconnected (one intended warning: J3 footprint differs from the library
because its middle pin's copper is removed).

- **110 x 66 mm**: the economizer's 76 x 66 plus a 34 mm overhang on the right (HV side). Same four M3
  holes (69 x 59 grid) and stacking-header position as the economizer; two extra holes (H5, H6) support
  the overhang. **H2, H4, H5, H6 are in the HV domain: nylon standoffs and screws.** Each has an 8 mm
  copper-free radius on both layers, so a metal standoff (radius ~3.2 mm) fitted by mistake still sits
  >= 4.8 mm from HV- copper instead of touching it. H1/H3 (LV side) keep 4 mm.
- Notch over the economizer's J1 latch: x 25..51, y 0..8.
- **LV | barrier | HV**: LV x < 35, copper-free gap x 35..43 (keep-out area), barrier parts centred on
  x = 39 with milled 1.5 mm slots under them. The slots run 1 mm past both ends of each part's pin
  rows (U3's stops 0.8 mm short of the notch above it), so the end pins cannot take the short way
  around: the surface path is longer than the pad-to-pad gap (7.25 mm under U3/U4, 8.85 mm under
  U5/U12). Conformal-coat the slot walls with the rest of the HV side.
- HV zone A (x 43..63): LDO, MCU, ADC, sense low ends. Zone B: two TPSI2140, the five HV strings as
  horizontal rows (HV end on the right), HV connectors on the right edge.
- **J3 (HV+/HV-) and J4 (E/KE) on the right edge**, facing out; J3's unused middle position has no copper,
  so HV+ and HV- are 6 mm apart.
- HV netclass: 2.5 mm to everything (IEC 60664-1, PD2, material group III, 500 V row - **verify**).
  `hw/imd.kicad_dru` (generated from `STRINGS` in `gen_pcb.py`) relaxes this to 0.5 mm **only between
  neighbouring nodes** of a string (<= 112 V apart: 20 explicit pairs) and to 1.0 mm between E and KE
  (same potential except during a wire-break fault). Every other pair keeps 2.5 mm, so DRC checks the
  row ends that carry the full pack voltage: e.g. R0P_SW, which floats at HV+ whenever U8 is off,
  against the VE row (4.25 mm), and the R0N string's HV- end against the KE row (3.95 mm).
- Both copper layers: KiCad applies netclass clearance and the custom rules on every copper layer,
  zone fills included. `hw/check_hv_clearance.py` measures it independently: for every HV through-hole
  pad (J3, J4) and every HV via it prints the smallest gap on F.Cu and B.Cu to any other net's copper
  (the bottom GND_HV pour, tracks, vias, pads). There are no HV-net vias: all HV tracks are top-layer.
- **HV pin margin**: a further rule keeps all non-HV copper (pour, tracks, vias, pads) 3.5 mm from
  the HV through-hole pins (J3 HV+, J4 E/KE) - 1 mm over the netclass minimum, for the hand-soldered
  joints and flux residue on the side facing the economizer. `gen_pcb.py finish` removes any router
  GND_HV track inside that margin (the bottom pour connects both ends anyway).
  Measured (2026-11-26, again 2026-11-29 after adding CAN): bottom layer exactly 3.50 mm from the
  GND_HV pour at all three pins; top layer 4.5-6.9 mm; E-KE 1.50 mm (rule 1.0 mm); no HV-net vias.
- CAN: U12 (ISO1042) in the barrier column under U5, with its own milled slot; C32 (VCC1) on the HV
  side, C33/C34 (VCC2) on the LV side. Bus side in the bottom LV strip: L2 (TDK ACT45B-510-2P
  common-mode choke, between the ISO1042 and the bus), D12 (SZNUP2105L, 24 V CAN TVS), R60 120 ohm +
  JP1 (solder jumper, open by default) as switchable termination. The
  divider column R52-R57 moved to a vertical stack (x 32) to make room.
- HV tracks are hand-placed and locked in `gen_pcb.py` (`hv_routes`); the autorouter sees them as
  obstacles. The low end of each string gets a locked escape stub + via.
- Pours: GND (LV) both layers in the LV region; GND_HV on the bottom across the whole HV domain and on
  the top in zone A plus a band below the strings. No pour between the HV strings on top.
- The bottom-layer GND_HV pour sits at HV- potential, facing the economizer 15 mm below (its tallest
  parts, J1 10 mm and C1 8 mm, leave >= 5 mm of air). Solder-masked; fine for 450 V, but do not mount
  the stack on metal standoffs on the right-hand holes.
- Mount in the HV contactor box; conformal-coat the HV side after testing (keep J3/J4/J5 clear).

Before ordering:
1. Every assembled part has an LCSC number (table `LCSC_GENERIC` in `design.py`, checked 2026-11-26).
   Hand-soldered: J1 (elevated 2x6 male header, length to suit 15 mm standoffs + the 8.5 mm socket),
   J5 (1x5 header, C492404), J4 (Molex 43650-0200, C192562: exactly -0200), J2 (C277636), J3. All are
   at LCSC except J1, but through-hole, so they are hand-soldered (or add them to JLCPCB's THT
   assembly). Only J1 has no LCSC number: its pin length depends on the stack height.
2. JLCPCB rotation check on the CPL preview (SOIC/TSSOP/TSOT orientations).
3. Look at the 3D renders in `hw/fab/` and the routing in KiCad once yourself. Nothing is routed under
   the TPSI2140s (U8/U9): rule areas forbid tracks and vias between their pad rows on both layers (the
   GND_HV pour may pass underneath as a shield).
4. JLCPCB assembly stock is separate from LCSC's. At ordering (2026-11-30) five lines were short and
   were swapped for same-function parts in stock: UCC12050DVE (C2868010, same chip as the DVER on a
   tube), LMR14206XMK/NOPB (C2071402, same die), 470 ohm 1 W 5 % FOJAN (C2907585). Check stock on
   the day: the UCC12050, the STM32G0B1KBT6
   (C5270165, make sure it is not the KBT6N), the ISO1042DWVR (C2671714), the LMR14206 (4 in stock)
   and the ISO7721DWVR (C2864013: 2 in stock, exactly enough for 2 boards).
   To cut JLCPCB's $3-per-line extended-part fee, the generic protection parts and LEDs were moved
   to basic or "promotional extended" parts (no fee), same package and ratings: SMBJ26A C19077580,
   SS16 C18199176, SMAJ24CA C19077542, BAT54S C7420333, SRV05-4 C7420376 (all hongjiacheng), D4 red
   KENTO KT-0603R C2286 (basic; 2 V class, runs from 3.3 V through 1k), D7 yellow NCD0603Y2 C89811.
   No basic or promotional parts exist for the rest: the ICs, the 1.2M (must stay a 500 V RV1206),
   the 120k 1206, the 470 ohm 1 W, CBOOT 150n, L1, L2, NUP2105 and the connectors.
5. JP1 (CAN termination) is bare copper: close it with solder only if the IMD is at an end of the bus.
6. **JLCPCB placement preview: eight parts come out rotated** (their part models disagree with the
   KiCad footprints). Corrected by hand in the preview at the first order (2026-11-30), every
   polarised part then checked pin 1 by pin 1. All clockwise in JLCPCB's preview tool:
   - U1 (LMR14206, TSOT-23-6): 180 deg
   - U2 (AP2112K, SOT-23-5): 90 deg
   - U3 (UCC12050, SOIC-16W): 90 deg
   - U4 (ISO7763F, SOIC-16W): 90 deg
   - U6 (LP5907, SOT-23-5): 180 deg
   - U7 (STM32G0B1, LQFP-32): 90 deg (square package: easy to miss)
   - U10 (ADS1220, TSSOP-16): 90 deg
   - U12 (ISO1042, SOIC-8W): 90 deg
   The first attempt at this list (lost before saving) had U10 at 180 deg and U1/U3/U4/U12 unchanged;
   the dots decide, not the list.
   Rule for any part: the pink pin-1 dot on the corner with KiCad's white silkscreen triangle, the
   body's leads over the pads. Not built into the CPL: re-order from the saved JLCPCB project, or
   repeat these and check every dot again. Save the project in JLCPCB before leaving the preview
   page, or the corrections are lost.

## Firmware (first pass)

`lib/imd_core/` holds all the logic and has no hardware dependencies; `src/imd/` is the thin STM32 layer.

| File | Job |
|---|---|
| `imd_bridge` | Solve Rp/Rn from the settled chassis fraction f = Vn/Vbus of each phase; forward model; 3-point extrapolation |
| `imd_mhs` | IR155-style MHS encoding: duty = 5 % + 108000 / (R[k] + 1200) |
| `imd_monitor` | State machine: phase P / N, settle-or-timeout per phase, solve, fault priority, error / warning thresholds with hysteresis |
| `imd_cal` | Calibration maths and storage format |
| `imd_proto` | `$IMD` UART frame (format / strict parse), diagnostic bits |
| `imd_iso165` | iso165C-compatible CAN messages: info frame, request / response handling (section "CAN") |
| `src/imd/can_bus` | FDCAN1 classic CAN, polled, hardware filter on ID 0x22, bus-off recovery (G0B1 only) |
| `src/imd/ads1220` | ADS1220 driver: single-shot, 90 SPS, PGA bypassed, internal 2.048 V ref (SBAS501D) |
| `src/imd/main.cpp` | Sample sets VBUS, VE, VKE, VBUS (~45 ms), pins, TIM1 PWM on PA8, R0 interlock, watchdog, calibration commands, 1 Hz status line |

Behaviour:
- Tracks f = Vn/Vbus rather than raw volts, so pack-voltage changes under load do not look like settling.
- A phase ends when it is settled (3-window exponential fit says < 0.0005 to go, or the windows are flat)
  or at `maxPhaseMs` (4 s default; raise it once the Y-cap is measured). The final value is the
  extrapolated one when the tail is a clean exponential; windows already flat to within 1e-5 of Vbus
  are averaged instead. (Fixed 2026-11-30: the extrapolation formula cancelled catastrophically in
  float on nearly flat windows, i.e. fast-settling low-resistance faults, and returned arbitrary
  values; with a second slow capacitive path it once turned a 30k fault into a healthy 152k reading.)
- **Not a single exponential.** A real vehicle can have a second capacitive path (a Y-cap behind its
  own resistance). Simulated with paths of 0.2-4.7 s on top of the main Y-cap: every 30k fault on
  either rail still trips; healthy systems read correctly or **low** (3-9 MOhm instead of 20 when the
  slow path is longer than the 4 s phase timeout), never high. Test:
  `test_two_time_constants_never_false_healthy`.
- First cycle after power-up: 600 ms phases -> speed-start 30 Hz good/bad. OKHS / IMD_OK stay low
  until the first full measurement.
- Priority: earth fault (E/KE differ by > max(10 V, 5 % Vbus) at the end of phase P, 2 cycles) >
  device error (Vbus < 20 V, VISO outside 4.5-5.6 V, ADC timeout, or 3 unsolvable cycles, e.g. a dead
  R0 switch) > undervoltage (off by default) > normal.
- **Error threshold** (OKHS / IMD_OK): min(Rp, Rn) < 150 ohm/V x Vbus for 2 cycles drops OKHS; it
  returns above 187.5 ohm/V (25 % hysteresis). Default 150 ohm/V since 2026-11-30, 50 % above the
  100 ohm/V legal minimum: one shorted part in an R0 string makes the other rail read ~33 % high and
  cannot be detected while running, and with 150 ohm/V a fault at 100 ohm/V still trips
  (`test_shorted_r0_part_still_trips_at_regulatory_limit`; fault matrix C-05). **Warning threshold**: 500 ohm/V, same filter and
  hysteresis, status only (frame flag 80, CAN warning bit); it never touches OKHS and is never below
  the error threshold. Both are settable, in ohm/V of the present VBUS or as a fixed kOhm value:
  `CFG ERR 150/V`, `CFG ERR 250k`, `CFG WARN 500/V`, `CFG WARN 400k`; `CFG MEAN 3` sets the number of
  low cycles in a row (1-20). Over CAN the iso165C commands set fixed kOhm values (error 30-1000k,
  warning 40-2000k). Stored in flash; a change takes effect at the next cycle without restarting the
  measurement. 100 ohm/V is the FMVSS 305 / ECE R100 minimum for DC circuits; 500 ohm/V is the
  AC-circuit figure and a common early warning.
- **INHIBIT** (policy). Purpose: DC fast charging, where the charger runs its own insulation monitor
  and two monitors on one bus disturb each other. While it is high: both R0 switches open, outputs
  hold the last state, and it is flagged everywhere (UART flag 08, CAN VIFC "measurement off", the
  ESP32 receiver's NOT_MEASURING). The reading's age is **frozen**, neither growing nor reset: a
  stale reading stays stale (outputs invalid), and a fresh one must be followed by a new valid
  cycle within the rest of its 60 s once INHIBIT ends. No maximum duration (a fast-charge session
  takes as long as it takes). Whether contactors may stay closed while inhibited is the VCU's call;
  the IMD only reports. Contactor change: cycle restarts, result labelled "pack" or "system".
- **Pack-voltage transients** (acceleration, regen). Two effects skew the Vn/Vbus ratio: the chassis
  node lags a VBUS change through the Y-capacitance (it takes part of the step at once, then settles
  with the same ~80 ms time constant the measurement uses), and the ADC reads VBUS and VE ~11 ms
  apart. A simultaneous-sampling ADC would only remove the second, so this is handled in firmware:
  - each sample set reads VBUS before and after VE/VKE; the mean is used, the difference is checked;
  - a phase restarts if VBUS moved more than 0.5 % within it (or within one sample set), keeping the
    R0 switch as it is. Nothing measured across a transient is used.
  - After 5 restarts in a row (driving with continuous ripple), the phase is allowed to finish with a
    2 % limit and twice the averaging window. That cycle is flagged `relaxed=1` in the status line
    and frame flag 04. **A relaxed cycle may trip a fault or warning but never clears one**: only a
    cycle measured under the strict limit can bring OKHS back (`test_relaxed_cycles_cannot_clear_a_fault`).
- **Y-capacitance estimate**: each phase starts with a step of the chassis node that settles with
  tau = Cy / G, where G (R0 + dividers + leakage) is known once the cycle is solved. tau comes from
  the first three window means of each phase (ratio of successive differences), averaged over P
  and N, so Cy = tau x G, smoothed over cycles. It is the total chassis-to-HV capacitance (both
  rails plus the board). Shown in the status line as `Cy=...nF tau=...ms` (-1 = not resolved yet,
  or below ~50 nF, which settles inside one 100 ms window). Simulation: within 10 % from 100 nF to
  1 uF, within 15 % with leakage and +/-0.5 V noise. Use it to set `maxPhaseMs` (>= ~6 x tau)
  instead of an LCR measurement; it also tracks what the chargers and DC-DCs add when connected.
  It assumes one capacitance: a cycle is only used when phases P and N give the same time constant
  (within 20 %); with a second slow path the estimate mostly stays unknown, and can be wrong.
- **Stale reading = invalid outputs.** If no valid measurement completes for 60 s while HV is live,
  MHS shows device error (40 Hz) and OKHS / IMD_OK go low: a stale reading is not a healthy one
  (changed 2026-11-30 after peer review; it used to hold the last result). The status line says
  `state=DEGRADED`, the frame `DEG` with mode `DEV` (Rp/Rn there are the last result, for
  diagnostics), CAN sets "R_ISO outdated". It clears with the next valid measurement. (No HV or a
  bad VISO is a device error straight away.)
- **R0 interlock**: the output function refuses to turn on both R0 switches; if it is ever asked to,
  both stay off and the board latches a device error (MHS 40 Hz, OKHS low) until reset. The state
  machine never requests it; this guards against a future bug.
- Independent watchdog (1 s): a hung loop resets the MCU, which drives every output low.
- Flash use ~63 kB of 126 kB on the G0B1 (the last 2 kB page holds calibration + settings). The
  Nucleo-G031K8 bench build (no CAN) is ~54 kB of its 62 kB. Integer-only printf and a hand-written
  number parser: newlib's float printf / strtof cost 10-20 kB.
- PlatformIO envs: `imd` (the PCB, custom board file `boards/imd_g0b1kb.json`), `imd_nucleo_g0b1`
  (bench with CAN), `imd_nucleo_g031` (bench, no CAN). Three STM32duino details are handled in
  `platformio.ini`: the generic G0B1 variant puts Serial on PA0/PA1 (moved to USART2 PA2/PA3), its
  EEPROM emulation would erase "bank 2" on the single-bank 128 kB part (forced to bank 1), and the
  FDCAN HAL is off by default (switched on).

Host tests (`pio test -e native`, 63 tests): bridge solve over a 6 x 6 grid of Rp/Rn, extrapolation, MHS
encode -> IR155 decode round trip, and the state machine against a simulated vehicle (Y-cap,
leakage, broken E or KE wire, dead switch, no HV, inhibit, contactor change, 1 uF Y-cap, +/-0.5 V
noise, pack-voltage swings with the Y-cap step response: +/-3 % holds the reading and goes stale
after 60 s, +/-0.6 % finishes in relaxed mode within 10 %), and both calibration steps (recovery of
mis-built R0, Rdiv and channel gains; rejection of wrong wiring, a leaky bench chassis, bad Rcal and
no HV), warning / absolute thresholds and a runtime threshold change, the UART frame, and the
iso165C CAN layer (info frame, every get / set / control command, ranges, lock, measurement off,
virtual relays, error frames, and the complete start-up and running sequence of a real client:
the foxBMS 2 iso165C driver), the Y-capacitance estimate. Checked that the tests catch a disabled earth check, a disabled OKHS
trip and a disabled transient check.

Not done yet: MHS/OKHS behaviour verified against Bender D00376, bench run on a Nucleo (procedure:
`BENCH_TEST.md`), CAN against a real VCU.

## UART protocol (IMD <-> economizer)

**Information only.** The safety path stays on the dedicated wires (IMD_OK, IMD_INHIBIT,
CONTx_CLOSED); the economizer never acts on anything it reads from the UART, so a dead, noisy or
misconfigured link can never block or open a contactor.

115200 8N1, 3.3 V, stacking-header pins 9 (economizer TX -> IMD) and 10 (IMD -> economizer), through
the ISO7721. On a Nucleo the same UART is the ST-Link USB serial port.

From the IMD:

| Line | When | What |
|---|---|---|
| `$IMD,...*CS` | every 500 ms, always | status frame for the economizer (below) |
| `# IMD mode=...` | every 1 s, `LOG OFF` silences it | human status line (the one documented above) |
| plain text | on demand | replies to commands (`CAL ...`, `LOG ...`, errors, start-up banner) |

Frame (`lib/imd_core/imd_proto.h` is the definition; the economizer carries a copy in
`lib/imd_proto/`, keep them identical and bump the version if the fields change):

```
$IMD,<ver>,<seq>,<mode>,<ok>,<state>,<rp>,<rn>,<vbus>,<age>,<flags>,<diag>*<cs>
$IMD,2,42,NORM,1,OK,20410,19870,3984,0,72,0000*40
```

| Field | Meaning |
|---|---|
| ver | 2 (v1 had no diag field; the parser still accepts v1 frames) |
| seq | 0..255, +1 per frame (gaps = lost frames) |
| mode | what MHS shows: OFF NORM UV SSTG SSTB DEV EARTH |
| ok | OKHS / IMD_OK as driven, 0/1 |
| state | OK; DEG (no valid measurement for 60 s, last result held); INT (R0 interlock); CAL (calibrating) |
| rp, rn | kOhm, INF = no measurable leakage, - = no result yet |
| vbus | 0.1 V |
| age | s since the last valid measurement |
| flags | hex: 01 system scope, 02 settled, 04 relaxed, 08 inhibited, 10 gain-cal, 20 bridge-cal, 40 has result, 80 insulation warning |
| diag | 4 hex digits, self-test bits below, 0000 = all good |
| cs | XOR of the characters between `$` and `*`, 2 hex digits |

| diag bit | Meaning |
|---|---|
| 0001 | ADS1220 not responding / conversion timeout |
| 0002 | ADC supply (AVDD vs internal reference) outside 3.0-3.6 V |
| 0004 | isolated 5 V outside 4.5-5.6 V |
| 0008 | no HV (VBUS < 20 V): HV off or HV tap lost |
| 0010 | last cycle unsolvable (R0 switch or divider fault suspected) |
| 0020 | R0 interlock latched |
| 0040 | E / KE mismatch (chassis wire) |
| 0080 | not fully calibrated (nominal values) |
| 0100 | no valid measurement for 60 s (state DEG) |
| 0200 | last reset was the watchdog |
| 0400 | stored settings were corrupt, defaults in use |
| 0800 | CAN bus-off / error-passive (or CAN failed to start) |
| 1000 | measurement switched off over CAN |

The parser is strict (prefix, version, exactly 12 fields - 11 for v1 -, codes, number ranges, checksum); host tests
(`test/test_proto`) check every single-bit corruption of a frame is rejected, and that a valid
checksum does not rescue a malformed field.

To the IMD: one command per line (`LOG ON|OFF`, `CFG ...`, `CAL ...`). The economizer forwards them with
`imd send <text>` and refuses `imd send CAL ...` unless both contactor channels are off.

Economizer side (its firmware v3.2, `OPERATORS_MANUAL.md` section 8.5): `imd` shows the last frame
including the warning flag and the diag word, the 0.5 s status line ends with mode and Rp/Rn,
`link=LOST` after 2 s without a valid frame.

## CAN (Bender iso165C-compatible)

Everything else on the truck is on CAN, so the IMD speaks the Bender iso165C message set: a VCU that
already supports an iso165C (or iso165C-1) should work unchanged. Definition and the list of what is
and is not emulated: `lib/imd_core/imd_iso165.h`. Source for the message set: the Bender iso165C
manual, cross-checked against the open-source TesLorean IsolationMonitorBender sketch.

Hardware: FDCAN1 (PB8/PB9) -> ISO1042 across the barrier -> common-mode choke (ACT45B, 51 uH) ->
CANH/CANL on **J2 pins 6/5**, with a 24 V CAN TVS and a 120 ohm termination behind solder jumper JP1 (open by default; close it only at a
bus end). The bus side is powered from the board's own 5 V, referenced to vehicle ground.

Checked against the foxBMS 2 iso165C driver (BSD-3-Clause, a real client of the device): same IDs,
command codes, bit positions and byte layout. `test/test_iso165` replays its whole start-up
(unlock, enable, open relays and check them, self test, mean factor, thresholds, disable, close
relays, enable) and running sequence. One oddity on its side: one function reads VIFC bit 0 = 1 as
"measuring" (two others, and we, read it as "off"); against this board that only costs one
redundant enable command.

Default 500 kbit/s (iso165C-1; the iso165C is 250 k): `CFG CAN 250|500|OFF`. Classic CAN 2.0A,
11-bit IDs, 87.5 % sample point.

| ID | Direction | Content |
|---|---|---|
| 0x37 IMD_Info | IMD -> bus, 1 s, DLC 6 | R_ISO kOhm (LE, 50000 = 50 MOhm or more), IMC_STATUS, VIFC_STATUS |
| 0x22 IMD_Request | bus -> IMD, DLC 5 | command, DW1, DW2 |
| 0x23 IMD_Response | IMD -> bus, DLC 5 | command echoed + data, or 0xFF + error code + failed command |
| 0x38 IMD_Detail | IMD -> bus, 1 s, DLC 8, **off by default** | Rp kOhm, Rn kOhm, VBUS 0.1 V, diag word (`CFG CAN DETAIL ON`) |

Mapping:
- R_ISO = min(Rp, Rn), the value the error threshold is tested against. Before the first result:
  0 kOhm with "outdated" and "self test running" set.
- IMC_STATUS: insulation fault (below the error threshold), chassis fault (E/KE), system failure
  (device error other than "no HV", interlock, ADC), calibrating, self test (first cycle), insulation
  warning.
- VIFC_STATUS: measurement off (CAN, virtual relay, or the INHIBIT input), command error, R_ISO
  outdated (no result yet, or no valid measurement for 60 s).
- Get commands: status (STATUS_EXT from the diag word), R_ISO with fault side (HV+/HV-) and cycle
  count, error / warning threshold (the value in force at the present VBUS), mean factor, HV1 voltage
  (HV2 = 0), versions, test counter, manufacturer string ("OpenIMD"), VIFC status, relay state, lock
  mode, alive.
- Set commands: error threshold 0x28, warning threshold 0x29, mean factor 0x2B, virtual HV relays
  0xD2. The mean factor sets the number of low cycles in a row before a trip, **capped at 4**: one
  cycle here is 1-8 s, so Bender's EV recommendation of 10 (which foxBMS sends) would otherwise mean
  up to 80 s to trip; capped it is 4-32 s, typically under the iso165C's 20 s. The factor is
  stored and reported back as set. Refused with error 1000 while locked (0xCA). Saved to flash only when a
  value actually changes, so a VCU that repeats its settings at every start does not wear the flash.
- Measurement off (0xCB) or opening a virtual relay: R0 switches open, last result held, exactly like
  the INHIBIT input. The board has no real coupling relays (see "Insulation testing" below).
- Self-test (0x21) is acknowledged and counted but interrupts nothing: the bridge checks itself every
  cycle. IMC "self test running" is set only while the first cycle is actually being measured: a
  VCU that opens the relays at start-up and then waits for the self test to finish (foxBMS does)
  would otherwise wait forever. Reset (0xC8) restarts the MCU (outputs "not OK" for the ~3 s speed-start cycle).

Receiving it: `lib/imd_can_rx` (no hardware dependencies, tested against frames from the IMD's own
CAN layer) decodes 0x37 / 0x38 into one level: LOST (no 0x37 for 3 s), DEVICE_ERROR, FAULT, WARNING,
NOT_MEASURING, STALE, OK. `src/esp32can` wraps it for any ESP32 + 3.3 V transceiver (`pio run -e
esp32can`): listen-only by default (never transmits, cannot disturb the bus), prints a status line,
drives a flag pin at WARNING or worse. Copy the library into other ESP32 projects on the bus.

CAN carries information and settings only: the hard-wired OKHS / IMD_OK path is unchanged. The only
CAN inputs that affect it are a CAN-set error threshold (which OKHS then uses) and switching
measurement off (OKHS holds its last state, as with INHIBIT).

## Compared with a Bender iso165C

| | iso165C (manual) | This board |
|---|---|---|
| Method | active, +/-40 V measurement pulses | passive switched-resistor bridge on the pack voltage |
| Works with HV off / pack disconnected | yes | **no**: needs >= 20 V on J3 (device error below) |
| Accuracy | +/-15 % | ~1 % after calibration in simulation; real board: to be measured |
| Hysteresis | +25 % | +25 % |
| Own loading on the bus | Ri 1.2 MOhm | 2.4 MOhm chassis to HV- permanently, plus 480 k to one rail during each phase |
| Y-capacitance | up to 1 uF | tested in simulation to 1 uF (`maxPhaseMs` 4 s; raise for more); estimated every cycle (`Cy=`) |
| Response time | <= 20 s | one cycle 1-8 s depending on Y-cap, error after 2 cycles: typically 2-16 s |
| First reading | ~3 s | ~1.2 s speed-start estimate, full reading after the first cycle |
| Coupling relays (for insulation tests) | yes | no: unplug J3 |
| Fault side (HV+ / HV-) | yes | yes (Rp and Rn separately) |

## Insulation testing of the vehicle (megger / hi-pot)

The board is permanently connected: 4.8 MOhm strings from HV+ and HV- (J3) and from chassis (J4) into
the HV domain, and 2.4 MOhm between chassis and HV- at all times. An iso165C opens internal coupling
relays for this; this board cannot (the CAN "relay" commands only stop measuring). So, **before any
insulation-resistance (megger, e.g. the VC60B+) or dielectric (hi-pot) test of the pack or HV
harness, unplug J3** (and J4 if the test is between chassis and anything else):
- with the board connected, the megger reads the board's own 2.4 MOhm, not the vehicle insulation;
- a 1000 V megger drives the 18k divider bottoms (ADC inputs) far above their limit, and puts
  1000 V across the R0 strings (4 x 120k, ~700 V between them);
- a hi-pot test can destroy the board and is not covered by the creepage design.
Plug J3 back in afterwards and check the status line shows a fresh, normal reading.

## Calibration

Once per board, on the bench, before it goes in the truck. Code: `lib/imd_core/imd_cal.*` (maths,
host-tested) and the `CAL` commands in `src/imd/main.cpp`. Stored in the last flash page with a CRC;
a board without a valid calibration runs on nominal values and says `cal=--` in its status line.

What it corrects:
- **GAIN**: each ADC channel's gain (string + 18k + ADS1220), from one known voltage.
- **BRIDGE**: the board's actual R0 and E||KE divider resistance (Rdiv), from one known resistor.
  With Rp = Rcal and Rn open: `Gdiv = Gp (1 + c) / (c (1 + a))`, `G0 = a Gdiv - Gp`.
In the simulation (R0 +2.5 %, dividers -2.5 %, channel gains up to 1.2 % off), a 30 kOhm fault
reads 2.4 % high uncalibrated and exactly after calibration. Real-board accuracy is set by the
meter readings you type in.

**Calibrate near operating voltage.** Thick-film resistors have a voltage coefficient: a 1.2 MOhm
1206 at ~100 V per part reads slightly lower than at 25 V (typically tens of ppm/V, part-dependent).
The 4.8 MOhm strings see the full pack voltage, the 18k bottoms almost none, so the divider ratios
shift with voltage. Calibrate with the bench supply close to the pack voltage (350-400 V for this
truck), or, if the bench supply cannot reach that, calibrate lower and then verify in the truck at
pack voltage against the IR155 (same decade-box resistances, one IMD connected at a time). Also
remember the 100 ppm/K tempco: expect around 1 % of drift over the full temperature range, which is
well inside the margin between the 150 ohm/V trip and the 100 ohm/V legal minimum.

Equipment:
- Current-limited DC supply, ideally close to pack voltage (350-400 V; a few mA is plenty), output
  floating.
- The Fluke for the supply voltage and the Rcal value.
- Rcal: about 1 MOhm, rated >= 1 kV (e.g. Vishay VR37 1M), value measured with the Fluke.
- USB-serial adapter (3.3 V) on the stacking header pins 9 (TX into the IMD), 10 (RX), GND,
  or the economizer once it forwards the UART. 115200 baud, one command per line.
- 12 V to the board (stacking header or J2 pin 1). Stand-alone, the USB-serial adapter goes on J2 pins
  11 (into the IMD), 12 (from the IMD) and 10 (GND).
- If the board is calibrated in place: **unplug J3 from the vehicle first**. Never run a megger with
  J3 connected (section "Insulation testing").

**HV safety:** the supply is lethal-current-capable at 400 V even when limited; work with one hand,
connect with the supply off, and discharge (both R0 switches are open between steps; the 4.8 MOhm
dividers bleed the board, not the supply's own capacitors).

Steps:
1. **GAIN.** HV supply on J3 (HV+ pin 1, HV- pin 3). Jumper J4 E **and** KE to HV+. Nothing else.
   Turn on, read HV+ to HV- with the Fluke at J3, then send `CAL GAIN 380.3` (your reading).
   About 4 s. It refuses if any channel is more than 10 % off (typing error, E/KE not jumpered).
2. **BRIDGE.** Supply off, remove the jumper. Join E and KE together and connect Rcal from HV+ to that
   node. E/KE must not touch anything else, in particular not the supply's earth or HV-. Supply on,
   send `CAL BRIDGE 1.002M` (your measured Rcal). Takes 10..30 s (one speed-start cycle, then four
   settled P/N cycles). It refuses if R0 or Rdiv come out more than 10 % off nominal (leakage on the
   bench, wrong value typed).
3. `CAL` shows the result (`steps=GB`, gain corrections in ppm, R0 and Rdiv in ohms).
   Check: put a second known resistor (e.g. 200k) from HV+ to E/KE: the status line's `Rp=` should
   read it within ~1 %, and `Rn=` should read open (`inf`) or very high.

`CAL ABORT` stops a running step; `CAL CLEAR` goes back to nominal values. During a step the board is
not monitoring: MHS shows device error (40 Hz), OKHS / IMD_OK stay low, INHIBIT and the contactor
inputs are ignored.

## Stand-alone use (no economizer)

Likely for builds with contactors that have their own economizer. Everything goes through J2 (2x6
Micro-Fit); leave J1 (the stacking header) unfitted.

| J2 pin | Signal | Level | Notes |
|---|---|---|---|
| 1 | +12 V | permanent 12 V | same feed as the VCU (see HANDOFF section 6); diode-ORed with J1 |
| 2, 10 | GND | | vehicle ground |
| 3 | MHS | ~9.6 V high | IR155-style PWM to the VCU |
| 4 | OKHS | ~9.6 V high | IR155-style OK to the VCU |
| 5, 6 | CANL, CANH | CAN | iso165C-compatible CAN (section "CAN"). Termination: JP1. Optional |
| 7, 8 | CONT1, CONT2 | 12 V level | "contactor 1/2 closed": restarts the cycle and labels results pack/system. Optional |
| 9 | INHIBIT | 12 V level | high = stop measuring (DC fast charging). Optional |
| 11 | UART in | 3.3 V | from a USB-serial adapter's TX: calibration and commands |
| 12 | UART out | 3.3 V | to the adapter's RX: `$IMD` frames, `#` status, replies |

Inputs 7-9: 22k + 10k divider (with the 100k pull-down) onto the same nets the stacking header drives,
clamped by a BAT54S to 3V3_LV / GND. Above ~8 V reads high, below ~3.4 V low; up to the 36 V load
dump (~1.5 mA into the clamp). Unconnected they read low: contactors open, measuring. Stacked, the
economizer's 3.3 V through its 1k still reads high (~3.0 V at the isolator input).

Where to take CONT1/CONT2 from:
- A high-side switched coil feed (12 V when the contactor is commanded on): wire it straight in.
- A low-side VCU output (pulls the coil's - side to ground when on): add a 10k pull-up to 12 V on the
  wire and send `CFG CONT1 LOW` (and/or `CFG CONT2 LOW`). Stored in flash, shown at start-up and by `CFG`.
  Never set LOW on a board that is stacked on the economizer (it drives active-high).
- INHIBIT is active-high only, on purpose: an inverted input left unwired would stop the IMD measuring.

UART pins 11/12: 1k series and an SRV05-4 ESD array; a 5 V adapter is tolerated (clamped), 3.3 V is
preferred.

Mounting stand-alone: the bottom-layer pour is at HV- potential. Mount on >= 10 mm nylon standoffs on
all six holes, never flat on metal; an insulating sheet under the board is cheap insurance.

## Peer review (2026-11-30)

An external review of rev A before ordering. Adopted:

| Finding | Change |
|---|---|
| Barrier slots shorter than the pin rows; pad gap under U3/U4 only 7.25 mm (the notes claimed 8 mm) | Slots extended 1 mm past both ends of every barrier pin row; notes corrected |
| H2/H4 (and H5/H6) in the GND_HV pour: one metal standoff away from HV- touching hardware | 8 mm copper-free radius around all four HV-domain holes, both layers |
| SMAJ24A on VLV conducts on a 24 V jump start | SMBJ26A (breakdown >= 28.9 V, clamp <= 42.1 V) |
| 200 V 1206 parts in the HV strings: thin margin | 1.2M sense strings in Yageo RV1206 (500 V); 120k R0 parts unchanged (power-limited at any rating) |
| Sense trace (VKE_DIV) routed under U9 | Rule areas: no tracks / vias under U8 and U9 on either layer |
| UCC12050 output: ~7 uF effective against a 5 uF minimum | Second 10 uF in parallel (C35) |
| No common-mode choke on CAN near a traction inverter | TDK ACT45B between the ISO1042 and the bus |

Not adopted, and why:

| Recommendation | Reason |
|---|---|
| Y1 safety capacitors across the barrier (GND to GND_HV) next to the UCC12050 | They would tie HV- to chassis at high frequency, coupling the inverter's common-mode noise into the 12 V side, and sit inside the 8 mm barrier gap. Barrier stitching is an EMC-compliance measure (CISPR 25); this board has no compliance target and its HV domain carries no fast edges besides the UCC12050 itself. Can be revisited if the truck shows interference. |
| On-board 1000 V fuse at J3 pin 1 | A fuse protects the wire downstream of it, so it belongs at the tap point: the harness fuses (2 x 1 A 1000 V DC gPV, section "Connectors"). An on-board one would duplicate them, and the parts that break pack fault currents at 1000 V DC are 10 x 38 mm. |
| Extra clamping for a broken HV- lead (GND_HV floating) | Worked through: the 4.8 MOhm strings limit current into the ADS1220 inputs to ~30-80 uA against its +/-10 mA absolute maximum (SBAS501D 6.1). The firmware reports it (VBUS ~0: device error, diag 0008). SWD is HV-referenced anyway (program with J3 unplugged). |
| Bus-side divider on AIN3 for contactor weld detection, "at zero cost" | Not zero cost: a fifth HV string, a new HV connector and its clearances. Out of scope while the IMD is monitor-only; contactor state is the economizer's job. Later revision if wanted. |
| Split termination (2 x 60.4 ohm + 4.7 nF) | Termination is provided elsewhere on the truck bus; JP1 stays open. |
| Ferrite bead ahead of the buck to keep 1.25 MHz ripple off MHS/OKHS | MHS/OKHS are 10-50 Hz PWM / DC levels into the VCU's input filtering; tens of mV of 1.25 MHz on a ~10 V level do not change what it reads. |
| Barrier creepage of 9-10 mm for reinforced insulation | Those figures come from IEC 60664-1's general material-group columns; for printed-board surfaces the standard has a separate, smaller column (2.5 mm basic at 500 V, PD2). Both remain marked "verify" (item 3 below). The board's answer is the slots past the pin rows plus conformal coating of the HV side (which lowers the pollution degree), not wider-body isolators. |
| Check that a J2 plug clears the economizer when stacked | J2 is on the top side with its mating face at the board's left edge: the plug leaves sideways, away from the economizer below. Only the enclosure wall can interfere: check when mounting. |

## Open / verify

1. IR155 encodings and duty->R formula vs Bender D00376 (unchanged from the handoff).
2. ~~ADS1220 unused REFP0/REFN0~~: now left floating, per SBAS501D section 9.1.5 (AVSS works but leaks more). AIN3 must float when the VBB divider is not fitted, which it does (only DNP parts on it).
3. IEC 60664-1 creepage numbers above: **verify**.
4. HV-tap fuse: suggested part in section "Connectors"; confirm the holder fits the contactor box.
5. SWD is HV-referenced: program only with J3 unplugged; later, a UART bootloader through the isolator.
6. Firmware: first pass done (see above). Next: bench run on a Nucleo with a resistor-divider HV simulator at safe voltage.
7. CAN: check the iso165C emulation against the VCU it will talk to (byte order of the lock
   password, DLC of requests, whether it expects 0x37 every 1 s or polls). Termination: decide where
   the bus ends on the truck.
8. FDCAN bit timing assumes a 64 MHz PCLK (the generic G0B1 variant's clock setup); `can_bus.cpp`
   refuses to start if the clock does not divide evenly, and the diag word then shows bit 0800.
9. Rev B: change the back silkscreen from "IMD board rev A" to "OpenIMD rev B" (renamed 2026-12-04;
   rev A was already at JLCPCB, so its silkscreen was left as it is).
