# OpenIMD: open-source insulation monitor for EV conversions

[![CI](https://github.com/robertwa1974/OpenIMD/actions/workflows/ci.yml/badge.svg)](https://github.com/robertwa1974/OpenIMD/actions/workflows/ci.yml)

OpenIMD is an insulation monitoring device (IMD) for DIY EV conversions. It measures the insulation resistance from
HV+ and HV- to chassis using a switched-resistor bridge, and has Bender IR155-compatible outputs
(MHS PWM + OKHS) plus a Bender iso165C-compatible CAN interface. It stacks on the contactor economizer
board, or runs stand-alone with one 12-pin harness plug (power, MHS/OKHS, CAN, optional contactor and
inhibit inputs, UART): see DESIGN_NOTES "Stand-alone use".

> **DIY and uncertified.** This is a prototype that has not been built or run on hardware. It is not a
> substitute for a certified insulation monitor in a product. Its job is to tell you when a high-voltage
> system is unsafe, so treat every claim below as "designed and simulated", not "proven".
>
> OpenIMD is an independent project. It is not affiliated with Bender, openinverter.org or the
> OpenInverter project; "IR155" and "iso165C" are named only to describe the compatible interfaces.

![Rev A, top side (render)](hw/fab/imd_3d_top.png)

## Status

| Item | Status |
|---|---|
| Schematic | Rev A, first pass, two external peer reviews applied (`DESIGN_NOTES.md` "Peer review") |
| PCB | Rev A routed, 110 x 66 mm; DRC clean; HV clearance check 3.50 mm minimum |
| Fabrication files | `hw/fab/` (JLCPCB gerbers, BOM, CPL); **not ordered yet** |
| Firmware | Host-tested against a simulated vehicle (63 tests, CI on every push); builds for the PCB and two Nucleo bench boards |
| Fault analysis | [`docs/safety/fault-response-matrix.md`](docs/safety/fault-response-matrix.md): every credible fault, its detection, outputs and evidence, including known false-healthy risks |
| Low-voltage bench test | Procedure written (`BENCH_TEST.md`), **not run** |
| Assembled board | **Not built** |
| High-voltage validation | **Not done** |
| In-vehicle validation | **Not done** |

## What is where

| Path | What |
|---|---|
| `OPERATORS_MANUAL.md` | Fitting, programming, calibration, installation, outputs, commands, troubleshooting |
| `HANDOFF.md` | Requirements, measurement method, economizer interface |
| `DESIGN_NOTES.md` | Part choices, calculations, PCB rules, firmware behaviour, protocols, peer review, open items |
| `docs/safety/` | Fault-response matrix |
| `hw/` | KiCad 10 design generated from `hw/design.py` (`imd_schematic.pdf` to view); fab outputs in `hw/fab/` |
| `src/imd/`, `lib/imd_core/` | IMD board firmware (STM32G0B1) and its host-testable core |
| `lib/ir155_decoder/`, `src/m5dial/` | IR155 MHS decoder for an M5Dial (ESP32-S3) |
| `lib/imd_can_rx/`, `src/esp32can/` | ESP32 CAN monitor example: listens for the IMD's CAN frames, prints status, drives a flag pin |
| `test/` | Host tests: bridge maths, state machine vs. a simulated vehicle (incl. component faults and a second capacitive path), calibration, UART frames, CAN messages (both ends), IR155 decoder |
| `BENCH_TEST.md` | Bench test of the IMD firmware on a Nucleo with a scaled low-voltage bridge (no HV), CAN included |

## Build

```
pio run -e imd             # IMD firmware for the PCB (STM32G0B1KB, upload with -t upload)
pio run -e imd_nucleo_g0b1 # bench: Nucleo-G0B1RE (with CAN)
pio run -e imd_nucleo_g031 # bench: Nucleo-G031K8 (no CAN)
pio run -e m5dial          # decoder for the M5Dial
pio run -e esp32can        # ESP32 CAN monitor example (listen-only)
pio test -e native         # host tests; needs gcc/g++ on PATH, e.g. MSYS2 on Windows:
                           #   PATH=/c/msys64/mingw64/bin:$PATH pio test -e native
```

MIT licensed. See `LICENSE`.
