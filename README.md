# DIY insulation monitor (IMD) for EV conversions

An insulation monitoring device for DIY EV conversions. It measures the insulation resistance from
HV+ and HV- to chassis using a switched-resistor bridge, and has Bender IR155-compatible outputs
(MHS PWM + OKHS) plus a Bender iso165C-compatible CAN interface. It stacks on the contactor economizer board, or runs stand-alone with one 12-pin harness plug
(power, MHS/OKHS, optional contactor and inhibit inputs, UART): see DESIGN_NOTES "Stand-alone use".

**Status:** rev A first pass: schematic, routed 110 x 66 mm PCB (JLCPCB outputs in `hw/fab/`), firmware core host-tested (55 tests). Nothing built or run on hardware yet. DIY and uncertified: not a substitute for a
certified IMD in a product.

| Path | What |
|---|---|
| `HANDOFF.md` | Requirements, measurement method, economizer interface |
| `DESIGN_NOTES.md` | Part choices, calculations, PCB rules, open items |
| `hw/` | KiCad 10 schematic generated from `hw/design.py` (`imd_schematic.pdf` to view) |
| `src/imd/`, `lib/imd_core/` | IMD board firmware (STM32G0B1) and its host-testable core |
| `lib/ir155_decoder/`, `src/m5dial/` | IR155 MHS decoder for an M5Dial (ESP32-S3) |
| `lib/imd_can_rx/`, `src/esp32can/` | ESP32 CAN monitor example: listens for the IMD's CAN frames, prints status, drives a flag pin |
| `test/` | Host unit tests: decoder, bridge maths, state machine vs. a simulated vehicle, UART frames, CAN messages (both ends) |
| `BENCH_TEST.md` | Bench test of the IMD firmware on a Nucleo with a scaled low-voltage bridge (no HV), CAN included |

```
pio run -e imd             # IMD firmware for the PCB (STM32G0B1KB, upload with -t upload)
pio run -e imd_nucleo_g0b1 # bench: Nucleo-G0B1RE (with CAN)
pio run -e imd_nucleo_g031 # bench: Nucleo-G031K8 (no CAN)
pio run -e m5dial          # decoder for the M5Dial
pio run -e esp32can        # ESP32 CAN monitor example (listen-only)
pio test -e native         # host tests; needs gcc/g++ on PATH, e.g. MSYS2:
                           #   PATH=/c/msys64/mingw64/bin:$PATH pio test -e native
```

MIT licensed. See `LICENSE`.
