# MQTT Topics for HeishaMon

`TOP...` IDs identify the normal decoded heat pump values; `XTOP...` and `OPT...` identify values from the extra data block and optional PCB. Not every MQTT topic needs such an ID: device status and event topics such as `LWT`, `log`, `stats`, `rules/state`, and `rules/executed` are documented separately without a TOP number, and so are the GPIO and relay states (`gpio/...`).

## Availability Topic:

ID | Topic | Response
--- | --- | ---
|| LWT | Online/Offline (automatically returns to Offline if connection with the HeishaMon lost)

## Rules Engine Status:

Topic | Response/Description
--- | ---
rules/state | Read-only, retained: `1` if at least one rule block is loaded, `0` if no rule blocks are loaded (both ESP8266 and ESP32).

The full topic is `<base>/rules/state`, for example `panasonic_heat_pump/rules/state`. It is published on MQTT connection/reconnection, when the state changes, and at the configured full-data resend interval (`updateAllTime`). Failed publications are retried. There is no command to set this topic; publishing to it does not enable or disable rules.

This reports loaded rules, not whether a rule is executing at that instant. `0` can mean that no ruleset exists, parsing failed, rules were deinitialized, or loading was skipped after a crash reboot. It does not distinguish these causes. The existing `<base>/stats` JSON field `"rules active"` provides the number of loaded rule blocks. Check `<base>/LWT` for device availability; a retained rules state can outlive a disconnected device.

## Rule Execution Events:

`<base>/rules/executed` (for example `panasonic_heat_pump/rules/executed`) publishes a read-only JSON event after a rule execution returns, when **Publish rule executions to MQTT** is enabled in the settings (off by default, because every rule run adds a publish). It is **not retained**.

```json
{"rule":"timer=1","rule_id":2,"result":0,"uptime_ms":123456,"nested":false,"duration_us":245}
```

- `rule`: block name, such as `System#Boot`, `timer=1`, `@Outside_Temp`, or a custom helper name.
- `rule_id`: the engine's numeric block ID; it may change when the ruleset is edited.
- `result`: interpreter return code (`0` = successful return, nonzero = error). Success does not imply that a command was emitted or acknowledged by the heat pump.
- `uptime_ms`: device uptime at publication, in milliseconds (wraps after approximately 49.7 days).
- `nested`: `true` for a successfully completed helper block invoked by another rule. Each completed helper produces its own event before the outer block's event.
- `duration_us`: elapsed microseconds for an outer Boot, timer, or topic/event invocation, including its helper calls. Omitted for nested helper events. Nested event publication time is included in the outer duration.

Ruleset validation does not publish execution events. A returned error is reported for the outer invocation; a helper that fails before returning successfully has no separate completion event. A crash cannot produce a completion event. Events use MQTT QoS 0, are sent only while connected, and are neither queued nor replayed after reconnecting. Boot events may therefore be absent if MQTT is not connected yet. Every execution can produce traffic, including frequent timer/topic handlers and their helper calls.

## Log Topic:

ID | Topic | Response
--- | --- | ---
LOG1 | log | response from headpump (level switchable)

## Sensor Topics:

ID | Topic | Response/Description
:--- | --- | ---
TOP0 | main/Heatpump_State | Heatpump state (0=off, 1=on)
TOP1 | main/Pump_Flow | Pump flow (l/min)
TOP2 | main/Force_DHW_State | DHW status (0=off, 1=on)
TOP3 | main/Quiet_Mode_Schedule | Quiet mode schedule (0=inactive, 1=active)
TOP4 | main/Operating_Mode_State | Operating mode (0=Heat only, 1=Cool only, 2=Auto(Heat), 3=DHW only, 4=Heat+DHW, 5=Cool+DHW, 6=Auto(Heat)+DHW, 7=Auto(Cool), 8=Auto(Cool)+DHW)
TOP5 | main/Main_Inlet_Temp | Main inlet water temperature (°C)
TOP6 | main/Main_Outlet_Temp | Main outlet water temperature (°C)
TOP7 | main/Main_Target_Temp | Main outlet water target temperature (°C)
TOP8 | main/Compressor_Freq | Compressor frequency (Hz)
TOP9 | main/DHW_Target_Temp | DHW target temperature (°C)
TOP10 | main/DHW_Temp | Actual DHW temperature (°C)
TOP11 | main/Operations_Hours | Heatpump operating time (Hours)
TOP12 | main/Operations_Counter | Heatpump starts (counter)
TOP13 | main/Main_Schedule_State | Main thermostat schedule state (0=inactive, 1=active)
TOP14 | main/Outside_Temp | Outside ambient temperature (°C)
TOP15 | main/Heat_Power_Production | Thermal heat power production (Watt) — invalid on heatpumps with extra data block support, see XTOP3
TOP16 | main/Heat_Power_Consumption | Elektrical heat power consumption at heat mode (Watt) — invalid on heatpumps with extra data block support, see XTOP0
TOP17 | main/Powerful_Mode_Time | Powerful state in minutes (0, 1, 2 or 3 x 30min)
TOP18 | main/Quiet_Mode_Level | Quiet mode level (0=off, 1=less power, 2=even less power, 3=least power)
TOP19 | main/Holiday_Mode_State | Holiday mode (0=off, 1=scheduled, 2=active)
TOP20 | main/ThreeWay_Valve_State | 3-way valve mode (0=Room, 1=DHW)
TOP21 | main/Outside_Pipe_Temp | Outside pipe temperature (°C)
TOP22 | main/DHW_Heat_Delta | DHW heating delta (-12 to -2) (K)
TOP23 | main/Heat_Delta | Heat delta (K)
TOP24 | main/Cool_Delta | Cool delta (K)
TOP25 | main/DHW_Holiday_Shift_Temp | DHW Holiday shift temperature  (-15 to +15)
TOP26 | main/Defrosting_State | Defrost state (0=off, 1=on)
TOP27 | main/Z1_Heat_Request_Temp | Zone 1 Heat Requested shift temp (-5 to 5) or direct heat temp (20 to max)
TOP28 | main/Z1_Cool_Request_Temp | Zone 1 Cool Requested shift temp (-5 to 5) or direct cool temp (5 to 20)
TOP29 | main/Z1_Heat_Curve_Target_High_Temp | Target temperature at lowest point on the heating curve (°C)
TOP30 | main/Z1_Heat_Curve_Target_Low_Temp | Target temperature at highest point on the heating curve (°C)
TOP31 | main/Z1_Heat_Curve_Outside_High_Temp | Lowest outside temperature on the heating curve (°C)
TOP32 | main/Z1_Heat_Curve_Outside_Low_Temp | Highest outside temperature on the heating curve (°C)
TOP33 | main/Room_Thermostat_Temp | Remote control thermostat temp (°C)
TOP34 | main/Z2_Heat_Request_Temp | Zone 2 Heat Requested shift temp (-5 to 5) or direct heat temp (20 to max)
TOP35 | main/Z2_Cool_Request_Temp | Zone 2 Cool Requested shift temp (-5 to 5) or direct cool temp (5 to 20)
TOP36 | main/Z1_Water_Temp | Zone 1 Water outlet temperature (°C)
TOP37 | main/Z2_Water_Temp | Zone 2 Water outlet temperature (°C)
TOP38 | main/Cool_Power_Production | Thermal cooling power production (Watt) — invalid on heatpumps with extra data block support, see XTOP4
TOP39 | main/Cool_Power_Consumption | Elektrical cooling power consumption (Watt) — invalid on heatpumps with extra data block support, see XTOP1
TOP40 | main/DHW_Power_Production | Thermal DHW power production (Watt) — invalid on heatpumps with extra data block support, see XTOP5
TOP41 | main/DHW_Power_Consumption | Elektrical DHW power consumption (Watt) — invalid on heatpumps with extra data block support, see XTOP2
TOP42 | main/Z1_Water_Target_Temp | Zone 1 water target temperature (°C)
TOP43 | main/Z2_Water_Target_Temp | Zone 2 water target temperature (°C)
TOP44 | main/Error | Last active Error from Heat Pump
TOP45 | main/Room_Holiday_Shift_Temp | Room heating Holiday shift temperature (-15 to 15)
TOP46 | main/Buffer_Temp | Actual Buffer temperature (°C)
TOP47 | main/Solar_Temp | Actual Solar temperature (°C)
TOP48 | main/Pool_Temp | Actual Pool temperature (°C)
TOP49 | main/Main_Hex_Outlet_Temp | Outlet 2, after heat exchanger water temperature (°C)
TOP50 | main/Discharge_Temp | Discharge Temperature (°C)
TOP51 | main/Inside_Pipe_Temp | Inside pipe temperature (°C)
TOP52 | main/Defrost_Temp | Defrost temperature (°C)
TOP53 | main/Eva_Outlet_Temp | Eva Outlet temperature (°C)
TOP54 | main/Bypass_Outlet_Temp | Bypass Outlet temperature (°C)
TOP55 | main/Ipm_Temp | Ipm temperature (°C)
TOP56 | main/Z1_Temp | Zone1: Actual Temperature (°C) 
TOP57 | main/Z2_Temp | Zone2: Actual Temperature (°C) 
TOP58 | main/DHW_Heater_State | When enabled, backup/booster heater can be used for DHW heating (0=disabled, 1=enabled)
TOP59 | main/Room_Heater_State | When enabled, backup heater can be used for room heating (0=disabled, 1=enabled)
TOP60 | main/Internal_Heater_State | Internal backup heater state (0=inactive, 1=active)
TOP61 | main/External_Heater_State | External backup/booster heater state (0=inactive, 1=active)
TOP62 | main/Fan1_Motor_Speed | Fan 1 Motor rotation speed (R/Min)
TOP63 | main/Fan2_Motor_Speed | Fan 2 Motor rotation speed (R/Min)
TOP64 | main/High_Pressure | High Pressure (Kgf/Cm2)
TOP65 | main/Pump_Speed | Pump Rotation Speed (R/Min)
TOP66 | main/Low_Pressure | Low Pressure (Kgf/Cm2)
TOP67 | main/Compressor_Current | Compressor/Outdoor unit Current (Ampere)
TOP68 | main/Force_Heater_State | Force heater status (0=inactive, 1=active)
TOP69 | main/Sterilization_State | Sterilisation State (0=inactive, 1=active)
TOP70 | main/Sterilization_Temp | Sterilisation Temperature (°C)
TOP71 | main/Sterilization_Max_Time | Sterilisation maximum time (minutes)
TOP72 | main/Z1_Cool_Curve_Target_High_Temp | Target temperature at highest point on the cooling curve (°C)
TOP73 | main/Z1_Cool_Curve_Target_Low_Temp | Target temperature at lowest point on the cooling curve (°C)
TOP74 | main/Z1_Cool_Curve_Outside_High_Temp | Highest outside temperature on the cooling curve (°C)
TOP75 | main/Z1_Cool_Curve_Outside_Low_Temp | Lowest outside temperature on the cooling curve (°C)
TOP76 | main/Heating_Mode | Compensation / Direct mode for heat (0 = compensation curve, 1 = direct)
TOP77 | main/Heating_Off_Outdoor_Temp | Above this outdoor temperature all heating is turned off(5 to 35 °C)
TOP78 | main/Heater_On_Outdoor_Temp | Below this temperature the backup heater is allowed to be used by heatpump heating logic(-15 to 20 °C)
TOP79 | main/Heat_To_Cool_Temp | Outdoor temperature to switch from heat to cool mode when in auto setting(°C)
TOP80 | main/Cool_To_Heat_Temp | Outdoor temperature to switch from cool to heat mode when in auto setting (°C)
TOP81 | main/Cooling_Mode | Compensation / Direct mode for cool (0 = compensation curve, 1 = direct)
TOP82 | main/Z2_Heat_Curve_Target_High_Temp | Target temperature at lowest point on the heating curve (°C)
TOP83 | main/Z2_Heat_Curve_Target_Low_Temp | Target temperature at highest point on the heating curve (°C)
TOP84 | main/Z2_Heat_Curve_Outside_High_Temp | Lowest outside temperature on the heating curve (°C)
TOP85 | main/Z2_Heat_Curve_Outside_Low_Temp | Highest outside temperature on the heating curve (°C)
TOP86 | main/Z2_Cool_Curve_Target_High_Temp | Target temperature at highest point on the cooling curve (°C)
TOP87 | main/Z2_Cool_Curve_Target_Low_Temp | Target temperature at lowest point on the cooling curve (°C)
TOP88 | main/Z2_Cool_Curve_Outside_High_Temp | Highest outside temperature on the cooling curve (°C)
TOP89 | main/Z2_Cool_Curve_Outside_Low_Temp | Lowest outside temperature on the cooling curve (°C)
TOP90 | main/Room_Heater_Operations_Hours | Electric heater operating time for Room (Hour)
TOP91 | main/DHW_Heater_Operations_Hours | Electric heater operating time for DHW (Hour)
TOP92 | main/Heat_Pump_Model | Heat pump model, all values in HeatPumpType.md
TOP93 | main/Pump_Duty | Pump duty
TOP94 | main/Zones_State | Zones state (0 = zone1 active, 1 = zone2 active, 2 = zone1 and zone2 active)
TOP95 | main/Max_Pump_Duty | Max pump duty configured
TOP96 | main/Heater_Delay_Time | Heater delay time (J-series only)
TOP97 | main/Heater_Start_Delta | Heater start delta (J-series only)
TOP98 | main/Heater_Stop_Delta | Heater stop delta (J-series only)
TOP99 | main/Buffer_Installed | Buffer tank installed
TOP100 | main/DHW_Installed | DHW tank installed
TOP101 | main/Solar_Mode | Solar mode (disabled, to buffer, to DHW)
TOP102 | main/Solar_On_Delta | Solar heating delta on
TOP103 | main/Solar_Off_Delta | solar heating delta off
TOP104 | main/Solar_Frost_Protection | Solar frost protection temp
TOP105 | main/Solar_High_Limit | Solar max temp limit
TOP106 | main/Pump_Flowrate_Mode | Settings for pump flow rate (0=DeltaT, 1=Maximum flow, J-series only)
TOP107 | main/Liquid_Type | Type of liquid in settings (Water / Glycol)
TOP108 | main/Alt_External_Sensor | If external outdoor sensor is selected
TOP109 | main/Anti_Freeze_Mode | Is anti freeze mode enabled or disabled
TOP110 | main/Optional_PCB | If the optional PCB is enabled (if installed)
TOP111 | main/Z1_Sensor_Settings | Setting of the sensor for zone 1 (0=water, 1=ext thermostat, 2=int. thermostat, 3=thermistor)
TOP112 | main/Z2_Sensor_Settings | Setting of the sensor for zone 2 (0=water, 1=ext thermostat, 2=int. thermostat, 3=thermistor)
TOP113 | main/Buffer_Tank_Delta | Delta of buffer tank setting in Kelvin
TOP114 | main/External_Pad_Heater | If the external pad heater is enabled (if installed)
TOP115 | main/Water_Pressure | Water Pressure in bar (K/L series)
TOP116 | main/Second_Inlet_Temp | Water Inlet 2 Temperature(K/L series)
TOP117 | main/Economizer_Outlet_Temp | Economizer Outlet Temperature (K/L series)
TOP118 | main/Second_Room_Thermostat_Temp | Remote control 2 thermostat temp (°C)
TOP119 | main/External_Control | Is the external control switch enabled
TOP120 | main/External_Heat_Cool_Control | Is the heat/cool control switch enabled (optional pcb setting)
TOP121 | main/External_Error_Signal | Is the external error signal enabled
TOP122 | main/External_Compressor_Control | Is the external compressor control enabled (optional pcb setting)
TOP123 | main/Z2_Pump_State | Zone 2 Pump State
TOP124 | main/Z1_Pump_State | Zone 1 Pump State
TOP125 | main/TwoWay_Valve_State | 2-Way Valve State
TOP126 | main/ThreeWay_Valve_State2 | 3-Way Valve State (2nd definition)
TOP127 | main/Z1_Valve_PID | PID Value for Zone 1 mixing valve
TOP128 | main/Z2_Valve_PID | PID Value for Zone 2 mixing valve
TOP129 | main/Bivalent_Control | Bivalent control (0=disable, 1=enable)
TOP130 | main/Bivalent_Mode	 | Bivalent mode (0=Alternative, 1=Parallel, 2=Advanced Parallel)
TOP131 | main/Bivalent_Start_Temp		 | Bivalent start temperature
TOP132 | main/Bivalent_Advanced_Heat	 | Bivalent adv. par. heat control (disable/enable)
TOP133 | main/Bivalent_Advanced_DHW	 	 | Bivalent adv. par. DHW control (disable/enable)
TOP134 | main/Bivalent_Advanced_Start_Temp	 | Bivalent adv. par. heat start temp
TOP135 | main/Bivalent_Advanced_Stop_Temp	 | Bivalent adv. par. heat stop temp
TOP136 | main/Bivalent_Advanced_Start_Delay	 | Bivalent adv. par. heat start delay
TOP137 | main/Bivalent_Advanced_Stop_Delay	 | Bivalent adv. par. heat stop delay
TOP138 | main/Bivalent_Advanced_DHW_Delay	 | Bivalent adv. par. DHW delay
TOP139 | main/Heating_Control | Heating Control
TOP140 | main/Smart_DHW | Smart DHW
TOP141 | main/Quiet_Mode_Priority | Quiet Mode Priority (0=sound, 1=capacity)
TOP142 | main/Expansion_Valve | Expansion Valve (Steps)
TOP143 | main/DHW_Sensor_Selection | DHW tank sensor selection (0=Top, 1=Center) (K/L series All-In-One only)
TOP144 | main/Dry_Concrete_State | Concrete drying (0=off, 1=on)
TOP145 | main/DHW_Capacity_Mode | DHW capacity (0=Standard, 1=Variable; J series)
TOP146 | main/Zone_Configuration | Zone configuration (decimal raw code: 21=one zone, Z1 room; 25=one zone, Z1 pool; 22=two zones, Z2 room; 38=two zones, Z2 pool)
TOP147 | main/Internal_Heater_Capacity | Configured internal heater capacity (3/6/9 kW; -1=unavailable)
TOP148 | main/DHW_Heater_Type | DHW heater type (0=internal, 1=external)
TOP149 | main/SG_Ready_Control | SG Ready control (0=disabled, 1=enabled, capacity, 2=enabled, power consumption)
TOP150 | main/Demand_Control | Demand control (0=disabled, 1=enabled)
TOP151 | main/DHW_Defrost | DHW defrost option (0=no, 1=yes; K/L series)
TOP152 | main/Dry_Concrete_Target_Temp | Current stage target temperature for concrete drying (°C)
TOP153 | main/Pool_Delta | Pool temperature delta (K)
TOP154 | main/SG_Ready_1_Heat_Capacity | SG Ready setting 1 heating capacity (%)
TOP155 | main/SG_Ready_1_DHW_Capacity | SG Ready setting 1 DHW capacity (%)
TOP156 | main/SG_Ready_2_Heat_Capacity | SG Ready setting 2 heating capacity (%)
TOP157 | main/SG_Ready_2_DHW_Capacity | SG Ready setting 2 DHW capacity (%)
TOP158 | main/Room_Operation_Max_Time | Maximum room operation time during alternating room/DHW operation (minutes)
TOP159 | main/DHW_Heatup_Max_Time | Maximum DHW heat-up time (minutes)
TOP160 | main/Quiet_Mode_Actual_State | Actual quiet mode state (0=off, 1=on)
TOP161 | main/Powerful_Mode_Actual_State | Actual powerful mode state (0=off, 1=on)
TOP162 | main/Heat_Cool_Switch_State | Actual heat/cool switch state (0=heat, 1=cool)
TOP163 | main/External_Switch_State | Actual external switch state (0=closed, 1=open)
TOP164 | main/Bivalent_Boiler_Contact_State | Actual bivalent boiler contact state (0=off, 1=on)
TOP165 | main/Z2_Active | Actual zone 2 activity (0=inactive, 1=active)
TOP166 | main/Z1_Active | Actual zone 1 activity (0=inactive, 1=active)
TOP167 | main/Backup_Heater_Enable | Backup heater custom-menu setting (0=inactive, 1=active)
TOP168 | main/Cooling_Enable | Cooling custom-menu setting (0=inactive, 1=active)
TOP169 | main/Heat_Request_Temp_With_Buffer | Heating water shift/direct target including buffer delta (°C)
TOP170 | main/Static_Pressure | Static pressure option (0=disabled, 1=enabled; installer menu item "Static pressure", byte 31 bits 5-4)
TOP171 | main/Heating_On_Outdoor_Temp | Outdoor temperature for heating ON (°C; installer menu, byte 108)
TOP172 | main/Heating_On_Delay | Heating ON delay time (minutes, multiples of 30; byte 109)
TOP173 | main/DHW_Booster_Delay | Switch-on delay of the external DHW booster heater (minutes; byte 60, only meaningful with DHW tank and external heater)
TOP174 | main/Efficiency_Stage1_Time | Heating control "efficiency" stage 1 duration (minutes, multiples of 5; byte 33 low nibble)
TOP175 | main/Efficiency_Stage2_Time | Heating control "efficiency" stage 2 duration (minutes, multiples of 5; byte 33 high nibble)
TOP176 | main/Efficiency_Stage3_Time | Heating control "efficiency" stage 3 duration (minutes, multiples of 5; byte 34 low nibble)
TOP177 | main/Sensor_Offset_Remote_Th1 | Sensor calibration offset Th1 (remote), K in steps of 0.5 (byte 35 high nibble)
TOP178 | main/Sensor_Offset_Outdoor | Sensor calibration offset outdoor sensor, K in steps of 0.5 (byte 35 low nibble)
TOP179 | main/Anti_Stick_Mode | Anti-stick mode, actuator exercise (0=disabled, 1=enabled; byte 34 bits 7-6)
TOP180 | main/Bivalent_Operating_Mode | Bivalent operating mode, cloud field "operating mode" (0=auto, 1=SG ready, 2=intelligent; byte 27 bits 5-4). Not the switching behaviour of TOP130
TOP181 | main/Bivalent_External_Pump | Bivalent external pump, cloud field "external pump" (0=off, 1=on; byte 27 bits 7-6)
TOP182 | main/Extra_Pump_Use | Extra pump use (0=not used, 1=heating, 2=DHW; byte 31 bits 1-0, derived from the observed values 0x55, 0x5A, 0x5B and 0x57)
TOP183 | main/Extra_Pump_Mode | Extra pump mode (0=comfort, 1=efficiency; byte 31 bits 3-2, derived like TOP182). Only meaningful when TOP182 is 2 (DHW); 0 is also reported while the pump is not used
TOP184 | main/SG_Ready_1_DHW_Power | SG ready power consumption setting 1, DHW (kW, 0.1 steps; byte 51)
TOP185 | main/SG_Ready_1_Heat_Power | SG ready power consumption setting 1, heating (kW; byte 52)
TOP186 | main/SG_Ready_1_Cool_Power | SG ready power consumption setting 1, cooling (kW; byte 53)
TOP187 | main/SG_Ready_2_DHW_Power | SG ready power consumption setting 2, DHW (kW; byte 54)
TOP188 | main/SG_Ready_2_Heat_Power | SG ready power consumption setting 2, heating (kW; byte 55)
TOP189 | main/SG_Ready_2_Cool_Power | SG ready power consumption setting 2, cooling (kW; byte 56, label by elimination)
TOP190 | main/SG_Ready_Stop_Power | SG ready consumption limit while the heat pump is stopped (kW; byte 57)
TOP191 | main/SG_Ready_1_Cool_Capacity | SG ready capacity setting 1, cooling offset (°C; byte 102)
TOP192 | main/SG_Ready_2_Cool_Capacity | SG ready capacity setting 2, cooling offset (°C; byte 103)
TOP193 | main/Sensor_Offset_Return | Sensor calibration offset return sensor, K in steps of 0.5 (byte 36 high nibble)
TOP194 | main/Defrost_Signal | Defrost signal, installer menu System setup (0=no, 1=yes; byte 28 bits 7-6)
TOP195 | main/Sensor_Offset_DHW_Tank | Sensor calibration offset DHW tank sensor, K in steps of 0.5 (byte 36 low nibble)
TOP196 | main/Sensor_Offset_Flow | Sensor calibration offset flow sensor, K in steps of 0.5 (byte 37 low nibble)
TOP197 | main/Heat_Pump_Capacity | Rated heating capacity of the unit (kW)
TOP198 | main/Heat_Pump_Type | Model type (0=Standard, 1=T-CAP)

The relay states are published on change and after each MQTT (re)connect. Commands go to `gpio/relay/one` and `gpio/relay/two` (without `/state`). The extra GPIOs use the same layout: commands to `gpio/extra/N`, states (retained) on `gpio/extra/N/state`. After a reboot the outputs are restored once from their retained `/state` topics; see the README section *GPIO states and restore at boot*.

The topics above are relative to the configured MQTT base topic. New topics TOP144-TOP198 use the documented normal data block (0x10); availability depends on the heat pump model and configuration. TOP170–TOP196 were tested on M series only; may work on other series, not tested there. On a model that does not provide one of their bytes (the byte reads 0), the topic shows a value outside the range of the setting (for example -128 °C, -0.1 kW, -5 minutes or -4.0 K), like the existing topics. Two-bit status fields use -1 for an unset encoding (00). Z1_Active and Z2_Active are individual activity bits, distinct from Zones_State. Quiet/Powerful actual states are distinct from the configured level/time topics.




All Topics related with state can have also value -1 - unknown - but only in abnormal situations.

### Topic groups

The main topics are split into groups. In Settings, under *Topic groups*, every group except the basic one can be switched off. A switched off topic is not published to MQTT, not sent over the websocket and left out of `/json`, but it is still decoded: rules (`@Name`), Modbus and `/json?topic=` keep working. The installer settings group is off by default. Values that were published before a group was switched off stay retained on the broker until you remove them.

| Group | Settings key | Default | Topics |
|---|---|---|---|
| Basic (always on) | - | on | TOP0-20, 26, 38-41, 44, 92, 160-161, 197-198 |
| Heating & cooling | `topics_heatcool` | on | TOP22-24, 27-33, 36, 42, 45, 56, 72-77, 79-81, 94, 124, 127, 166, 169 |
| Zone 2 | `topics_zone2` | on | TOP34-35, 37, 43, 57, 82-89, 118, 123, 128, 165 |
| DHW & heaters | `topics_dhw_heaters` | on | TOP25, 58-61, 68-71, 78, 90-91, 96-98, 140, 151, 158-159 |
| Diagnostics | `topics_diagnostics` | on | TOP21, 49-55, 62-67, 93, 115-117, 125-126, 142 |
| Buffer, solar & pool | `topics_buffer_solar_pool` | on | TOP46-48, 101-105, 113-114, 144, 152-153 |
| Bivalent | `topics_bivalent` | on | TOP129-138, 164, 180-181 |
| External control & SG ready | `topics_external_sgready` | on | TOP110, 119-122, 149-150, 154-157, 162-163, 184-192 |
| Installer settings | `topics_installer` | off | TOP95, 99-100, 106-109, 111-112, 139, 141, 143, 145-148, 167-168, 170-179, 182-183, 193-196 |

### Settings that depend on other settings

HeishaMon does not check settings against each other: a command is sent as it is, also when the setting it belongs to is switched off. The heat pump itself accepts such values (tested on M series only; may work on other series, not tested there). The remote controller and the Aquarea Service Cloud hide or grey out these fields. An integration that wants to behave like them can use the tables below.

Sources: service manual of WH-SDC0316M9E8 / WH-WXG09ME8 ("SM" and page), the operating manual of the M series ("BA" and page), and the Aquarea Service Cloud on the M-series test unit ("Cloud": greyed out while the parent was off). Evidence for the Cloud and the test unit: [AquareaParity.md](AquareaParity.md), sections 3.4 and 3.5. Other series may differ.

Settings that are only shown or adjustable when another setting has a given value:

| Parent (topic = value) | Child settings (topic) | Commands | Source |
|---|---|---|---|
| Optional PCB connectivity (TOP110 = 1) | Zone setting incl. pool (TOP146), solar (TOP101), external error signal (TOP121), demand control (TOP150), SG ready (TOP149), external compressor switch (TOP122), heat/cool switch (TOP120), bivalent operating mode SG ready (TOP180 = 1) | SetZoneType, SetSolarMode, SetExternalError, SetDemandControlEnable, SetSGReadyMode, SetExternalCompressorControl, SetExternalHeatCoolControl, SetBivalentOperatingMode | SM 97, 100-106; Cloud |
| DHW tank connection (TOP100 = 1) | DHW capacity (TOP140), tank heater (TOP148), DHW defrost (TOP151), extra pump (TOP182, TOP183), room operation and DHW heat-up time (TOP158, TOP159), DHW re-heat delta (TOP22), sterilisation (TOP70, TOP71), DHW heater on/off (TOP58), DHW target temperature (TOP9), DHW operation modes | SetSmartDHW, SetDHWHeaterType, SetDHWDefrost, SetExtraPump, SetExtraPumpMode, SetRoomOperationMaxTime, SetDHWHeatupMaxTime, SetDHWHeatDelta, SetSterilizationTemp, SetSterilizationMaxTime, SetDHWHeaterState, SetDHWTemp, SetForceDHW | SM 97-98, 100-101; BA 19, 28, 33, 48; Cloud |
| Tank heater external (TOP148 = 1) | DHW booster heater delay (TOP173) | SetDHWBoosterDelay | SM 101; BA 33 |
| Buffer tank connection (TOP99 = 1) | Buffer delta (TOP113) | SetBufferDelta | SM 101; BA 33 |
| Bivalent connection (TOP129 = 1) | Operating mode (TOP180), bivalent start temperature (TOP131), bivalent mode (TOP130) | SetBivalentOperatingMode, SetBivalentStartTemp, SetBivalentMode | SM 102; BA 34; Cloud |
| Bivalent operating mode auto (TOP180 = 0) | Bivalent mode alternative / parallel / advanced parallel (TOP130) | SetBivalentMode | SM 102; BA 34 |
| Bivalent mode advanced parallel (TOP130 = 2) | Advanced parallel heating and DHW (TOP132, TOP133) | SetBivalentAPHeat, SetBivalentAPDHW | SM 102; BA 34 |
| Advanced parallel heating on (TOP132 = 1) | Start / stop temperatures and delays (TOP134-TOP137) | SetBivalentAPStartTemp, SetBivalentAPStopTemp, SetBivalentAPStartDelay, SetBivalentAPStopDelay | BA 34-35; Cloud |
| Advanced parallel DHW on (TOP133 = 1) | DHW delay (TOP138) | – | BA 35 |
| Bivalent mode alternative (TOP130 = 0), or operating mode SG ready / intelligent | Bivalent external pump (TOP181) | SetBivalentExternalPump | BA 34-35; Cloud |
| Solar connection on (TOP101 = 1 or 2) | Solar deltas, frost protection, high limit (TOP102-TOP105) | SetSolarOnDelta, SetSolarOffDelta, SetSolarFrostProtection, SetSolarHighLimit | SM 103; BA 38; Cloud |
| SG ready on, capacity (TOP149 = 1) | Capacity settings 1 and 2 for heating, DHW and cooling (TOP154-TOP157, TOP191, TOP192) | SetSGReadyHeatCapacity1, SetSGReadyDHWCapacity1, SetSGReadyCoolCapacity1, SetSGReadyHeatCapacity2, SetSGReadyDHWCapacity2, SetSGReadyCoolCapacity2 | SM 105, 190; BA 39; Cloud |
| SG ready on, power consumption (TOP149 = 2) | Power consumption limits (TOP184-TOP190) | SetSGReadyHeatPower1 ... SetSGReadyStopPower | SM 105, 190; BA 39; Cloud |
| Heating control efficiency (TOP139 = 1) | Efficiency stage times (TOP174-TOP176) | SetEfficiencyStage1Time, SetEfficiencyStage2Time, SetEfficiencyStage3Time | SM 107; BA 41 |
| Pump flow rate delta T (TOP106 = 0) | Delta T for heating and cooling (TOP23, TOP24) | SetFloorHeatDelta, SetFloorCoolDelta | SM 107; BA 46-47 |
| Water temperature mode compensation curve / direct (TOP76, TOP81) | Curve points, or the fixed water temperature | SetCurves, SetZ1HeatRequestTemperature ... SetZ2CoolRequestTemperature | SM 109-110; BA 45, 47; Cloud |
| Two zones (TOP146 = 22 or 38) | Zone 2 values (TOP34, TOP35, TOP82-TOP89) | SetZ2HeatRequestTemperature, SetZ2CoolRequestTemperature, SetCurves | SM 109-110; BA 45, 47 |
| A zone is a pool (TOP146 = 25 or 38) | Pool delta (TOP153) | SetPoolDelta | SM 100; BA 32 |
| Cooling (custom menu, TOP168 = 1; cooling models only) | Heat/cool switch (TOP120), water temperature mode, curve, delta T and switch temperatures for cooling (TOP81, TOP24, TOP79, TOP80), cool operation modes | SetExternalHeatCoolControl, SetCoolingWaterMode, SetFloorCoolDelta, SetHeatToCoolTemp, SetCoolToHeatTemp, SetOperationMode | SM 97-98, 106, 110, 189; BA 19, 40, 47-48 |
| Extra pump DHW (TOP182 = 2) | Extra pump mode (TOP183) | SetExtraPumpMode | SM 108; BA 43 |
| Heat/cool switch on (TOP120 = 1) | Weekly timer and operation mode auto are not usable | SetMainSchedule, SetOperationMode | SM 106, 190 |

Settings that are adjustable but only take effect together with another one:

| Setting (topic) | Takes effect only when | Source |
|---|---|---|
| Holiday shift of room and DHW temperature (TOP45, TOP25) | Holiday mode active (TOP19 = 2) | SM 193 |
| Bivalent advanced parallel heating (TOP132) | Buffer tank connection on (TOP99 = 1) | SM 94, 184 |
| Internal tank heater (TOP148 = 0), force heater (TOP68) | Back-up heater enabled in the custom menu (TOP167 = 1) | SM 163, 176 |
| Back-up heater on/off settings (TOP78, TOP96-TOP98) | Heater released by the user (TOP59 = 1); not in cooling | SM 109, 155, 173 |
| Heating ON outdoor temperature (TOP171) | Range 5 °C up to heating OFF temperature (TOP77) - 1 | SM 109; BA 46 |
| Heat to cool temperature (TOP79) | At least 1 °C above cool to heat temperature (TOP80) | SM 161 |

Couplings that change another setting (SM, and seen on the M-series test unit where marked):

| Setting | Effect |
|---|---|
| Defrost signal (TOP194) and bivalent connection (TOP129) | They share one terminal: switching one on switches the other off (SM 106; test unit). |
| SG ready (TOP149) and bivalent operating mode SG ready (TOP180 = 1) | They share one terminal; setting one resets the other (SM 103). SG ready on sets the bivalent operating mode to auto (SM 105). |
| Buffer tank (TOP99) on without a buffer sensor | Error H43 within 5 s; it stays until reset, also after the buffer is set back (test unit). |
| Solar connection (TOP101) on without a solar sensor, heat pump running | Error H28 within 5 s and the heat pump switched off; it stays until reset. With the heat pump off no error was seen (test unit). |
| Water temperature mode (TOP76, TOP81) | The heat pump moved heating or cooling curve points; some did not return when the mode was set back (test unit). |
| Zone 1 type (TOP146) | The heat pump changed the zone 1 request temperatures and curve points (test unit). |
| Cooling enable (custom menu) | Switching it reset the zone 1 cooling curve and the automatic heat to cool / cool to heat temperatures (TOP79, TOP80) to factory values (test unit, set on the remote controller). |
| Back-up heater capacity (TOP147) | Only 6 and 9 kW were tested, on a unit with a 9 kW heater. What a value above the installed heater does is not known. |
| Solar high limit (TOP105) on a unit without solar | The value was reverted after about 5 s (test unit). |
| Sensor offsets (TOP177, TOP178, TOP193, TOP195, TOP196) | Writing an offset stopped the compressor for about 4 minutes, also with an unchanged value; no error code (test unit). |
| Dry concrete (TOP144) on | Starts the dry concrete program and switches the heat pump on (TOP0 = 1, circulation pump on, target of the first stage); switching it off returned to the previous state (test unit, heat pump off before). |

Not covered: the remote controller menus of other series, and settings that only depend on the model (for example cooling capacity only on WH-WXG12ME8 / 16ME8, SM 156).

## Extra Sensor Topics:
Some heatpumps (K/L series and newer) send an additional "extra data block" on top of the normal data block. HeishaMon detects this automatically at boot and, if available, starts requesting and decoding it as well. These extra topics provide separate, more precise power consumption/production values (Watt) per mode, published under the `extra/` topic prefix. If your heatpump does not support the extra data block, these topics will not be published.

**Warning:** on heatpumps that do support the extra data block, the heatpump stops populating the "old" power topics listed above (TOP15 Heat_Power_Production, TOP16 Heat_Power_Consumption, TOP38 Cool_Power_Production, TOP39 Cool_Power_Consumption, TOP40 DHW_Power_Production, TOP41 DHW_Power_Consumption). Those will then report bogus/invalid values (e.g. -200). In that case, ignore those topics and use the XTOP equivalents below instead.

ID | Topic | Response/Description
:--- | --- | ---
XTOP0 | extra/Heat_Power_Consumption_Extra | Electrical heat power consumption (Watt)
XTOP1 | extra/Cool_Power_Consumption_Extra | Electrical cooling power consumption (Watt)
XTOP2 | extra/DHW_Power_Consumption_Extra | Electrical DHW power consumption (Watt)
XTOP3 | extra/Heat_Power_Production_Extra | Thermal heat power production (Watt)
XTOP4 | extra/Cool_Power_Production_Extra | Thermal cooling power production (Watt)
XTOP5 | extra/DHW_Power_Production_Extra | Thermal DHW power production (Watt)

## Option PCB Topics:
The following topics are actions from the heatpump to the optional pcb (for example, start pump on zone 2). This is only available if you have enable optional pcb emulation.
These values are not visible if you have the real optional pcb installed.

ID | Topic | Response/Description
:--- | --- | ---
OPT0 | optional/Z1_Water_Pump | Z1 water pump action request (0=off, 1=on)
OPT1 | optional/Z1_Mixing_Valve | Z1 mixing valve action request (0=off, 1=decrease, 2=increase)
OPT2 | optional/Z2_Water_Pump | Z2 water pump action request (0=off, 1=on)
OPT3 | optional/Z2_Mixing_Valve | Z2 mixing valve action request (0=off, 1=decrease, 2=increase)
OPT4 | optional/Pool_Water_Pump | Pool water pump action request (0=off, 1=on)
OPT5 | optional/Solar_Water_Pump | Solar water pump action request (0=off, 1=on)
OPT6 | optional/Alarm_State | Alarm state (0=off, 1=on)

## Command Topics:

These topics are commands through heishamon to set modes and values on the heatpump and they can be set by either using:

MQTT: send mqtt message to base_topic/commands/SetTopic (e.g.: panasonic_heat_pump/commands/SetHeatpump)

HTTP REST API: http://x.x.x.x/command?[topic]=[value]&[topic]=[value] (e.g.: http://x.x.x.x/command?SetQuietMode=3&SetZ1HeatRequestTemperature=21_

 ID |Topic | Description | Value/Range
:--- | :--- | --- | ---
SET1  | SetHeatpump | Set heatpump on or off | 0=off, 1=on
SET2  | SetHolidayMode | Set holiday mode on or off | 0=off, 1=on
SET3  | SetQuietMode | Set quiet mode level | 0=off, 1=less power, 2=even less power, 3=least power
SET4  | SetPowerfulMode | Set powerful mode run time in minutes | 0=off, 1=30, 2=60 or 3=90
SET5  | SetZ1HeatRequestTemperature | Set Z1 heat shift or direct heat temperature | -5 to 5 or 20 to max
SET6  | SetZ1CoolRequestTemperature | Set Z1 cool shift or direct cool temperature | -5 to 5 or 20 to max
SET7  | SetZ2HeatRequestTemperature | Set Z2 heat shift or direct heat temperature | -5 to 5 or 20 to max
SET8  | SetZ2CoolRequestTemperature | Set Z2 cool shift or direct cool temperature | -5 to 5 or 20 to max
SET9  | SetOperationMode | Sets operating mode | 0=Heat only, 1=Cool only, 2=Auto, 3=DHW only, 4=Heat+DHW, 5=Cool+DHW, 6=Auto+DHW
SET10 | SetForceDHW | Forces DHW (Operating mode should be set first to inlcude DWH mode (operation mode 3,4,5 or 6) to be effective. Please look at SET9 )  | 0, 1
SET11 | SetDHWTemp | Set DHW target temperature | 40 - 75
SET12 | SetForceDefrost | Forces defrost routine | 0, 1
SET13 | SetForceSterilization | Forces DHW sterilization routine | 0, 1
SET14 | SetPump | Set Water Pump to service mode, max speed | 0, 1
SET15 | SetMaxPumpDuty | Set max Water Pump duty in service menu | decimal value translate to hexadecimal in service menu <br/>64 to 254
SET16 | SetCurves | Set zones heat/cool curves | JSON document (see below)
SET17 | SetZones | Set zones to active | 0 = zone 1 active, 1 = zone2 active, 2 = zone1 and zone2 active
SET18 | SetFloorHeatDelta | Set floor heating delta in Kelvin | 1-15
SET19 | SetFloorCoolDelta | Set floor cooling delta in Kelvin | 1-15
SET20 | SetDHWHeatDelta | Set DHW heating delta in Kelvin | -12 to -2 (negative value)
SET21 | SetHeaterDelayTime | Set heater start delay time (only J-series) | in minutes
SET22 | SetHeaterStartDelta | Set heater start delta T (only J-series) | in kelvin
SET23 | SetHeaterStopDelta | Set heater stop delta T (only J-series) | in kelvin
SET24 | SetMainSchedule | Set weekly schedule | 0=off, 1=on
SET25 | SetAltExternalSensor | Set the alternative external outdoor sensor | 0=disabled, 1=enabled
SET26 | SetExternalPadHeater | Set the external pad heater | 0=disabled, 1=type-A, 2=type-B
SET27 | SetBufferDelta | Set buffer tank delta | 0 - 10
SET28 | SetBuffer | Set buffer installed | 0=not installed, 1=installed
SET29 | SetHeatingOffOutdoorTemp | Set Outdoor Temperature to stop heating | 5 to 35
SET30 | SetExternalControl | Set external control switch | 0=disabled, 1=enabled
SET31 | SetExternalError | Set external error signal| 0=disabled, 1=enabled
SET32 | SetExternalCompressorControl | Set external compressor control switch | 0=disabled, 1=enabled
SET33 | SetExternalHeatCoolControl | Set external heat/cool control switch | 0=disabled, 1=enabled
SET34 | SetBivalentControl | Set bivalent control switch | 0=disabled, 1=enabled
SET35 | SetBivalentMode | Set bivalent mode | 0=alternative, 1=parallel, 2=advanced parallel
SET36 | SetBivalentStartTemp | Set bivalent start temp | -15 to 35
SET37 | SetBivalentAPStartTemp | Set bivalent adv. par. start temp | -15 to 35
SET38 | SetBivalentAPStopTemp | Set bivalent adv. par. stop temp | -15 to 35
SET39 | SetHeatingControl | Set heating control | 0=comfort, 1=efficiency
SET40 | SetSmartDHW | Set SmartDHW | 0=variable, 1=standard
SET41 | SetQuietModePriority | Set Quiet Mode Priority | 0=sound, 1=capacity
SET42 | SetPumpFlowrateMode | Set Pump Flowrate Mode | 0=deltaT, 1=max. duty
SET43 | SetDHWSensorSelection | Set DHW tank sensor selection (K/L series All-In-One only) | 0=Top, 1=Center
SET44 | SetDHWHeaterState | Allow DHW backup/booster heater | 0=blocked, 1=free
SET45 | SetRoomHeaterState | Allow Room backup/booster heater | 0=blocked, 1=free
SET46 | SetHeaterOnOutdoorTemp | Outdoor temperature for heater ON | -15 to 20
SET47 | SetForceHeater | Force heater mode (emergency heating), same as the heater button on the remote. State is reported in TOP68 | 0=off, 1=on
SET48 | SetReset | Reset/confirm active heatpump fault code (e.g. H72). Equivalent to pressing "Reset" on the CZ-TAW1 remote / indoor unit panel. Writes byte 8 of the outgoing query. Clears latched errors that soft power-cycle (`SetHeatpump` 0→1) cannot clear. | 0=no action, 1=reset
SET49 | SetSterilizationTemp | Set DHW sterilization target temperature; experimental, L-series write acceptance is hardware-verified | integer 55-75 (degrees C)
SET50 | SetSterilizationMaxTime | Set DHW sterilization holding time after reaching target temperature; experimental, L-series write acceptance is hardware-verified | 5, 10, 15, ..., 60 minutes; other values are rejected without sending a command
SET51 | SetHeatToCoolTemp | Outdoor temperature for automatic heat-to-cool switching; readback TOP79 | integer -127..127 °C (wire range)
SET52 | SetCoolToHeatTemp | Outdoor temperature for automatic cool-to-heat switching; readback TOP80 | integer -127..127 °C (wire range)
SET53 | SetRoomOperationMaxTime | Maximum room heating operation time when alternating with DHW; readback TOP158 | 30..7620 minutes, multiples of 30 (wire range)
SET54 | SetDHWHeatupMaxTime | Maximum DHW heat-up time; readback TOP159 | integer 1..254 minutes (wire range)
SET55 | SetQuietModeSchedule | Enable/disable the existing quiet-mode schedule; readback TOP3 | 0=off, 1=on
SET56 | SetOptionalPCB | Optional PCB connectivity in the installer menu (not the optional PCB emulation); readback TOP110. Shared byte, see below | 0=no, 1=yes
SET57 | SetAntiFreezeMode | Anti freezing option; readback TOP109. Shared byte, see below | 0=off, 1=on
SET58 | SetLiquidType | Circulation liquid; readback TOP107. Shared byte, see below | 0=water, 1=glycol
SET59 | SetStaticPressure | Static pressure option; readback TOP170. Shared byte, see below | 0=disabled, 1=enabled
SET60 | SetDefrostSignal | Defrost signal, installer menu System setup; readback TOP194. Shared byte, see below | 0=no, 1=yes
SET61 | SetInternalHeaterCapacity | Back-up heater capacity; readback TOP147. Shared byte, see below | 3, 6 or 9 (kW); the manuals list 3 / 6 / 9 kW depending on the model, a unit may offer fewer
SET62 | SetZoneType | Zone 1 type room / pool; readback TOP146. Shared byte, see below | 0=room, 1=pool
SET63 | SetZ1SensorSettings | Zone 1 sensor type; readback TOP111. Shared byte, see below | 0=water temperature, 1=external thermostat, 2=internal thermostat, 3=thermistor
SET64 | SetSensorOffsetRemoteTh1 | Sensor offset Th1 (remote); readback TOP177. Shared byte, see below. Writing it stops the compressor for some minutes, see below | -3.5..3.5 K in steps of 0.5, e.g. `-1.5` (wire range); installer menu -3..3 K
SET65 | SetSensorOffsetOutdoor | Sensor offset outdoor sensor; readback TOP178. Shared byte, see below. Writing it stops the compressor for some minutes, see below | -3.5..3.5 K in steps of 0.5, e.g. `-1.5` (wire range); installer menu -3..3 K
SET66 | SetSensorOffsetReturn | Sensor offset return sensor; readback TOP193. Shared byte, see below. Writing it stops the compressor for some minutes, see below | -3.5..3.5 K in steps of 0.5, e.g. `-1.5` (wire range); installer menu -3..3 K
SET67 | SetSensorOffsetFlow | Sensor offset flow sensor; readback TOP196. Shared byte, see below. Writing it stops the compressor for some minutes, see below | -3.5..3.5 K in steps of 0.5, e.g. `-1.5` (wire range); installer menu -3..3 K
SET68 | SetSensorOffsetDhwTank | Sensor offset DHW tank sensor; readback TOP195. Shared byte, see below. Writing it stops the compressor for some minutes, see below | -3.5..3.5 K in steps of 0.5, e.g. `-1.5` (wire range); installer menu -3..3 K
SET69 | SetHeatingOnOutdoorTemp | Outdoor temperature for heating ON; readback TOP171. The installer menu keeps it below the heating OFF temperature (SetHeatingOffOutdoorTemp) | integer -127..127 °C (wire range); installer menu from 5 °C, below the heating OFF temperature
SET70 | SetHeatingOnDelay | Heating ON delay time; readback TOP172 | 30..7620 minutes, multiples of 30 (wire range); installer menu 30..1440 minutes
SET71 | SetHeatingWaterMode | Water temperature mode for heating; readback TOP76. Shared byte, see below | 0=compensation curve, 1=direct
SET72 | SetCoolingWaterMode | Water temperature mode for cooling; readback TOP81. Shared byte, see below | 0=compensation curve, 1=direct
SET73 | SetEfficiencyStage1Time | Efficiency stage 1 duration; readback TOP174. Shared byte, see below | 0..70 minutes, multiples of 5 (wire range); installer menu 0..60 minutes
SET74 | SetEfficiencyStage2Time | Efficiency stage 2 duration; readback TOP175. Shared byte, see below | 0..70 minutes, multiples of 5 (wire range); no limit in the manuals, 0..60 minutes seen on the test unit
SET75 | SetEfficiencyStage3Time | Efficiency stage 3 duration; readback TOP176. Shared byte, see below | 0..70 minutes, multiples of 5 (wire range); no limit in the manuals, 0..30 minutes seen on the test unit
SET76 | SetDHWInstalled | DHW tank connection; readback TOP100. Shared byte, see below | 0=no, 1=yes
SET77 | SetDHWHeaterType | Tank heater type; readback TOP148. Shared byte, see below | 0=internal, 1=external
SET78 | SetDHWBoosterDelay | Switch-on delay of the external DHW booster heater; readback TOP173 | integer 1..254 minutes (wire range); installer menu 20..180 minutes in steps of 5
SET79 | SetDHWDefrost | Use tank water for defrost; readback TOP151. Shared byte, see below | 0=no, 1=yes
SET80 | SetExtraPump | Extra pump use; readback TOP182. Shared byte, see below | 0=not used, 1=heating, 2=DHW
SET81 | SetExtraPumpMode | Extra pump mode; readback TOP183. Shared byte, see below | 0=comfort, 1=efficiency
SET82 | SetRoomHolidayShiftTemp | Room heating shift in holiday mode; readback TOP45 | integer -127..127 K (wire range)
SET83 | SetDHWHolidayShiftTemp | DHW shift in holiday mode; readback TOP25 | integer -127..127 K (wire range)
SET84 | SetSolarMode | Solar connection mode; readback TOP101. Shared byte, see below | 0=disabled, 1=buffer, 2=DHW
SET85 | SetSolarOnDelta | Solar connection: delta T for tank ON; readback TOP102 | integer -127..127 K (wire range); installer menu 5..15 K
SET86 | SetSolarOffDelta | Solar connection: delta T for tank OFF; readback TOP103 | integer -127..127 K (wire range); installer menu 2..10 K
SET87 | SetSolarFrostProtection | Solar connection: anti-freeze temperature; readback TOP104 | integer -127..127 °C (wire range); installer menu -20..10 °C
SET88 | SetSolarHighLimit | Solar connection: tank high limit; readback TOP105 | integer -127..127 °C (wire range); installer menu 70..90 °C
SET89 | SetPoolDelta | Pool delta T; readback TOP153 | integer -127..127 K (wire range); installer menu 0..10 K
SET90 | SetBivalentAPHeat | Bivalent "heating" in advanced parallel mode; readback TOP132. Shared byte, see below | 0=no, 1=yes
SET91 | SetBivalentAPDHW | Bivalent "DHW" in advanced parallel mode; readback TOP133. Shared byte, see below | 0=no, 1=yes
SET92 | SetBivalentOperatingMode | Bivalent operating mode; readback TOP180. Shared byte, see below | 0=auto, 1=SG ready, 2=intelligent
SET93 | SetBivalentExternalPump | Bivalent external pump; readback TOP181. Shared byte, see below | 0=off, 1=on
SET94 | SetBivalentAPStartDelay | Delay for the bivalent heat source start in advanced parallel mode; readback TOP136 | integer 1..254 minutes (wire range); no limit in the manuals, 5..250 minutes in steps of 5 seen on the test unit
SET95 | SetBivalentAPStopDelay | Delay for the bivalent heat source stop in advanced parallel mode; readback TOP137 | integer 1..254 minutes (wire range); no limit in the manuals, 5..250 minutes in steps of 5 seen on the test unit
SET96 | SetDryConcrete | Dry concrete (screed drying) program on / off; readback TOP144. Shared byte, see below. `1` switches the heat pump on, see below | 0=off, 1=on
SET97 | SetSGReadyMode | SG ready; readback TOP149. Shared byte, see below | 0=off, 1=on, capacity, 2=on, power consumption
SET98 | SetSGReadyHeatCapacity1 | SG ready capacity setting 1, heating; readback TOP154 | integer 0..254 % (wire range); installer menu 50..150 %
SET99 | SetSGReadyDHWCapacity1 | SG ready capacity setting 1, DHW; readback TOP155 | integer 0..254 % (wire range); installer menu 50..150 %
SET100 | SetSGReadyCoolCapacity1 | SG ready capacity setting 1, cooling offset; readback TOP191 | integer -127..127 °C (wire range); installer menu -15..0 °C
SET102 | SetSGReadyHeatCapacity2 | SG ready capacity setting 2, heating; readback TOP156 | integer 0..254 % (wire range); installer menu 50..150 %
SET103 | SetSGReadyDHWCapacity2 | SG ready capacity setting 2, DHW; readback TOP157 | integer 0..254 % (wire range); installer menu 50..150 %
SET104 | SetSGReadyCoolCapacity2 | SG ready capacity setting 2, cooling offset; readback TOP192 | integer -127..127 °C (wire range); installer menu -15..0 °C
SET105 | SetSGReadyHeatPower1 | SG ready power consumption setting 1, heating; readback TOP185 | 0.1..25.4 kW in steps of 0.1 (wire range); installer menu 0.5..10.0 kW
SET106 | SetSGReadyDHWPower1 | SG ready power consumption setting 1, DHW; readback TOP184 | 0.1..25.4 kW in steps of 0.1 (wire range); installer menu 0.5..10.0 kW
SET107 | SetSGReadyCoolPower1 | SG ready power consumption setting 1, cooling; readback TOP186 | 0.1..25.4 kW in steps of 0.1 (wire range); installer menu 0.5..10.0 kW
SET108 | SetSGReadyHeatPower2 | SG ready power consumption setting 2, heating; readback TOP188 | 0.1..25.4 kW in steps of 0.1 (wire range); installer menu 0.5..10.0 kW
SET109 | SetSGReadyDHWPower2 | SG ready power consumption setting 2, DHW; readback TOP187 | 0.1..25.4 kW in steps of 0.1 (wire range); installer menu 0.5..10.0 kW
SET110 | SetSGReadyCoolPower2 | SG ready power consumption setting 2, cooling; readback TOP189 | 0.1..25.4 kW in steps of 0.1 (wire range); installer menu 0.5..10.0 kW
SET111 | SetSGReadyStopPower | SG ready consumption limit while the heat pump is stopped; readback TOP190 | 0.1..25.4 kW in steps of 0.1 (wire range); installer menu 0.5..10.0 kW
SET112 | SetDemandControlEnable | Demand control option in the installer menu (not the optional PCB value of SetDemandControl); readback TOP150. Shared byte, see below | 0=disabled, 1=enabled

SET51–SET55 require complete integer payloads; empty, malformed, out-of-range or invalid-step values are rejected without sending a telegram. The ranges above describe the nonzero protocol encoding, not verified installer-menu limits. Use settings supported by your model; the heat pump may reject values outside its own menu range. These writes follow the documented telegram examples but have not been hardware-tested here. SetQuietModeSchedule toggles the existing schedule and does not configure its times or change the quiet level.

Example: publish `21` to `panasonic_heat_pump/commands/SetHeatToCoolTemp`, `90` to `panasonic_heat_pump/commands/SetRoomOperationMaxTime`, or `1` to `panasonic_heat_pump/commands/SetQuietModeSchedule` (replace the base topic as configured).

SET56–SET112 were tested on M series only; may work on other series, not tested there. They are installer-menu commands: HeishaMon only accepts them while the topic group "Installer settings" is switched on (Settings, Topic groups); otherwise the command is ignored and logged. SET101 is not used: the SET numbers follow the Modbus command ID + 1, and ID 100 is reserved for SetReset. The commands require complete payloads (the sensor offsets also accept one decimal `.0` or `.5`, the SG ready power limits one decimal); empty, malformed, out-of-range or invalid-step values are rejected without sending a telegram. As for SET51–SET55, the ranges above describe the nonzero protocol encoding of the field, not the installer-menu limits; the heat pump may reject or change values outside its own menu range. Where the Panasonic manuals give an installer-menu range, it is listed after the accepted range ("installer menu"); HeishaMon does not enforce it. The 0.5 K step of the sensor offsets comes from the encoding, not from the manuals. The commands do not check other settings or the heat pump state, so check the readback topic.

**Side effects (seen on the M series):** writing a sensor offset (SET64–SET68) stops the compressor for some minutes (about 4 minutes on the test unit), even when the value does not change, so do not write these commands periodically. `SetDryConcrete 1` (SET96) starts the dry concrete program and switches the heat pump on.

**Shared-byte commands:** bytes 5, 20, 21, 22, 24, 25, 26, 27, 28, 30, 31, 33, 34, 35, 36 and 37 hold several settings. A zero bit pair or nibble means "no change" for that field, so each command sends only its own bit pair or nibble and leaves the rest of the byte 0, like SetBivalentControl. A bit pair is sent as b01 / b10 (b11 for a third value). SetExtraPump 0 and 1 send use and mode together (nibble 0x5 / 0xA), SetExtraPump 2 sends only the use pair; SetExtraPumpMode sends only the mode pair.

*If you operate your heatpump in water mode with direct temperature setup: topics ending xxxRequestTemperature will set the absolute target temperature.*

*But if you operature your heatpump in internal/external thermostat or thermistor mode with direct temperature, you can not use these SET15 and other topics to set the direct temperature. The direct temperature in that modes is stored in the high target compenstation curve value. So to change the requested direct temperature in those modes, use the SET16 to set this value. Maybe this weird behaviour is different for newer heatpump types. So if your heatpump works different, please feel free to updates this note in github.*

*To send Heating/Cooling Curves on topic SET16 you need to send a flattened JSON document. For example:*

```{"zone1":{"heat":{"target":{"high":35,"low":25},"outside":{"high":15,"low":-15}},"cool":{"target":{"high":35,"low":25},"outside":{"high":15,"low":-15}}},"zone2":{"heat":{"target":{"high":35,"low":25},"outside":{"high":15,"low":-15}},"cool":{"target":{"high":35,"low":25},"outside":{"high":15,"low":-15}}}}```

*The structure of the JSON document:*

```json
{
	"zone1": {
		"heat": {
			"target": {
				"high": 35,
				"low": 25
			},
			"outside": {
				"high": 15,
				"low": -15
			}
		},
		"cool": {
			"target": {
				"high": 35,
				"low": 25
			},
			"outside": {
				"high": 15,
				"low": -15
			}
		}
	},
	"zone2": {
		"heat": {
			"target": {
				"high": 35,
				"low": 25
			},
			"outside": {
				"high": 15,
				"low": -15
			}
		},
		"cool": {
			"target": {
				"high": 35,
				"low": 25
			},
			"outside": {
				"high": 15,
				"low": -15
			}
		}
	}
}
```
*But you are free to set only the value you need, for example:*

```json
{
  "zone1": {
    "heat": {
      "outside": {
        "low": -15
      }
    }
  }
}
```
