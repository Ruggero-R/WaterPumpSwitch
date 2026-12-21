# Opta–GIGA wireless bench prototype

Question: can an Opta WiFi access point exchange simulated pump commands and
status with a GIGA R1 WiFi and show the result on its Display Shield without a
router? This is throwaway experimental code, not a control design.

## Bench findings (19 December 2026)

- With Arduino Mbed Opta and GIGA cores 4.6.0, Opta hosted a Wi-Fi access
  point and TCP server; GIGA connected as a station without a router. The
  GIGA Display Shield showed the connection and simulated state.
- GIGA sent ON and OFF commands via USB serial and Wi-Fi; Opta reported the
  simulated state and GIGA displayed the returned status. No pump or relay
  was controlled, and displayed state was not physical feedback.
- Initial tests had intermittent empty requests and invalid or missing replies.
  One captured case showed Opta receiving no bytes before its one-second
  timeout, despite GIGA reporting that it had sent the request.
- In a subsequent instrumented test, a yielding Opta read and longer timeouts
  completed 30 alternating commands without reported errors. This is a short
  bench result, not proof that the intermittent failure is fixed. The final
  cleaned Opta sketch was uploaded afterward but was not retested.
- Both sketches compiled with Mbed. With Zephyr core 1.1.0, both failed to
  compile: Opta uses different Wi-Fi APIs and the GIGA sketch uses the
  Mbed-only `Arduino_H7_Video` library. The sketches need porting for Zephyr.

The test demonstrates basic interoperability, not a choice of final
architecture. Range through walls, long-term reliability, security, recovery
after disconnection or restart, real switching, timekeeping, scheduling,
persistence and safe failure behavior remain unverified.

**Disconnect all pump and relay wiring before testing.** The sketches do not
operate any outputs; "ON" and "OFF" are only values in Opta RAM, not proof of
pump operation. Uploading replaces the sketches currently on both boards.

Requires Arduino CLI, the `arduino:mbed_opta` and `arduino:mbed_giga` board
cores, and ArduinoGraphics. From this directory:

```sh
arduino-cli core install arduino:mbed_opta
arduino-cli core install arduino:mbed_giga
arduino-cli lib install ArduinoGraphics
arduino-cli compile --fqbn arduino:mbed_opta:opta opta_prototype
arduino-cli compile --fqbn arduino:mbed_giga:giga giga_prototype

# Upload only after both sketches compile successfully.
arduino-cli upload --fqbn arduino:mbed_opta:opta --port /dev/ttyACM0 opta_prototype
arduino-cli upload --fqbn arduino:mbed_giga:giga --port /dev/ttyACM1 giga_prototype
```

Ports may change; verify them with `arduino-cli board list` first. Connect a
serial monitor at 115200 baud to each board, configured to send newline.
Choose a temporary 8–63 character password and send it first to Opta, then to
GIGA. The access point is for a short isolated bench test, not production
security. Do not reuse a real password.

On the GIGA serial monitor send `O` or `F`. Its screen and both serial monitors
should report the resulting simulated state. GIGA polls every three seconds:
disconnect Opta and check that the screen changes to unknown, then restart
Opta, re-enter the password and check recovery. Opta restarts in simulated OFF.
The screen deliberately never claims actual pump operation. If a reply is
missed, the command may or may not have taken effect; check the reported
simulated state before retrying.

Record whether association, both commands, loss detection and recovery work.
Range through walls, long-term reliability, security, real switching, time,
schedule, persistence and safe failure behavior remain untested.

## Pump identification

This section records the visible nameplate information for the pump the
prototype may eventually serve. It is not a wiring, installation or control
design.

**Label observations** (transcribed from the provided photo of the nameplate):
DAB VS 16/150 EVO; code 60182216H; marking N. 3.2550 / 2550060412; 230 V~;
50 Hz; 1.5 µF; P1 41 W; I 0.19 A; n 2784 min⁻¹; IP44; TF 110; S1; Class F.

**Manufacturer documentation:** DAB's [VS family page](https://www.dabpumps.com/en_en/products/catalog/va/vs#Download)
describes VS pumps as wet-rotor circulators for domestic hot-water systems
(unvented/pressurized or open-vented), also suitable for solar systems. It
lists the family envelope as 0.6–3.7 m³/h flow, up to 6 m head, liquid
temperature −10 to +85 °C, maximum operating pressure 10 bar, IP44, and
insulation class F. These are series-level specifications, not confirmation
of every model variant.

The linked [VS technical sheet](https://www.dabpumps.com/content/dam/dabpumps-dam/products/dab/eng_master/circulators/vs/documentation/mkt-documentation/technical-sheet/vs_dab_technical_sheet_eng_50250007.pdf)
has a row for **VS 16/150 M** listing single-phase 230 V at 50 Hz, 41 W,
0.19 A and a 1.5 µF capacitor, which agrees with those nameplate values.
However, that row says “M,” not “EVO”; it does not establish that all
specifications are identical for this VS 16/150 EVO. The linked
[VS instruction manual](https://www.dabpumps.com/content/dam/dabpumps-dam/products/dab/eng_master/circulators/vs/documentation/r-d-documentation/instruction-manual/vs_dab_instruction_manual_printed_version_multi_60178539.pdf)
requires installation, electrical connection and commissioning by
specialised personnel in accordance with applicable safety regulations.

**What this establishes:** the DAB documentation confirms the VS family's
intended hot-water use and provides a close technical-sheet match for the
visible electrical values, but does not resolve the EVO variant's exact
specification or the installed system. The photo and family-level data do
not verify actual wiring, circuit loading, starting current, or operating
restrictions, and do not justify switching the pump directly from an Arduino,
Opta or GIGA output. A qualified electrician must assess the pump circuit
and installation, and a heating professional must confirm operating
constraints before any real switching design is made. Keep the pump and
relay wiring disconnected during this bench prototype.

The electrician's proposed switching approach and the remaining checks are
recorded in the [hardware and electrical architecture](../../../docs/hardware-and-electrical-architecture.md)
and [electrician's checklist](../../../docs/electrician-checklist.md).
