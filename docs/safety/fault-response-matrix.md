# Fault-response matrix

What the IMD board does for each credible fault, how it notices, what its outputs show, and what
evidence exists. Written for anyone checking whether a fault can make the board **look healthy when
it is not**, the failure mode that matters most for an insulation monitor.

Started 2026-11-30 after peer review. Rev A hardware, firmware 2.0+ (`lib/imd_core`, `src/imd`).

**Evidence columns**
- *Host test*: a test in `test/` (`pio test -e native`). They run the real firmware logic against a
  simulated vehicle, not hardware.
- *Bench*: a step in `BENCH_TEST.md` (Nucleo + scaled low-voltage bridge). **None has been run yet.**
- *Analysis*: reasoning or a calculation in `DESIGN_NOTES.md`, not a test.

Nothing in this table has been verified on an assembled board or at high voltage.

**Output words used below**
- *Device error*: MHS 40 Hz, OKHS / IMD_OK low, frame mode `DEV`, CAN "system failure".
- *Earth fault*: MHS 50 Hz, OKHS low.
- *Fault*: MHS 10 Hz with the measured value, OKHS low.
- *Invalid*: device error output for a reading that is no longer current (stale).
- *diag*: bit in the 16-bit diagnostic word (UART frame field 12, CAN 0x38, status line).

## Insulation faults (the job itself)

| ID | Fault | Detection | Time to output | Output | Evidence | False-healthy risk |
|---|---|---|---|---|---|---|
| I-01 | Leakage HV+ to chassis below threshold | Bridge solve, Rp < 150 ohm/V x Vbus (default) for 2 cycles | 2 cycles (2-16 s, Y-cap dependent) | Fault | Host: `test_fault_below_100_ohm_per_volt_drops_okhs`, `test_fault_appearing_while_running_trips_and_recovers`. Bench 6.5 | See C-05/C-06 (shifted trip point) |
| I-02 | Leakage HV- to chassis below threshold | Same, Rn | Same | Fault | Host: same tests. Bench 6.5 | See C-05/C-06 |
| I-03 | Symmetric leakage (both rails equally low) | Solve handles Rp and Rn separately | Same | Fault | Host: `test_solve_matches_forward_model` (6 x 6 grid incl. equal pairs). Simulated 60k / 60k: correct | None known |
| I-04 | Leakage between thresholds (warning band) | Warning threshold 500 ohm/V, 2 cycles | 2 cycles | Warning flag (frame 80, CAN), OKHS stays high | Host: `test_warning_threshold_sets_and_clears_without_touching_okhs` | n/a |
| I-05 | Fault appears at start-up | First cycle uses speed start; OKHS only after a full cycle | ~1.2 s SST, OKHS after first cycle | SST bad (30 Hz, 90-95 %) then Fault | Host: `test_startup_gives_speed_start_then_normal` | None known |
| I-06 | Large Y-capacitance (up to 1 uF) | Phases run longer (up to `maxPhaseMs` 4 s), extrapolation | Longer cycles | As above | Host: `test_large_y_cap_still_converges` | None known up to 1 uF |
| I-07 | Second, slower capacitive path (Y-cap behind its own resistance: chassis node not a single exponential) | Same algorithm | Same | Faults trip; healthy reads **low** if the slow path is longer than `maxPhaseMs` | Host: `test_two_time_constants_never_false_healthy` (0.2-4.7 s paths, 30k on each rail) | Was real: a float-cancellation bug read a 30k fault as 152k. Fixed 2026-11-30; test fails on the old code |

## Measurement path, component faults (HV side)

All values at 450 V. "Read" = what the board reports with that component fault and a real 30k
(75 ohm/V) insulation fault present; from `test_component_faults_do_not_hide_a_real_fault` and the
simulations behind it.

| ID | Fault | Detection | Output | Evidence | False-healthy risk |
|---|---|---|---|---|---|
| C-01 | R0 switch stuck **open** (TPSI2140 dead, EN line open) | Both phases identical: unsolvable, 3 cycles | Device error (diag 0010) | Host: `test_dead_r0_switch_is_device_error`. Bench 6.7 | None |
| C-02 | R0 switch stuck **closed** (P or N) | Not detected directly; readings wrong (one rail reads ~0.4-1.6 M on a healthy system) | Readings biased low; 30k faults on either rail still trip or give device error | Host: `test_component_faults_do_not_hide_a_real_fault` | None found (errs to false alarm) |
| C-03 | Both R0 switches commanded on (firmware bug) | Output interlock in `setR0()` | Device error, latched until reset (diag 0020) | Code review only (cannot be triggered without a bug) | None |
| C-04 | One part shorted in the **VBUS** sense string | Not detected; VBUS reads 33 % high, ratios low | Readings biased low (false alarms near threshold) | Host: `test_component_faults_do_not_hide_a_real_fault` | None found |
| C-05 | One part shorted in the **R0P** string (R0P 360k instead of 480k) | Not detected while running (the solve cannot separate R0P from R0N); a recalibration would show it | **Rn reads ~33 % high**, so the effective trip point moves from 150 to ~112 ohm/V | Host: `test_shorted_r0_part_still_trips_at_regulatory_limit` (100 ohm/V on the other rail still trips), `test_component_faults_do_not_hide_a_real_fault` | **Mitigated** by the 150 ohm/V default (decided 2026-11-30): the legal 100 ohm/V is still detected. With a threshold set below ~133 ohm/V the blind band returns |
| C-06 | One part shorted in the **R0N** string | Same as C-05, mirrored | Rp reads ~33 % high (trip point ~112 ohm/V on HV+) | Same | **Mitigated**, as C-05 |
| C-07 | One part shorted in the **E** or **KE** sense string | E/KE mismatch (one channel reads 33 % high) | Earth fault (diag 0040) | Host: `test_component_faults_do_not_hide_a_real_fault` (30k still not healthy). Analysis | None found |
| C-08 | One part **open** in the VBUS string | VBUS reads ~0 | Device error (diag 0008, "no HV") | Analysis; host `test_no_hv_is_device_error` covers the reaction | None |
| C-09 | One part open in the E or KE string | That channel reads ~0: E/KE mismatch | Earth fault | Analysis; host `test_broken_ke_wire_is_earth_fault` covers the reaction | None |
| C-10 | One part open in an R0 string | That phase has no R0: unsolvable | Device error after 3 cycles | Analysis (same as C-01) | None |
| C-11 | Several parts of one string shorted (common cause: contamination, conductive debris) | Depends on the string: as C-04..C-07 but larger shifts | VBUS / E / KE: biased low or earth fault. **R0 strings: larger blind band** (two of four shorted: ~2x reading) | Analysis | **Yes for R0 strings.** Mitigation: conformal coat, threshold margin, periodic known-resistor check |
| C-12 | Board contamination between HV nodes and LV ground (across the barrier) | A real leakage path HV to chassis: measured as insulation fault | Fault | Analysis | None (errs to fault) |
| C-13 | ADC input clamp / ADS1220 damaged on one channel | Channel reads wrong or rail-stuck; E/KE mismatch or unsolvable | Earth fault or device error | Analysis | Not analysed for every failure shape: **open item** |

## Chassis connection (E / KE)

| ID | Fault | Detection | Output | Evidence | False-healthy risk |
|---|---|---|---|---|---|
| E-01 | E wire open | E/KE differ by > max(10 V, 5 % Vbus) at end of phase P, 2 cycles | Earth fault | Host: `test_broken_e_wire_is_earth_fault_not_perfect_isolation`. Bench 6.6 | None |
| E-02 | KE wire open | Same | Earth fault | Host: `test_broken_ke_wire_is_earth_fault`. Bench 6.6 | None |
| E-03 | Both wires open | E driven by R0 alone, KE ~0: mismatch | Earth fault or device error | Host: `test_both_chassis_wires_broken_is_not_healthy` | None |
| E-04 | **Both wires intact to each other but their common chassis point is lost** (shared ring terminal loose, both on one bolt) | **Not detectable**: E and KE agree and see only the board's own dividers | Reads as perfect insulation | Analysis | **Yes.** Installation rule: E and KE go to **separate** chassis points with separate fixings (as for the IR155). Stated in DESIGN_NOTES "Connectors" |
| E-05 | Intermittent E or KE | Earth fault needs 2 consecutive cycles; a single bad cycle is held | Earth fault only if it persists | Not tested | Low; **open item** (test with an intermittent model) |
| E-06 | E/KE through an abnormal impedance (corroded joint, kOhm-MOhm) | Mismatch only above 10 V / 5 %: a high-resistance chassis joint in series looks like extra insulation resistance | Readings biased high by the joint resistance | Analysis | **Yes, partial**: a joint of R adds up to R to the reading. Matters only near threshold for joints of tens of kOhm. **Open item** |

## Supplies, ADC and MCU

| ID | Fault | Detection | Time | Output | Evidence | False-healthy risk |
|---|---|---|---|---|---|---|
| S-01 | ADS1220 not responding | Register read-back at start, retried every 5 s | Immediate / 5 s | Device error (diag 0001) | Bench 6.1, 6.11. Host: reaction via `test_no_hv_is_device_error` | None |
| S-02 | ADC conversion timeout (DRDY stuck) | 50 ms timeout per conversion | 50 ms | Device error (diag 0001) | Bench 6.11 | None |
| S-03 | ADC supply / reference out of range | AVDD measured against internal reference every 10 s (3.0-3.6 V) | <= 10 s | Device error (diag 0002) | Not tested (needs a variable supply on the bench): **open item** | None if detected |
| S-04 | Reference drift within range | Not detected | - | - | Analysis: all three channels use the same reference and the bridge works on ratios VE/VBUS, so a common gain error cancels | None (ratiometric) |
| S-05 | Isolated 5 V (UCC12050) out of 4.5-5.6 V | VISO/2 on PA0 every sample set | ~45 ms | Device error (diag 0004) | Host: `test_viso_out_of_window_is_device_error` | None |
| S-06 | Isolated supply dead | HV side unpowered: ISO7763**F** outputs default low | Immediate | OKHS / IMD_OK low, MHS no signal | Analysis (datasheet default-low) | None |
| S-07 | 12 V supply lost | Board dead | Immediate | OKHS low, MHS no signal | Analysis | None |
| S-08 | MCU hangs | Independent watchdog, 1 s | 1 s | Reset: outputs low, speed start, then normal; diag 0200 after the reset | Not tested (needs a deliberately hung build) | None |
| S-09 | Calibration record corrupt | CRC + magic + range check at start | Start-up | Nominal values (diag 0080) | Host: `test_cal_crc_and_validation` | Uncalibrated accuracy only |
| S-10 | Settings record corrupt | CRC + range check | Start-up | Defaults (diag 0400) | Code review | None (defaults are the safe thresholds) |

## Operating conditions

| ID | Condition | Behaviour | Evidence | False-healthy risk |
|---|---|---|---|---|
| O-01 | No HV (pack off, or HV tap open / fuse blown) | VBUS < 20 V: device error (diag 0008) | Host: `test_no_hv_is_device_error`. Bench 6.2 | None |
| O-02 | Pack-voltage transients (acceleration, regen) | Phase restarts on > 0.5 % VBUS movement; nothing across a transient is used | Host: `test_vbus_swings_hold_reading_then_go_stale`, `test_noise_does_not_cause_false_trips` | None |
| O-03 | Continuous ripple | After 5 restarts a phase may finish with a 2 % limit ("relaxed", flag 04). **A relaxed cycle may trip but never clear a fault** | Host: `test_small_ripple_finishes_in_relaxed_mode`, `test_relaxed_cycles_cannot_clear_a_fault` | None (relaxed cannot clear) |
| O-04 | No valid measurement for 60 s with HV live (stale) | Outputs **invalid**: device error, OKHS low, frame DEG/DEV, CAN "outdated". Recovers on the next valid cycle | Host: `test_vbus_swings_hold_reading_then_go_stale` | None (changed 2026-11-30; it used to hold the last result) |
| O-05 | INHIBIT (DC fast charging) | R0 off, outputs hold, flagged (frame 08, CAN "measurement off"); the reading's age is frozen, so a stale reading stays invalid and a fresh one must be renewed within its window after INHIBIT | Host: `test_inhibit_opens_both_switches_and_holds_state`, `test_inhibit_does_not_go_stale`, `test_inhibit_freezes_age_and_keeps_stale_outputs` | By design, the held result is not current: receivers must honour the inhibited / measurement-off flags. Policy in DESIGN_NOTES |
| O-06 | Contactor state changes | Cycle restarts; result labelled pack / system | Host: `test_contactor_change_restarts_and_labels_scope` | None |
| O-07 | Second insulation monitor on the same HV bus (e.g. DC charger's) | Readings disturbed; use INHIBIT | Analysis | Depends on the other monitor: **use INHIBIT** |
| O-08 | Megger / hi-pot test with J3 connected | Board loads the measurement, ADC inputs overstressed | Procedure: unplug J3 (DESIGN_NOTES "Insulation testing") | n/a (damage, not false reading) |

## Outputs and interfaces

| ID | Fault | Behaviour | Evidence | False-healthy risk |
|---|---|---|---|---|
| X-01 | OKHS / MHS shorted to ground | 470 ohm 2512 limits current indefinitely; the VCU sees "not OK" | Analysis (DESIGN_NOTES "IR155-style outputs") | None |
| X-02 | **OKHS wire shorted to +12 V** (harness fault) | The VCU sees OKHS high whatever the IMD says | Analysis | **Yes, at the receiver.** The IMD cannot detect it. Mitigation: a receiver should also check the MHS frequency/duty (as with an IR155), or use CAN |
| X-03 | UART link lost | Economizer reports `LOST` after 2 s; information only | Economizer host tests (frame parser) | None (UART controls nothing) |
| X-04 | CAN bus-off / error-passive | Recovery attempt every 1 s; diag 0800 | Bench 7 | None (CAN is information + settings) |
| X-05 | No 0x37 frames reach a CAN receiver | Receiver library: LOST after 3 s | Host: `test_timeouts` (test_can_rx) | None (receiver reports LOST) |
| X-06 | Thresholds set too low (UART `CFG ERR`, CAN 0x28) | Ranges enforced (error 30-1000k, 50-2000 ohm/V); CAN set commands can be locked (0xCA) | Host: `test_set_thresholds_ranges_and_lock` | Configuration risk: a low threshold is a deliberate setting |

## Open items found while writing this

1. **C-05 / C-06, C-11: shorted R0-string parts shift the trip point.** Decided 2026-11-30: default
   error threshold raised to 150 ohm/V, so one shorted part still trips at the legal 100 ohm/V. Still
   open: two shorted parts in one string (C-11) shift it further; a later revision could use six
   parts per R0 string (one short = 20 %), and the periodic known-resistor check in the vehicle
   (`DESIGN_NOTES` "Calibration" step 3) would catch either.
2. E-05 intermittent chassis wire: add a simulation test.
3. E-06 corroded / high-resistance chassis joint: quantify and test.
4. S-03 ADC supply check: bench test with an adjustable supply.
5. C-13 ADC input damage: enumerate failure shapes.
6. Every row: hardware evidence (bench, then HV bench, then vehicle) is still missing.
