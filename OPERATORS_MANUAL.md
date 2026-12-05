# OpenIMD: Operator's Manual

Board revision A, firmware 2.0. (Rev A boards are still labelled "IMD board" on the back.)

This board is an insulation monitor (IMD) for a high-voltage traction system. It measures the
insulation resistance from HV+ and from HV- to the vehicle chassis, and tells the vehicle controller
(VCU) when it gets too low. It reports in three ways:

- **IR155-style outputs** (MHS and OKHS), the same signals as a Bender IR155, for a VCU that already
  reads one.
- **CAN**, using the Bender iso165C message set, for a VCU or any other node on the bus.
- **A serial status line** for setting up, calibrating and fault-finding.

It either stacks on the contactor economizer board or runs stand-alone with one harness plug.

**The board only monitors. It never opens or closes a contactor.** The VCU, or the economizer's
`imd required` setting, decides what to do about a fault.

> **DIY and uncertified.** Revision A has not yet been proven on hardware. Treat it as an extra
> warning system, not as the only thing between you and a live chassis. Do the bench test in
> section 7 and the vehicle checks in section 9 before trusting it, and repeat the known-resistor
> check (section 9) from time to time.

> **High voltage warning.** J3 connects to the traction pack, and everything on the right-hand side
> of the board (the HV side, right of the milled slots) sits at pack potential when J3 is plugged in.
> This includes the programming header J5, the microcontroller and the bottom copper. Never touch
> the HV side, and never connect a programmer or meter to it, while J3 is plugged in.

---

## 1. What you need

### Parts not fitted by the factory

JLCPCB assembles all the surface-mount parts. The connectors are fitted by hand.

| Ref | Part | MPN | Qty per board |
|---|---|---|---|
| J1 | 2×6 male pin header, 2.54 mm, **elevated** (long enough to reach the economizer's 8.5 mm socket across 15 mm standoffs). **Only when stacking on the economizer.** | to suit stack height | 1 |
| J2 | Micro-Fit 3.0 header, 2×6, right angle: harness | Molex 43045-1200 (LCSC C277636) | 1 |
| J3 | Micro-Fit 3.0 header, 1×3, right angle: HV+ / HV- (middle position unused) | Molex 43650-0300 (LCSC C503478) | 1 |
| J4 | Micro-Fit 3.0 header, 1×2, right angle: chassis E / KE | Molex 43650-0200, exactly **-0200** (LCSC C192562) | 1 |
| J5 | 1×5 male pin header, 2.54 mm, straight: SWD programming (HV side) | XFCN PZ254V-11-05P (LCSC C492404) | 1 |

Mating plugs for the harness:

| Plug for | Housing | Terminals (20–24 AWG) |
|---|---|---|
| J2 | Molex 43025-1200 (2×6) | Molex 43030-0007, 12 |
| J3 | Molex 43645-0300 (1×3) | Molex 43030-0007, 2 (middle position empty) |
| J4 | Molex 43645-0200 (1×2) | Molex 43030-0007, 2 |

Check the terminal plating matches the headers (tin with tin).

For the HV tap (section 8.3):

- **Two fuses**, one in each HV tap lead, as close as possible to where the lead is taken off the
  pack: 10 × 38 mm gPV, **1 A, 1000 V DC**. For example Eaton Bussmann PV-1A10F or Littelfuse
  0SPF001.T, in DIN-rail holders (Bussmann CHPV1U, Littelfuse LPHV001).
- Wire with insulation rated **at least 600 V** for the two HV tap leads. 20 AWG is plenty; the
  board draws well under 1 mA from the pack.
- Two chassis leads for J4, each with its own ring terminal.

For mounting:

- **Nylon** M3 standoffs and screws for the HV-side holes H2, H4, H5 and H6 (section 8.1). Stacked:
  four nylon M3 × 15 mm male–female standoffs on the economizer's grid, plus two for H5/H6.
  Stand-alone: six nylon standoffs at least 10 mm tall.
- Conformal coating for the HV side, applied after testing.

### Tools

| Tool | Used for |
|---|---|
| Soldering iron, solder, flux | Fitting J1–J5 |
| Micro-Fit 3.0 crimp tool (Molex 63819-0000 or a ratcheting crimper sold for Micro-Fit) or pre-crimped leads | Harness |
| Multimeter | Power-up checks, calibration |
| 12 V bench supply with current limit | Power-up, programming, bench test |
| A current-limited DC supply of **30–60 V** with a floating output | Low-voltage bench test (section 7) |
| A current-limited DC supply near the pack voltage (350–400 V for the truck), a few mA, floating output. Optional but recommended. | Calibration at operating voltage (section 6) |
| Resistors: about 1 MΩ rated ≥ 1 kV (e.g. Vishay VR37) for calibration; 100k, 15k and 4.7k for the bench test | Sections 6 and 7 |
| ST-Link programmer (clone V2 or genuine) with female–female jumper wires | Loading the firmware (section 5) |
| USB-to-serial adapter, **3.3 V** | Stand-alone set-up. Stacked boards can be set up through the economizer instead. |
| A computer with VS Code and PlatformIO, and this repository | Building and loading the firmware |

---

## 2. Fitting the through-hole parts

Fit every connector on the **top** side and solder on the bottom. The ground pins of J1 and J2 and
pin 5 of J5 join large copper pours and need extra heat.

### J2 (harness)

1. Fit J2 at the left-hand edge with its opening facing **off the left edge**. The pegs go into the
   unplated holes.
2. Solder one corner pin, check that J2 is flat and square, then solder the rest.

### J3 (HV) and J4 (chassis)

1. Both sit on the right-hand edge with their openings facing **off the right edge**: J3 at the top,
   J4 below it.
2. J3's middle hole has no copper and no pin is needed there. HV+ (pin 1) and HV- (pin 3) are 6 mm
   apart.
3. Solder carefully: these joints are in the HV area. Leave smooth, clean cones, with no solder
   spikes or balls, and clean off all flux. Flux residue next to HV pins is a leakage path.

### J5 (SWD, HV side)

Fit the straight 1×5 header in the HV area. The silkscreen marks pin 1.

### J1 (stacking header, economizer only)

Skip J1 for stand-alone use.

1. Insert the elevated header **from the bottom** so its long pins point down towards the economizer.
2. Fit the IMD board on its standoffs over the economizer **before** soldering. This lines J1 up
   with the economizer's socket J4. Then solder J1 from the top.

Clean all flux off with isopropyl alcohol, especially on the HV side.

---

## 3. Connector pin maps

### J2: harness (stand-alone)

| Pin | Signal | Level | Notes |
|---|---|---|---|
| 1 | +12 V in | 12 V | Permanent 12 V, the same feed as the VCU. Diode-ORed with J1, so both may be connected. |
| 2, 10 | GND | | Vehicle ground |
| 3 | MHS | ~9.6 V high | IR155-style PWM to the VCU (section 10.1) |
| 4 | OKHS | ~9.6 V high | IR155-style "insulation OK" to the VCU |
| 5 | CANL | CAN | Optional (section 10.2) |
| 6 | CANH | CAN | Optional |
| 7 | CONT1 | 12 V level | "Contactor 1 closed". Optional (section 8.4). |
| 8 | CONT2 | 12 V level | "Contactor 2 closed". Optional. |
| 9 | INHIBIT | 12 V level | High = stop measuring, for DC fast charging. Optional. |
| 11 | UART in | 3.3 V | From a USB-serial adapter's TX |
| 12 | UART out | 3.3 V | To the adapter's RX |

- MHS and OKHS each drive through 470 Ω with a TVS. They survive a dead short to ground
  indefinitely.
- Inputs 7–9 read high above about 8 V and low below about 3.4 V. They withstand a 36 V load dump.
  Left unconnected they read low, meaning contactors open and measuring.
- The UART pins have 1 kΩ series resistors and an ESD clamp. A 5 V adapter is tolerated, but use
  3.3 V.
- CAN is on J2 only. A stacked board that uses CAN takes just the CAN pair, plus GND, from J2.

### J1: stacking header (economizer)

Pin numbers match the economizer's socket J4.

| Pin | Signal | Direction (IMD view) | Meaning |
|---|---|---|---|
| 1 | 12 V | in | From the economizer, through its 0.2 A resettable fuse |
| 2, 4, 8 | GND | | |
| 3 | IMD_OK | out | 3.3 V high = insulation OK |
| 5 | CONT1_CLOSED | in | Economizer channel 1 coil energised |
| 6 | CONT2_CLOSED | in | Channel 2 coil energised |
| 7 | IMD_INHIBIT | in | High = stop measuring (economizer firmware v3 holds it low) |
| 9 | UART to IMD | in | Economizer TX: commands (`imd send`) |
| 10 | UART from IMD | out | Status frames to the economizer |
| 11 | IMD_MHS | out | Passed through to the economizer's J1 pin 4 |
| 12 | IMD_OKHS | out | Passed through to the economizer's J1 pin 11 |

### J3: HV tap

| Pin | Signal |
|---|---|
| 1 | HV+ (pack side, after the pack fuse, through its own 1 A fuse) |
| 2 | Not fitted |
| 3 | HV- (through its own 1 A fuse) |

### J4: chassis

| Pin | Signal |
|---|---|
| 1 | E: chassis lead 1 |
| 2 | KE: chassis lead 2 |

**E and KE go to two different chassis points, each with its own bolt or stud.** The board compares
them to detect a broken chassis lead. If both land on one ring terminal or one bolt, losing that
joint can't be detected and reads as **perfect insulation**.

### J5: SWD (HV side)

| Pin | Signal |
|---|---|
| 1 | 3V3 (HV side) |
| 2 | SWDIO |
| 3 | SWCLK |
| 4 | NRST |
| 5 | GND_HV (= HV- when J3 is plugged in) |

### JP1: CAN termination

Solder jumper near the bottom edge. It is **open** by default. Close it with a blob of solder only
if this board is at one physical end of the CAN bus. On the truck the termination is elsewhere, so
leave it open.

---

## 4. First power-up (no HV)

**J3 and J4 unplugged** for this whole section.

1. **Look over the board** for solder bridges, especially around the connectors and the small chips.
2. **Check for shorts:** measure resistance between J2 pin 1 (+12 V) and pin 2 (GND). It should rise
   as the input capacitors charge, not sit near 0 Ω.
3. **Power up gently:** 12 V with a **150 mA** current limit on J2 pin 1 (+) and pin 2 (−). Stacked
   on the economizer, power the economizer as usual instead.
   - The red LV power LED **D4** (left edge) lights.
   - The yellow heartbeat LED **D7** (HV side, bottom) does nothing yet; it blinks once the
     firmware is loaded.
   - The supply shows roughly 50–80 mA. At the current limit, switch off and look for a short.
4. **Check the HV-side supply:** with the negative probe on J5 pin 5 (GND_HV), J5 pin 1 should read
   **3.2–3.4 V**. This proves the isolated supply across the barrier is working. It is safe only
   because J3 is unplugged.

---

## 5. Programming the board

The microcontroller sits on the HV side, so the programming header J5 is at HV- potential whenever
J3 is plugged in.

> **Unplug J3 before connecting a programmer. Always.** The programmer's USB ground would otherwise
> tie your computer to the traction pack.

### 5.1 Connect the programmer

Power the board from 12 V (J2 pin 1 / pin 2, or through the economizer). Connect the ST-Link to J5:

| J5 pin | Signal | ST-Link pin |
|---|---|---|
| 1 | 3V3 | **Clone ST-Link V2: leave unconnected.** Genuine ST-Link: VAPP / T_VCC. |
| 2 | SWDIO | SWDIO |
| 3 | SWCLK | SWCLK |
| 4 | NRST | RST |
| 5 | GND_HV | GND |

### 5.2 Load the firmware

1. Open the repository in VS Code with PlatformIO.
2. Run `pio run -e imd -t upload`, or choose the `imd` environment and click **Upload**. The `imd`
   environment is the PCB build. The `imd_nucleo_*` ones are for the Nucleo bench boards and must
   not be used here.
3. A successful upload ends with `Verified OK` and `SUCCESS`. D7 then blinks: one second on, one
   second off.

If it can't connect, use STM32CubeProgrammer with mode **Under reset** and load
`.pio/build/imd/firmware.elf`.

Disconnect the ST-Link **before** plugging J3 back in.

---

## 6. Setting up and calibrating

### 6.1 Connecting to the serial port

**Stand-alone:** USB-serial adapter (3.3 V) to J2 pins 11 (adapter TX), 12 (adapter RX) and 10 (GND).
115200 baud.

**Stacked:** use the economizer's serial port. Commands go to the IMD with `imd send <command>`, and
the replies come back prefixed `IMD> `. For example `imd send CFG`. The economizer refuses
`imd send CAL ...` unless both contactor channels are off.

Power-cycle the board. It prints:

```
OpenIMD fw 2.0 start, ADS1220 ok
CAL steps=-- gain_ppm vbus=+0 ve=+0 vke=+0 r0=480000 rdiv=2409000 (nominal values: run CAL GAIN, then CAL BRIDGE)
CFG CONT1=HIGH CONT2=HIGH INHIBIT=HIGH ERR=150/V WARN=500/V MEAN=2 (trips after 2) CAN=500 DETAIL=OFF
```

After that:

- A `$IMD,...` frame every 0.5 s. These are for the economizer; ignore them.
- A `# IMD mode=...` status line every second (section 11).
- `LOG OFF` stops the status line while you type; `LOG ON` brings it back.

With nothing on J3 the board reports a device error with `diag=0008` (no HV). That's correct.

### 6.2 Calibration

Do this once per board, before it goes in the vehicle. Without it the board runs on nominal values,
which are about 2–3 % out, and its status line shows `cal=--`.

**Calibrate near the operating voltage** (350–400 V for the truck). The divider resistors change
slightly with voltage. If your supply can't reach pack voltage, calibrate lower and then check the
reading in the vehicle (section 9).

> **HV safety.** A 400 V supply is dangerous even when current-limited. Make every connection with
> the supply off, and work one-handed with it on.

1. **GAIN.**
   - Wiring: HV supply + to J3 pin 1, − to J3 pin 3. Jumper J4 **E and KE together to HV+**. Nothing
     else connected.
   - Turn the supply on and measure HV+ to HV− at J3 with your meter.
   - Send `CAL GAIN 380.3` (your reading). It takes about 4 s.
   - It refuses if any channel is more than 10 % off. That usually means a typing error or E/KE not
     jumpered.
2. **BRIDGE.**
   - Supply off. Remove the jumper. Join E and KE to each other only.
   - Measure your ~1 MΩ resistor (Rcal) and connect it from HV+ to the E/KE node. E/KE must not touch
     anything else, in particular not the supply's earth or HV−.
   - Supply on. Send `CAL BRIDGE 1.002M` (your measured value). It takes 10–30 s.
   - It refuses if the result is more than 10 % off nominal. That usually means leakage on the bench
     or a typing error.
3. **Check.**
   - `CAL` should show `steps=GB`.
   - Replace Rcal with a second known resistor (e.g. 200k) from HV+ to E/KE. The status line's `Rp=`
     should read it within about 1 %, and `Rn=` should read `inf` or very high.

The calibration is stored in flash and survives power cycles and firmware updates.

- `CAL ABORT` stops a running step.
- `CAL CLEAR` goes back to nominal values.
- During a step the board is **not monitoring**: MHS shows device error, and OKHS / IMD_OK stay low.

### 6.3 Settings

All settings are stored in flash as soon as they are entered, and take effect at the next
measurement cycle.

| Setting | Default | Change with |
|---|---|---|
| Error threshold (OKHS / IMD_OK drop) | 150 Ω/V | `CFG ERR 150/V`, or a fixed value: `CFG ERR 60k` |
| Warning threshold (status only) | 500 Ω/V | `CFG WARN 500/V` or `CFG WARN 200k` |
| Low cycles in a row before a trip | 2 | `CFG MEAN 3` (1–20; set over CAN it is capped at 4) |
| CAN bit rate | 500 kbit/s | `CFG CAN 250`, `CFG CAN 500`, `CFG CAN OFF` |
| Extra CAN detail frame 0x38 | off | `CFG CAN DETAIL ON` |
| CONT1 / CONT2 input polarity | HIGH = closed | `CFG CONT1 LOW` (section 8.4) |

**Keep the error threshold at 150 Ω/V or above.** The legal minimum is 100 Ω/V (FMVSS 305, ECE R100,
for DC circuits). The extra 50 % covers a failure that the board can't detect while running: one
shorted resistor in a bridge string. With it, the board still trips at 100 Ω/V.

The warning level of 500 Ω/V is also the legal minimum for circuits with AC parts, such as an
onboard charger or the inverter's motor side.

---

## 7. Bench test at a safe voltage

This tests the assembled board end to end at a voltage that is safe to handle. The thresholds scale
with voltage (Ω per volt), so a 48 V test works like a 400 V one with smaller resistors.

Equipment:
- A 48 V supply with a current limit of a few mA and a **floating** output.
- Resistors of 100k, 15k and 4.7k.
- 12 V for the board.
- The serial status line running.

Wiring: supply + to J3 pin 1, − to J3 pin 3. Join J4 E and KE together; this node is "chassis".

At 48 V the error threshold is 150 Ω/V × 48 V = **7.2 kΩ**. The board recovers above 9 kΩ (25 %
hysteresis). The warning threshold is **24 kΩ**.

| Resistor | From | Expected | OKHS (J2 pin 4) |
|---|---|---|---|
| none | | `Rp=` and `Rn=` very high or `inf`, `mode=NORM`, `warn=0` | ~9.6 V |
| 100k | HV+ to chassis | `Rp=` ~100k, `warn=0` | ~9.6 V |
| 15k | HV+ to chassis | `Rp=` ~15k, `warn=1` (below 24k) | ~9.6 V |
| 4.7k | HV+ to chassis | `Rp=` ~4.7k, **ok=0** after 2 cycles | **0 V** |
| 4.7k | HV− to chassis | `Rn=` ~4.7k, **ok=0** | **0 V** |
| 15k, after the 4.7k | HV+ to chassis | `ok=1` again within 2 cycles | ~9.6 V |

Then check the two chassis-lead faults:

- **Chassis lead broken:** with no test resistor, separate E from KE and leave E unconnected. Within
  two cycles the status line shows `mode=EARTH` and `diag=0040`, and OKHS drops.
- **HV gone:** turn the 48 V supply off. The board shows `mode=DEV` and `diag=0008`, and OKHS drops.

If you use CAN, check the IMD's 0x37 frame on the bus as well (section 10.2).

---

## 8. Installing in the vehicle

### 8.1 Mounting

- The bottom copper of the HV side is at HV− potential. **Never mount the board flat on metal.**
- Use **nylon** standoffs and screws on the HV-side holes H2, H4, H5 and H6. Each of them has 8 mm of
  bare board around it, so a metal one fitted by mistake doesn't touch HV−. Still, use nylon.
- **Stacked on the economizer:**
  - The IMD board goes 15 mm above it, on the economizer's four corner holes (69 × 59 mm grid).
  - Add two more standoffs, of the same height, for H5/H6 under the 34 mm overhang on the right.
  - The notch above the economizer's J1 leaves room to press its plug latch.
- **Stand-alone:** six nylon standoffs at least 10 mm tall. An insulating sheet under the board is
  cheap insurance.
- Mount it inside the HV contactor box or another enclosure, protected from water.
- Conformal-coat the HV side once testing is done, keeping J3, J4 and J5 clear.

### 8.2 Low-voltage wiring

**Stacked:**
- J1 carries 12 V, IMD_OK, MHS/OKHS, CONT1/CONT2, INHIBIT and the UART to and from the economizer.
  Nothing else is needed.
- J2 is used only for CAN (pins 5/6, GND on pin 2).
- MHS and OKHS reach the VCU through the economizer's harness (its J1 pins 4 and 11).

**Stand-alone:** wire J2 as in section 3.
- Feed +12 V from the **same permanent supply as the VCU**, not a key-switched one. The IMD then has
  a valid reading before the VCU asks for the contactors.
- A 1 A fuse in the +12 V feed is enough. The board draws about 70 mA.

### 8.3 HV tap

1. **Pack isolated and verified dead before you start.**
2. Take HV+ from the pack side, after the pack's main fuse, and HV− from the pack side.
3. Put a **1 A 1000 V DC fuse** in each lead, as close to the tap point as possible. A fuse protects
   the wire after it.
4. Run ≥ 600 V-rated wire from the fuses to the J3 plug: HV+ to pin 1, HV− to pin 3.
5. Wire J4 to **two separate chassis points with separate fixings** (section 3). The E/KE leads need
   no fuse.
6. Plug J4 in first, then J3.

**Only one insulation monitor per HV system.** Two monitors on the same pack disturb each other's
measurements. This includes a DC fast charger's monitor; use INHIBIT while fast charging (section 8.4).

### 8.4 CONT1, CONT2 and INHIBIT (stand-alone, optional)

These tell the board when contactors change state. Each change restarts the measurement, and the
reading is then labelled `pack` (contactors open, the board sees only the pack) or `system` (it sees
the whole HV system).

- **CONT1 / CONT2 from a high-side coil feed** (12 V when the contactor is commanded): wire straight
  in.
- **From a low-side VCU output** (pulls the coil's − side to ground when on): add a 10k pull-up to
  12 V on the wire and send `CFG CONT1 LOW` and/or `CFG CONT2 LOW`. **Never set LOW on a board
  stacked on the economizer.**
- **INHIBIT** (high = stop measuring) is for DC fast charging. The charger runs its own insulation
  monitor, and two monitors interfere. While it is high:
  - both bridge switches open;
  - the outputs hold their last state;
  - CAN and the status line show "measurement off".

  INHIBIT is active-high only, on purpose: an unwired input must never stop the board measuring.
- Unconnected, the inputs read "contactors open, measuring", which is safe.

### 8.5 CAN (optional)

- CANH to J2 pin 6, CANL to pin 5, and a ground reference to pin 2.
- The bus side is powered by the board itself and referenced to vehicle ground. The HV side stays
  isolated.
- Termination: JP1 (section 3). Close it only at a bus end.
- Default 500 kbit/s. Set `CFG CAN 250` for a VCU that expects an original iso165C at 250 kbit/s.

---

## 9. First checks in the vehicle

1. With HV off, power the 12 V side and confirm D4 is lit and D7 blinks.
2. Bring HV up. Within about 1–2 s the board gives a quick first estimate: MHS shows 30 Hz.
   OKHS / IMD_OK stay low until the first full measurement, a few seconds later.
3. Watch the status line for a minute:
   - `mode=NORM ok=1 diag=0000`.
   - `Vbus=` matches the pack voltage.
   - Rp and Rn are high: typically several MΩ or `inf` on a healthy system.
4. **Note the `Cy=` (Y-capacitance) figure.**
   - It shows how much capacitance the vehicle has between HV and chassis.
   - A measurement phase should be at least 6 × `tau=`. Each phase gives up after 4 s, so with `tau`
     above about 650 ms readings come out low (never high).
   - If that happens, raise the limit (`maxPhaseMs` in the firmware) or raise an issue.
5. **Known-resistor check.**
   - With the pack isolated, connect a resistor of about 1.5× the error threshold, from HV+ to chassis
     through a fused lead: at 400 V, 150 Ω/V is 60k, so use about 90k, rated for the pack voltage.
   - Re-energise. `Rp=` should read it within a few %.
   - Repeat with a resistor below the threshold (about 40k at 400 V): OKHS must drop.
   - Isolate, remove the resistor and confirm a normal reading.

   Repeat this check from time to time, for example once a year: it is the only check that catches a
   shorted resistor inside the board's bridge.
6. If you have a Bender IR155 or another reference monitor, compare readings, **one monitor connected
   at a time**.
7. Confirm the VCU (or the ESP32 nodes on CAN) see OK, warning and fault correctly.

---

## 10. Outputs

### 10.1 MHS and OKHS (IR155-style)

OKHS (and IMD_OK on the stacking header) is **high** when insulation is above the error threshold
and the board is measuring properly. It is low for an insulation fault, a device error, an earth-lead
fault, a stale reading or no power. A dead board always reads "not OK".

MHS is a PWM signal at about 9.6 V high (into a 2.2 kΩ load):

| Frequency | Meaning | Duty cycle |
|---|---|---|
| 0 (constantly low) | No power or not running | |
| 10 Hz | Normal: duty encodes the insulation resistance | 5–95 % |
| 20 Hz | Undervoltage (off by default) | as 10 Hz |
| 30 Hz | Speed start (first estimate after power-up) | 5–10 % good, 90–95 % bad |
| 40 Hz | Device error, including a stale reading and calibration in progress | 50 % |
| 50 Hz | Earth (chassis lead) fault | 50 % |

At 10 Hz: R (kΩ) = 90 % × 1200 / (duty − 5 %) − 1200, using the lower of Rp and Rn. The frequencies
and encoding follow the IR155 as documented; they have not yet been checked against a real IR155
side by side.

### 10.2 CAN (iso165C-compatible)

Classic CAN, 11-bit IDs, 500 kbit/s by default.

| ID | Direction | Content |
|---|---|---|
| 0x37 | IMD → bus, every 1 s | Insulation resistance in kΩ (the lower of Rp/Rn), status bits (fault, warning, chassis fault, device error, self test) and measurement status (off, outdated) |
| 0x22 / 0x23 | request / response | iso165C get and set commands: thresholds, mean factor, status, voltage, versions |
| 0x38 | IMD → bus, every 1 s, **off by default** | Rp, Rn, pack voltage, diagnostic word (`CFG CAN DETAIL ON`) |

- A VCU that supports a Bender iso165C should work unchanged.
- `lib/imd_can_rx` and `src/esp32can` in this repository are a ready-made receiver for ESP32 nodes.
  They are listen-only and drive a flag pin at WARNING or worse.
- CAN is for information and settings. A threshold set over CAN does change when OKHS drops, and
  "measurement off" holds the outputs as INHIBIT does. Nothing else on CAN affects the outputs.

### 10.3 Status frame to the economizer

Every 0.5 s on the stacking header UART (and on J2 pin 12):

```
$IMD,2,42,NORM,1,OK,20410,19870,3984,0,72,0000*40
```

The fields are:
- version and sequence number;
- MHS mode;
- OKHS (0/1);
- state;
- Rp and Rn in kΩ;
- pack voltage in 0.1 V;
- age of the last valid measurement in s;
- flags;
- diagnostic word;
- checksum.

The economizer shows it with `imd`; see its manual, section 8.5. The full definition is in
`lib/imd_core/imd_proto.h`.

---

## 11. Indicators and status

| Indicator | Meaning |
|---|---|
| D4 (red, left edge) | 12 V present, LV 3.3 V rail up |
| D7 (yellow, HV side) | Blinks 1 s on / 1 s off: HV-side microcontroller running. Steady on or off: firmware hung (the watchdog should reset it within 1 s) or no HV-side power. |

### Serial status line

Once a second (example):

```
# IMD mode=NORM ok=1 warn=0 state=ok age=0s Rp=20410k Rn=19870k Vbus=398.4 fP=498711ppm fN=501302ppm scope=system cyc=42 settled=1 relaxed=0 restarts=0 err=0/0 Cy=210nF tau=85ms avdd=3301mV diag=0000 cal=GB
```

| Field | Meaning |
|---|---|
| `mode` | What MHS shows: `NORM`, `UV`, `SSTG`/`SSTB` (speed start good/bad), `DEV` (device error), `EARTH`, `OFF` |
| `ok` | OKHS / IMD_OK as driven |
| `warn` | 1 = below the warning threshold (OKHS unaffected) |
| `state` | `ok`; `DEGRADED` = no valid measurement for 60 s, outputs show device error; `INTERLOCK` = latched device error (reset needed) |
| `age` | Seconds since the last valid measurement |
| `Rp`, `Rn` | Insulation HV+ and HV− to chassis, kΩ; `inf` = no measurable leakage |
| `Vbus` | Pack voltage |
| `scope` | `pack` (contactors open) or `system` |
| `cyc` | Completed measurement cycles |
| `settled`, `relaxed`, `restarts` | Measurement quality. Restarts count pack-voltage swings during a phase (acceleration, regen). A `relaxed` cycle was measured with ripple and can trip a fault but never clear one. |
| `err` | Consecutive low cycles / earth-fault cycles |
| `Cy`, `tau` | Estimated Y-capacitance and settling time constant (−1 = not known yet) |
| `avdd` | ADC supply check |
| `diag` | Self-test word, below. 0000 = all good. |
| `cal` | `G` gain and `B` bridge calibration done; `-` = not done |

### Diagnostic bits

`diag` is the sum of these values (hex). The same word is in the frame, on CAN (0x38) and in the
economizer's `imd` display.

| Bit | Meaning | Likely cause |
|---|---|---|
| 0001 | ADC not responding | Board fault |
| 0002 | ADC supply outside 3.0–3.6 V | HV-side regulator or reference fault |
| 0004 | Isolated 5 V outside 4.5–5.6 V | Isolated supply (U3) fault, low 12 V |
| 0008 | No HV (below 20 V) | HV off, J3 unplugged, HV tap fuse blown |
| 0010 | Last cycle unsolvable | A bridge switch or divider resistor fault |
| 0020 | R0 interlock latched | Firmware fault; power-cycle |
| 0040 | E/KE mismatch | Chassis lead broken or loose |
| 0080 | Not fully calibrated | Do section 6.2 |
| 0100 | No valid measurement for 60 s | Continuous heavy ripple, or a fault above |
| 0200 | Last reset was the watchdog | Firmware hang; report it |
| 0400 | Stored settings were corrupt, defaults in use | Re-enter settings |
| 0800 | CAN bus-off or error-passive | Wiring, bit rate, termination |
| 1000 | Measurement switched off over CAN | VCU command |

---

## 12. Serial commands

Commands are not case sensitive; values keep their suffix (`k`, `M`).

| Command | Does |
|---|---|
| `LOG ON` / `LOG OFF` | Status line on / off (frames continue) |
| `CFG` | Show the settings |
| `CFG ERR <n>/V` or `CFG ERR <n>k` | Error threshold: 50–2000 Ω/V, or a fixed 30–1000 kΩ |
| `CFG WARN <n>/V` or `CFG WARN <n>k` | Warning threshold: 50–5000 Ω/V, or a fixed 40–2000 kΩ |
| `CFG MEAN <1-20>` | Low cycles in a row before a trip |
| `CFG CAN OFF\|250\|500` | CAN off or bit rate |
| `CFG CAN DETAIL ON\|OFF` | Extra 0x38 frame |
| `CFG CONT1\|CONT2 HIGH\|LOW` | Contactor input polarity (stand-alone only) |
| `CAL` | Show the calibration |
| `CAL GAIN <V>` | Gain calibration, with E/KE tied to HV+ (section 6.2) |
| `CAL BRIDGE <ohms>` | Bridge calibration, with Rcal from HV+ to E/KE |
| `CAL ABORT` | Stop a running calibration step |
| `CAL CLEAR` | Back to nominal values |

The warning threshold never works below the error threshold: if set lower, it is raised to the
error threshold.

---

## 13. Insulation testing the vehicle (megger, hi-pot)

**Unplug J3 before any insulation-resistance (megger) or dielectric (hi-pot) test** of the pack or HV
harness. Also unplug J4 if the test is between chassis and anything else.

- With the board connected, the megger reads the board's own 2.4 MΩ, not the vehicle's insulation.
- A 1000 V megger overdrives the board's measurement inputs.
- A hi-pot test can destroy the board.

Plug J3 back in afterwards and check the status line shows a fresh, normal reading.

---

## 14. Troubleshooting

| Symptom | Check |
|---|---|
| D4 not lit | 12 V on J2 pin 1 (or through the economizer), GND, fuse; stacked: the economizer's 0.2 A fuse F1 may have tripped |
| D4 lit, D7 not blinking | Firmware not loaded (section 5); HV-side supply (section 4 step 4) |
| Nothing on the serial port | TX/RX crossed? 3.3 V adapter? 115200 baud? Stacked: use `imd send` from the economizer |
| `ADS1220 NOT RESPONDING` at start | Board fault around U10; diag 0001 |
| `mode=DEV diag=0008` | No HV: J3 unplugged, HV off, HV tap fuse blown |
| `mode=EARTH diag=0040` | A chassis lead is broken or loose; E and KE must go to separate points |
| `state=DEGRADED`, diag 0100 | No valid measurement for 60 s: watch `restarts`. Heavy continuous ripple, or a Y-capacitance too large for the phase time (`tau` high) |
| Rp/Rn read lower than expected on a healthy system | `tau=` above ~650 ms (large Y-capacitance): phases time out early and read low. Raise `maxPhaseMs` |
| Reading changes when contactors open/close | Normal: `scope` changes from `pack` to `system` and the inverter/charger insulation is included |
| `cal=--` | Not calibrated: section 6.2 |
| `CAL FAILED` | Wiring for that step, or a typing error in the value |
| OKHS low while charging at a DC fast charger | Two monitors interfering: use INHIBIT during fast charging |
| `diag=0800` | CAN: wiring, termination, bit rate (`CFG CAN 250\|500`) |

---

## 15. Ratings and limits

| Item | Value |
|---|---|
| Supply | 12 V systems, about 9–16 V; survives a 24 V jump start and a 36 V load dump. About 70 mA (0.8 W). |
| Pack voltage | 20–450 V working (measurement full scale 548 V). Below 20 V: device error. |
| Error threshold | Default 150 Ω/V, 2 cycles, 25 % hysteresis |
| Warning threshold | Default 500 Ω/V, status only |
| Response time | One cycle takes 1–8 s depending on Y-capacitance; a fault trips after 2 cycles, typically 2–16 s |
| Accuracy | About 1 % after calibration (simulated; not yet measured on hardware) |
| Y-capacitance | Tested in simulation to 1 µF |
| Board's own loading | 2.4 MΩ chassis to HV− permanently, plus 480 kΩ to one rail during each measurement phase |
| MHS / OKHS | ~9.6 V high into 2.2 kΩ, short-circuit proof |
| CAN | Classic CAN 2.0A, 500 or 250 kbit/s, iso165C message set, isolated transceiver (ISO1042) |
| Serial | 3.3 V, 115200 baud, 8N1 |
| Isolation | 12 V side to HV side through reinforced-rated isolators with milled slots; **not hi-pot tested** |
| Board size | 110 × 66 mm; six M3 holes (69 × 59 mm grid matching the economizer, plus two on the right) |
| Connectors | Molex Micro-Fit 3.0: J2 2×6 (43045-1200), J3 1×3 (43650-0300), J4 1×2 (43650-0200) |
