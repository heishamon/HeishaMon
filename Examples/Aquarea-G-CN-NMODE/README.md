# Aquarea G-generation: reading the CN-NMODE text screen (read-only)

Status: working read-only decoder on one unit. Nothing is ever written to the pump (TX is disabled in hardware by a level shifter that is held off). Only one unit has been tested, so please treat every field meaning below as "seen on one unit" unless it says "checked".

Tested unit: indoor WH-ADC0916G9E8 (all-in-one with tank), outdoor WH-UX12FE8, 3-phase, built around 2015.

## Why standard HeishaMon fails

HeishaMon speaks the binary CN-CNT protocol (0x71 query, 0x31 answer, 9600 8E1). On this G-series unit the HeishaMon OT PCB was plugged into CN-NMODE. That port does not answer the query. It streams an ANSI/VT100 text screen continuously, so HeishaMon logs "Received bad header" (it sees `0x20` spaces and `0x55` from `STARTUP`).

I have not tried CN-CNT, and I have not measured whether CN-NMODE and CN-CNT share the UART on G.

## Line and frame format

- 9600 baud, 8 data bits, even parity, 1 stop bit, 5 V TTL. Clean text at this setting; I did not prove it is the only one that works.
- One frame every 1 to 2 s. A frame starts with `ESC[0;0H` and ends with `ESC[0J`. Lines are cleared with `ESC[0K` and end with CR LF.
- Each table is a name line followed by a value line. Values are hex, printed under the names. A value belongs to the name whose centre column is closest. Some names have two values (for example `WATER_TMP_AD` = word + byte, `ER_CODE` = two bytes).
- A frame is accepted only when all 51 named fields and the two unnamed raw rows are present.

Values look already decoded (no -128 / -1 offsets as in the binary protocol). Temperature words are `word / 256` = °C.

## Files

| File | Content |
|---|---|
| `captures/aquarea_raw_capture.txt` / `.bin` | a few raw frames from a heating-mode unit (escape codes shown as `<ESC>`; the `.bin` is the same bytes) |
| `aquarea_scan/stream_parser.h` | frame parser, plain C++, no Arduino dependency |
| `aquarea_scan/aquarea_scan.ino` | ESP8266 sketch: listen-only, serves the parsed fields as JSON at `/data` |

Comments in the sketch are partly Danish. The Wi-Fi setup page in the sketch is only a convenience for my own board.

## Fields that are checked against a measurement

| Field | Decoding | Checked against |
|---|---|---|
| `OUT_TEMP` | signed int8, °C | remote display |
| `WATER_TMP_AD` word, `IN_TMP_AD` word, `TANK_TMP_AD` word | word / 256 = °C | remote display |
| `COMPHZ` | Hz | remote display |
| `HPOWER`, `TPOWER` | electrical power, W (`TPOWER` includes the booster heater) | whole-house meter: within about 1 % over one night (30.11.2026, 00-08, with the other metered loads subtracted). `CPOWER` not tested (cooling is locked) |
| `O_CUR` | 0.2 A steps, about 138 W per step | `HPOWER` / `TPOWER` |
| `R_MODE` bits 0, 1, 4, 7 | unit on, HEAT on, TANK on, booster heater request | pressing the remote buttons one at a time |
| `FLAG3` bit 1 (`0x02`) | defrost running | one watched defrost |
| `OUTPUT` bit `0x0200` | tank (DHW) cycle active, probably the 3-way valve | follows `TPOWER` and `REMO_SET` over many tank cycles |

The full field list with confidence levels is in [FIELDS.md](FIELDS.md). The rest of this file only covers what was added since.

## Pump fields (no flow value exists in the stream)

There is no flow field. The service manual (PAPAMY1502073CE) says the G series has only a magnetic flow switch with a 11.1 L/min set point, on/off only, and no L/min display.

- `PM_DUTY`: pump PWM command. Raw 128 (0x80) in normal heating, 200 during defrost, near 64-70 at the lowest. Interpreting 128 as 50 % duty is my reading, not confirmed.
- `PM_RPM`: stays at about 69 (about 3,450 rpm if it follows HeishaMon's `(byte - 1) x 50` scaling) at any compressor frequency, about 82 during defrost. It follows `PM_DUTY` and not the compressor, so it is pump feedback, not flow.
- `PM_TAP`: 4 in normal operation. Probably the pump speed step. The manual's default speed is 4 of 7, set in service menu S02.

Heat output can therefore only be estimated: `P[W] = flow[L/min] x deltaT x 69.73`. I assume the nominal 34.4 L/min for the WH-UX12FE8 at `PM_RPM` 69, scaled linearly with `PM_RPM`. It is an assumption and the whole COP below scales with it. Water delta-T is only 2 to 4 K with 0.4 to 0.5 K sensor steps, so single values are noisy; daily sums are better.

Example estimate (30.11 / 01.12.2026, outdoor about -2 to +1 °C): COP room heating 3.07 / 3.83, COP tank 1.61 / 1.87. The tank number looks too low, probably because the tank loop flow differs from the assumed one.

## Tank cycle behaviour (one unit)

- Tank mode starts when the tank temperature falls about 8 K under the tank set point (manual: heat pump ON at set minus 8). With `TANK_SET` 52 (see FIELDS.md) the cycles start at about 43.5 °C.
- Before every cycle the tank temperature drops quickly, then rises about 0.6 K/min during the cycle, linearly.
- The tank sensor is a thermistor at CN-TH2 (supplied with the tank). Where it sits in the tank is not documented in the text I could extract.

## Still unknown

- `R1_TMP_AD`: behaves like a refrigerant or heat-exchanger temperature (follows water out within about 1.5 K, with lag). Not confirmed.
- `WATER2_TMP_AD`, `CPOWER`, `O_VAL`, `INPUT` bits 8-9, `FLAG0..2`, the two unnamed raw rows, `ER_CODE` when non-zero.
- Whether F, G and the remote-bus register map share fields (see FIELDS.md for the comparison with `slqa/aquarea_esphome`).

## Ask

If you have a G-series unit, a service manual page with the CN-NMODE screen, or know what the field names mean, please say so in the thread. Captures from a unit with an active error code, or one in cooling, would be especially useful.
