# Aquarea G-generation (WH-ADC0916G9E8): CN-NMODE ASCII status screen, decoded field list

Field-by-field notes for the text screen that G-generation units stream on CN-NMODE (9600 8E1). Everything here comes from one unit, read passively; scalings were checked against the unit's display where stated. See [README.md](README.md) for the overview, the parser and the capture.

## Summary

HeishaMon (ESP8266, OT PCB) connected to CN-NMODE of an older Aquarea all-in-one only logs "Received bad header". The port does not answer the binary request/response protocol. It streams a continuous text screen with ANSI cursor codes instead. The included parser reads most values (temperatures, compressor frequency, power fields, flags). The data is *read-only*: nothing was written to the unit, and the binary protocol has not been tested on any port yet.

## Prior art

This is not the first report of a text stream on CN-NMODE. Issue #229 ("Need help with CN-NMODE in F series", opened 2021) says: "in CN-NMODE in F series there is ASCII stream with status information", with a screenshot. It has no decoded fields. As far as I can tell this is the first field list for a G-series unit, with several fields checked against the unit's display.

Related, for context:

- #647 "Panasonic series G" (WH-MHF09G3E5, closed as not planned): no ASCII screen mentioned, a maintainer guessed "probably there is a CN-CMODE connector".
- #203 "CN-NMODE isn't working" (WH-SDC07F3E5): no data over CN-NMODE, answered with "earlier F series ... not supported".
- #229 also contains this sentence: "there is possibility to request internal address value, when send 2 bytes ASCII coded address". No format or address map is given, and it is about reading. I have **not** tried it and do not know the format. I have only ever sent HeishaMon's standard 111-byte read query to this port, and I saw no change in any setting afterwards.
- Connector note: #229 says "Tx/Rx lines are shorted with not populated CN-CNT, like in H series". In #886 a maintainer writes that "cn-nmode and cn-cnt is the same, just missing the 12v power", and in #724 another writes that on H and J series "CN-CNT and CN-NMODE was the same port hardwire connected" (M series differs, with an optional PCB and CN-CNT2). Neither issue describes a text screen. I have not measured CN-NMODE against CN-CNT on my unit.
- `slqa/aquarea_esphome` and `v-s-c-o-p-e/geisha_aquarea_panasonic_arduino_esp8266_proxy` target F-series units through the wired remote controller bus (960 baud, 8E1, inverted), not CN-NMODE or CN-CNT. slqa writes that G "should also work", unconfirmed.

## Hardware

- Heat pump: Panasonic Aquarea all-in-one, 3-phase, built around 2015. Indoor unit WH-ADC0916G9E8 (G generation). I have not checked the outdoor unit label.
- HeishaMon OT PCB, official ESP8266 firmware.
- Connected with the 4-pin cable to **CN-NMODE** (pin 4 = 5 V, 3 = TX from the pump, 2 = RX to the pump, 1 = GND). The PCB is powered through the cable.
- CN-CNT exists on the pump PCB, but with no connector soldered to it, nothing is plugged into it. I have **not** measured whether CN-NMODE and CN-CNT are connected, and I have not tried CN-CNT.

## What HeishaMon showed

Standard query sent (`71 6C 01 10 00 …`, 111 bytes incl. checksum), at 9600 8E1 on GPIO13/GPIO15 with `Serial.swap()`. Answer: only single bytes `0x20` and `0x55`, "Received bad header". Swapping TX/RX made no difference.

This is explained below: `0x20` is a space and `0x55` is `U` (from `STARTUP`) in the text stream. HeishaMon was reading the text screen and rejecting it.

## What I did

Wrote a small ESP8266 sketch (same pins, GPIO5 low = TX level shifter disabled during passive listening) that:

1. scans baud 2400 to 115200 with parity N/E/O, listens passively, sends the standard read query once and logs everything as hex;
2. then, after finding the text, runs in listen-only mode and parses the stream. TX is disabled, nothing is sent to the pump.

Results of the scan: at **9600 8E1** the stream is clean readable text. Other combinations only give noise or zeros. I have not verified that parity E is the *only* working setting, only that it works cleanly.

## The stream

Continuous, repainted all the time (about 1 frame every 1 to 2 s). Each frame starts with `ESC[0;0H`, lines end with `ESC[0K`, and `CR LF`. Cleaned frame (one real sample):

```
R_MODE MODE WATER_TMP_AD WATER2_TMP_AD IN_TMP_AD R1_TMP_AD TANK_TMP_AD OUT_TEMP
  13    01     25FE   5D   25FE     5D  237C  63  260D  5D   34F5   79    FF

CMP_REQ W_PUMP OUTPUT INPUT PM_TAP PM_DUTY PM_RPM
  01      01    1C01   0118   04     80      44

DIFF REMO_SET IN_SET SHIFT:OUT_AIR STARTUP 
 FF     26     2600          00      00

OD_LPT OD_HPT WT_LPT WT_HPT HOFF HEATOD
  F1     0F     2D     1E    18    00

C_SET TANK_SET F_SEL H_TIME T_TIME TDELAY STERTMP STERTM
 0A      34     82     06     5F     3C     41      0A

FLAG0 FLAG1 FLAG2 FLAG3  COOL HOT  FREEZE 
 63    84    80    00    00   02    00

ER_CODE O_STATUS O_PIPE O_CUR O_DISC O_VAL COMPHZ HPOWER CPOWER TPOWER
 00 00     92      F8    10     3C    44     23    08EE   0000   0000

2000 0000 0000 0000 1554 5554 5554 5554 5F40 1010 1090 0222 222B E700 9018 01F0
 D5   00   00   00   D5   D5   D5   D5   D5   D5   D5   00   D5   D5   D5   00
```

(There is a stray NUL byte after `HOT` in the header line. The last two lines have no names: 16 words and 16 bytes.)

Parsing: every table is a name line followed by a value line. Values are hex and sit under the names. I assign each value to the name whose centre column is closest. Some names get two values (for example `WATER_TMP_AD` = `25FE 5D`, `ER_CODE` = `00 00`). A frame is accepted only if all 51 fields and both raw rows are present.

## Line settings and encoding

- **Line settings:** 9600 baud, 8 data bits, even parity, 1 stop bit, 5 V TTL. Even parity is confirmed to work cleanly; I have not shown that it is the only working setting. In listen-only mode nothing is sent. During my initial scan I sent HeishaMon's standard read query once per setting.
- **Framing:** a frame starts with `ESC[0;0H` (`1B 5B 30 3B 30 48`) and ends with `ESC[0J` (`1B 5B 30 4A`). Lines are cleared with `ESC[0K` (`1B 5B 30 4B`) and end with `CR LF`.
- **Encoding:** for the fields I could compare, the values are already offset-corrected, unlike the binary protocol (which, for many fields, applies `−128` to temperatures and `−1` to frequencies and set points). Verified against the display: outdoor temperature as a signed byte, compressor frequency in Hz, and the first word of the water outlet, water inlet and tank channels as word / 256 = °C. Sterilization 65 °C and 10 min match HeishaMon's documented example. I have **not** verified this for every field, for example the scaling of `O_CUR` and `PM_*`, the power fields in watts, or word / 256 for `R1_TMP_AD` and `WATER2_TMP_AD`.

## What I could verify against the unit's remote controller display

| Field | Decoding | Checked against display |
|---|---|---|
| `OUT_TEMP` | signed int8, °C | outdoor −2 °C: `0xFE` |
| `WATER_TMP_AD` first word | word / 256 = °C (display rounds down) | water outlet 37: 9617 / 256 = 37.6 |
| `IN_TMP_AD` first word | word / 256 | water inlet 35: 8979 / 256 = 35.1 |
| `TANK_TMP_AD` first word | word / 256 | tank 52: 13557 / 256 = 52.96; and later tank 22: 5739 / 256 = 22.4 (a second, much colder point) |
| `COMPHZ` | Hz, no scaling | about 41 Hz while the stream said 42 |

Not verified against the display:

- the second (byte) value in the `*_TMP_AD` pairs. It looks like the raw ADC reading: it falls as the temperature rises, for example the tank byte was `C2` (194) at 18.3 °C, `BA` (186) at 22.4 °C and `79` (121) at 53.0 °C (roughly 2 counts per °C). For the outlet sensor the word rose in exact steps of 109 per count (9508, 9617, 9726, 9835 for bytes 95, 94, 93, 92). The service manual (PAPAMY1502073CE) has a resistance curve for the tank sensor (about 9.2 kΩ at −10 °C, 3.65 kΩ at 10 °C, 0.85 kΩ at 50 °C, read off the chart by eye). A plain divider, `byte = 255 · R / (R + 0.82 kΩ)`, predicts 193 / 186 / 124 at the three temperatures above, against the observed 194 / 186 / 121. That fits within my reading error, so the byte is probably the raw 8-bit ADC of a sensor-to-ground divider with a pull-up of roughly 0.8 kΩ. I only checked this for the tank sensor;
- `R1_TMP_AD`, `WATER2_TMP_AD` (same scaling gives plausible numbers, but I have no display value to compare with);
- `HPOWER` / `CPOWER` / `TPOWER`: see the next section. I have not yet compared them with the remote's kWh counters or an external meter. One plausibility check: with the booster heater on and the compressor off, `TPOWER` was 6.1 to 6.2 kW, which fits a 6 kW element;
- `ER_CODE` encoding: it is `00 00` when there is no active error. I have not seen a non-zero value yet.

## Likely correspondences with documented HeishaMon topics

Many of these fields are the same quantities HeishaMon already documents for the binary protocol (`MQTT-Topics.md`, `ProtocolByteDecrypt.md`), just under different names. The matches below are by meaning and by whether the values fit. They are **not** proven, except where the table above says "checked against display". Please correct me.

Note that the values in the text stream look **already decoded**: the sterilization temperature appears as 65 (the binary byte is 193, with HeishaMon formula `193−128`), temperatures that can be negative are two's-complement bytes, and so on. So the text looks like a dump of the unit's internal values, which might help with scaling questions about the binary protocol.

| Text field | HeishaMon topic | Evidence | Confidence |
|---|---|---|---|
| `OUT_TEMP` | `Outside_Temp` | checked against display (−2 °C) | high |
| `WATER_TMP_AD` / `IN_TMP_AD` | `Main_Outlet_Temp` / `Main_Inlet_Temp` | checked against display (37 / 35) | high |
| `TANK_TMP_AD` | DHW tank temperature | checked against display (52) | high |
| `TANK_SET` (52) | `DHW_Target_Temp` | tank at 52.96 °C with set point 52 | high |
| `COMPHZ` | `Compressor_Freq` | checked against display (about 41 Hz) | high |
| `STERTMP` (65), `STERTM` (10) | `Sterilization_Temp`, `Sterilization_Max_Time` | `ProtocolByteDecrypt.md` example is exactly `193−128=65` and `11−1=10` | high |
| `HOFF` (24) | `Heating_Off_Outdoor_Temp` | the service manual's factory default for "outdoor temperature to turn OFF heating" is 24 °C (range 5 to 35) | high |
| `C_SET` (10) | cooling water outlet set point | manual: "water outlet temperature during COOL mode", default 10 °C (range 5 to 20); cooling is locked on this unit | medium-high |
| `HEATOD` (0) | outdoor temperature to turn ON the backup heater | manual: default 0 °C (range −15 to 20) | medium |
| `T_TIME` (`0x5F` = 95) | tank heating interval in HEAT+TANK mode | manual: range 5 min to 1 h 35 min, so 95 minutes is the maximum | medium |
| `WT_HPT` (30), `OD_HPT` (15) | Z1 heating curve points | `ProtocolByteDecrypt.md` examples are `158−128=30` and `143−128=15` | medium-high |
| `WT_LPT` (45), `OD_LPT` (−15) | other point of the Z1 heating curve | same group of fields. Together: outdoor −15 °C gives water 45 °C, outdoor +15 °C gives water 30 °C (0.5 K per °C), and `REMO_SET` followed this line at the outdoor temperatures I saw | medium-high |
| `HPOWER`, `CPOWER`, `TPOWER` | `Heat_`, `Cool_`, `DHW_Power_Consumption` (electrical, W) | only `HPOWER` is non-zero while heating; see current below. A G-series manual (WH-MHF09G3E8) lists separate heat-mode and tank-mode "total power consumption (up to 999 days)" under STATUS on the remote and calls it "an estimated value based on AC 230 V" | medium |
| `O_CUR` | `Compressor_Current` (`(X−1)/5` A) | raw 21 gives 4.2 A and `HPOWER` was 2898 W = 3 × 230 V × 4.2 A. Later samples agree within about 5% (`O_CUR` 14 with 1917 W, 13 with 1878 W); `HPOWER` seems to use a finer current value than the 0.2 A steps of `O_CUR`. My own calculation, and it fits the manual's statement below that consumption is an estimate based on 230 V | medium |
| `O_PIPE` | `Outside_Pipe_Temp` | signed int8, °C (the raw byte wraps `FF` to `00` through zero, it is not a count). About −11 °C in normal heating with outdoor −2 °C, plausible for an evaporator; fell to about 0 °C during defrost | medium |
| `O_DISC` | `Discharge_Temp` | °C, 54 to 60 °C, rises with compressor frequency | medium |
| `O_VAL` | unknown; guess: expansion valve position | 31 to 34 in normal heating, about 120 at the start of defrost, 62 to 76 afterwards | low |
| `PM_DUTY` | `Pump_Duty` (`X−1`) | value 128 | medium-low |
| `PM_RPM` | water pump speed feedback (probably; unit unknown, 67-69 in normal operation) | Constant 67-69 at both 35 Hz and 67 Hz compressor frequency and through the defrost, so it does not follow the compressor. Jumped 68 to 82 at the same second `PM_DUTY` went 128 to 200 (and back with it). The service manual says the outdoor fan stops during defrost, which `PM_RPM` did not, so an outdoor-fan reading is unlikely. Not confirmed by ear or by measuring flow | low-medium |
| `REMO_SET` (38), `IN_SET` (`0x2600` = 38.0 as word / 256) | heating water target temperature (probably outlet / flow) | follows the heating curve above; 55 during a tank cycle (`TANK_SET` 52 + 3); outlet is 38 to 39 °C. Whether `IN_SET` means flow or inlet is not settled | medium-low |
| `INPUT` bits 8-9 (`0x0300`) | unknown; looks like fast-toggling signals sampled too slowly (aliasing) | `INPUT` is `0x0018` plus these two bits, which cycle through all four combinations (`0x018`, `0x118`, `0x218`, `0x318`), each about 25 % of the time. The stream gives about one frame every 2 s, so a frequency cannot be measured. Over 83 samples in 25 s the 2-bit value changed 11 times without a fixed order; in a 10 s HA log there are short stretches with a clean cycle (period 30 s, and 40 s during `PM_DUTY` = 200), but the period also changed at constant `PM_DUTY`, so I do not read anything into it | low (unexplained) |
| `OUTPUT` bit `0x0200` | DHW (tank) mode active, probably the 3-way valve | `1C01` to `1E01` exactly when `TPOWER` became non-zero (and `REMO_SET`/`IN_SET` went 38 to 55), back to `1C01` when `TPOWER` went to 0. One full tank cycle only | medium |
| `OUTPUT` bits `0x0100` + `0x0080` | DHW booster heater (probably relays) | appeared together (`1E01` to `1F81`) at the moment the compressor stopped and the heater took over, and disappeared at the end of the cycle. Only seen once | medium |
| `TPOWER` | electrical power in DHW mode, **including the booster heater** | 4.8 to 5.8 kW with the compressor at 69 to 71 Hz, then 3.0 kW at 35 Hz, then 6.1 to 6.2 kW with 0 Hz and `O_CUR` 2 (heater only). The compressor part follows `138 × O_CUR` within 1 to 3 % | medium-high |
| `CMP_REQ` | compressor request | `01` to `00` when the compressor stopped (0 Hz). `O_STATUS` `92` to `02` and `FLAG0` `63` to `23` 0 to 2 s later, and they stay there while it is off | medium |
| `FLAG3` | bit 7 (`0x80`): DHW mode running. bit 0: probably "DHW below target" | `00` to `01` when the tank had cooled down to about 20 °C (event not captured, only seen after a reboot), `01` to `81` at the start of the cycle, `81` to `00` at the end, with the tank at 52.4 °C and target 52 | low-medium |
| `FLAG3` bit 1 (`0x02`) | defrost running | set 18:34:05, cleared 18:42:55 (about 8.8 min) while I watched a defrost. `HOT` 02 to 05 to 04 to 02, `O_STATUS` 92 to B2 to F2 to 92, `PM_DUTY` 80 to C8 to 80. Water outlet dropped from 37.9 to 27.7 °C, compressor ran 29-41 Hz, then recovered to 65 Hz. An earlier, unconfirmed event with the same signature was seen around 15:36 | medium (one confirmed event) |
| `FLAG3` bit 5 (`0x20`) | compressor off / restart wait state (probably an anti-short-cycle or thermostat-off hold) | Set 23:03:27 on 29.11.2026, 40 s after the compressor went to 0 Hz in normal heating (23:02:47; `FLAG0` `63` to `23` and `O_STATUS` `92` to `02` at the same time). Cleared 23:18:37, 10 s before the compressor restarted (23:18:47, `O_STATUS` `02` to `92`, 17 Hz). So it was set for 15 min 10 s, with the compressor off for exactly 16 min. Not a defrost (bit 1 stayed 0). The compressor had run at 19-24 Hz with the outlet about 2 K above `REMO_SET` before stopping; `O_VAL` was 120 while off. One cycle only, so I do not know whether the 16 min is fixed or depends on conditions | low-medium |
| `FLAG2` bit 7 (`0x80`) | flickers between `00` and `80` while the compressor frequency is being changed, `80` when stable | seen 3 times, all during frequency reductions (71 to 49 to 35 Hz). 16 changes in total. Polarity not certain | low |
| `R_MODE` bit 1 (`0x02`) | HEAT button on | `11` to `03` when I switched HEAT on with TANK on and HEATER off (19:30:10). At the same instant `W_PUMP` 0 to 1, `OUTPUT` `0800` to `1C01`, `PM_TAP` 0 to 4, `PM_DUTY` 0 to `80`; with HEAT off the pump stood still | high |
| `R_MODE` bit 4 (`0x10`) | TANK button on | `03` to `13` when I switched TANK on (19:30:53), and `11` to `03` when it was off. The button press alone changed nothing else; `OUTPUT` bit `0x0200` only comes when the unit starts a tank cycle | high |
| `R_MODE` bit 0 (`0x01`) | unit on | set in every state I saw (`11`, `03`, `13`, `93`) | medium |
| `R_MODE` bit 7 (`0x80`) | booster heater request (HEATER button on the remote) | `13` to `93` when I pressed HEATER on the remote and back to `13` when I switched it off, repeated several times (19:31:11 on, 19:31:54 off). No other field changed with the button alone | high |
| `ER_CODE` | `Error` | HeishaMon prints `H%02X` / `F%02X` from type (`A1` = H, `B1` = F) and number (byte − 17). `00 00` while there is no error. Unknown if the text shows it decoded | unknown |

Not found in the HeishaMon documentation, names only: `MODE`, `PM_TAP`, `DIFF`, `SHIFT:OUT_AIR`, `STARTUP`, `F_SEL`, `H_TIME`, `TDELAY`, `FLAG0..2`, `COOL`, `HOT`, `FREEZE`, `O_STATUS`, `R1_TMP_AD`, `WATER2_TMP_AD` and the two raw rows. `INPUT` cycles through four values (`0x018`, `0x118`, `0x218`, `0x318`; see the table) and `OUTPUT` is `0x1C01` apart from the tank and booster bits above, so they look like bit fields.

## Correspondence with the F-series remote-bus register map

I also read the source of `slqa/aquarea_esphome` (`components/aquarea/aquarea.hpp`). It talks to F-series units on the remote controller bus with 4-byte packets: `0x55` (from the pump) or `0xAA` (from the remote/ESP), register number, value, checksum (sum of the first three bytes, `& 0xFF`). Its register names and order line up with the groups on this text screen, which suggests the screen is a dump of the same internal register memory. This is my comparison of names, order and bit meanings, not something I have measured on the bus.

| Text field | slqa register | Comment |
|---|---|---|
| `R_MODE` | 27 `Mode` | Bits 1 on, 2 heat, 4 cool, 16 tank, 32 auto, 64 quiet, 128 heater. Bits 0, 1, 4 and 7 match what I found by pressing the buttons (see table above). I did not test bits 2, 5, 6 |
| `OD_LPT`, `OD_HPT`, `WT_LPT`, `WT_HPT` | 130 to 133 | heating curve, same order |
| `HOFF`, `HEATOD` | 134, 135 | `HeatOffOutsideTemp`, `HeaterOnOutsideTemp` |
| `C_SET`, `TANK_SET`, `SHIFT` | 136, 137, 138 | same order |
| `H_TIME`, `T_TIME`, `TDELAY`, `STERTMP`, `STERTM` | 193 to 197 | only commented in the source (heat interval, tank interval, booster delay, sterilization temp and time), same order as here |
| `HPOWER`, `CPOWER`, `TPOWER` | 29 to 34 | 16-bit, low byte then high byte |
| `OUT_TEMP`, water out, water in, tank, `COMPHZ` | 18, 19, 21, 22, 23 | signed byte; the first word / 256 here is the same value with a fraction |
| `ER_CODE` | 20 and 24 | error and last error (two values, as here) |
| `PM_DUTY` | 35 `PumpStage` | value / 16 is the pump stage in their code: 128 would be stage 8, 200 stage 12.5 |

Differences and open points:

- In their code defrost is register 17 bit `0x40` and the booster bit is `0x02` (the source comment is itself unsure). Here defrost is `FLAG3` bit 1 (`0x02`). Either the G layout differs or `FLAG3` is not register 17.
- `PM_RPM`, `O_VAL`, `O_PIPE`, `O_DISC`, `O_CUR`, `OUTPUT`, `INPUT` and the `FLAG` bytes have no counterpart in that source.
- Their writes (`0xAA reg value`) go to the remote controller bus, not CN-NMODE. I have not looked at that bus on my unit, and I do not know whether G uses the same bus protocol.

## What I do **not** know

- Whether the binary protocol exists on this generation, and on which connector (CN-CNT?). I have not tried it.
- Whether this text output is a debug/service console that exists on other generations too.
- Whether anything can be written or controlled through this port. I have not tried and have no reason to think so.

## Questions

1. Does the G generation use the same remote-bus register protocol as `slqa/aquarea_esphome` (F series)? In particular, is defrost really register 17 there, while on this screen it is `FLAG3` bit 1? #229 reports the same kind of stream on an F series. Has anyone decoded the fields, or can say whether the format is the same across F and G? Is there any documentation of the "2 bytes ASCII coded address" request mentioned there?
2. On H and J series CN-NMODE and CN-CNT are reportedly the same serial lines. Is that also true on F and G series, so that the text stream is all there is on that UART?
3. Does the G generation speak the binary protocol on any connector?
4. If you know any field names above (`O_STATUS`, `FLAG0..3`, `OUTPUT`, `INPUT`, `ER_CODE`), please share the meaning.

The raw capture and the parser are in this folder (`captures/`, `aquarea_scan/`).
