# Hot-water recirculation: electrician's checklist

This checklist records the proposed design and questions for assessment. It
is not a wiring diagram or authorization to modify the installation. See
the [hardware and electrical architecture](hardware-and-electrical-architecture.md)
for sources and the distinction between reported advice and verified facts.

## Project and available information

The intended system uses an Arduino Opta WiFi near the pump and a GIGA R1
WiFi with Display Shield in the house. The wireless connection should work
without the home router; site range and reliability remain unverified.

- Pump label: **DAB VS 16/150 EVO**, code 60182216H, 230 V~, 50 Hz,
  P1 41 W, I 0.19 A, 1.5 µF, IP44, TF 110, S1, Class F.
- The electrician proposed direct pump switching by an Opta relay and
  stated that the existing 6 A pump breaker protects the arrangement.
  Separate power-supply protection and a manual switch were suggested as
  options. The detailed checks and completed installation are not yet
  documented.
- The supplied architecture identifies a Finder 78.12.1.230.2482 power
  supply and Hager MJN 506A pump breaker. Confirm the actual equipment.
- [DAB VS technical sheet](https://www.dabpumps.com/content/dam/dabpumps-dam/products/dab/eng_master/circulators/vs/documentation/mkt-documentation/technical-sheet/vs_dab_technical_sheet_eng_50250007.pdf):
  the VS 16/150 **M** has matching electrical values, but full equivalence
  with EVO is unconfirmed.
- [Opta datasheet](https://docs.arduino.cc/resources/datasheets/AFX00001-AFX00002-AFX00003-datasheet.pdf):
  Opta has normally-open relay outputs and needs a 12–24 V DC supply for
  full operation. USB alone does not power the PLC outputs and peripherals.
- [DAB instruction manual](https://www.dabpumps.com/content/dam/dabpumps-dam/products/dab/eng_master/circulators/vs/documentation/r-d-documentation/instruction-manual/vs_dab_instruction_manual_printed_version_multi_60178539.pdf):
  installation, electrical connection and commissioning require specialised
  personnel.

## Questions for the electrician

### Existing installation

- [ ] What has been inspected or measured, and what remains to be checked?
      How is the pump currently supplied and controlled; what else shares
      the circuit?
- [ ] Confirm the actual breaker and upstream protection, protective earth
      and means of isolation. Are they adequate for the complete installation?
- [ ] Confirm enclosure space, clearances, humidity, temperature,
      accessibility and whether an additional enclosure is necessary.

### Switching, supply and protection

- [ ] Confirm the pump's actual load and starting current and the expected
      switching frequency. Is the Opta relay suitable for the motor load,
      including starting and contact life, or is an external switching
      device needed? The 0.19 A nameplate value alone is not sufficient.
- [ ] Confirm the 6 A breaker's suitability for the complete arrangement,
      including short-circuit protection for Opta's relay contacts, the
      power supply and associated wiring. Is separate power-supply
      protection advisable for this installation?
- [ ] Confirm the power supply, enclosure, separation and earthing
      requirements and how protective isolation will be preserved.
- [ ] DAB specifies a two-pole mains switch with at least 3 mm contact
      opening. How does that requirement apply here alongside local rules?
      Do not assume the automatic relay or bypass provides isolation.
- [ ] If a manual switch is installed, what exact function should it have,
      how will its state be indicated, and how will the design preserve
      protection and isolation?

### Failures and commissioning

- [ ] What pump states are permissible on power loss, controller restart or
      software hang, welded contacts, wireless loss or invalid time? How
      should recovery work? A normally-open relay does not guarantee OFF
      in every fault or when a manual bypass is active.
- [ ] Is independent feedback needed to distinguish a command from actual
      electrical operation or water flow?
- [ ] What inspections, tests and compliance documentation are needed
      before the system is placed in service?

Ask a **heating professional** to confirm permissible operating schedules,
any start/stop limits, hot-water hygiene requirements and interactions with
the boiler or existing controls.

## Assessment record

- Date and professional:
- Inspection and measurements performed:
- Circuit and protective devices:
- Switching design and approved components:
- Manual control, isolation and failure-state requirements:
- Heating-system restrictions:
- Outstanding checks, tests and required documentation:

### Owner's 21 December 2026 report

The following is an owner-documented account of the electrician's proposal,
not a professional inspection or commissioning record:

- The existing 6 A pump breaker is reported to protect the complete
  proposed pump and power-supply arrangement.
- Separate protection for the Finder power supply was described as optional:
  a DIN-rail fuse or additional breaker could be added.
- A manual switch at the Opta output was proposed for manual pump operation
  when Arduino control is unavailable.
- The phase side of the two-pole pump isolator was described as needing to
  supply both the Opta relay input and the Finder 230 V input. The neutral
  side was described as remaining connected to the pump and supplying the
  Finder neutral input.
- The pump isolator was described as two-pole, with the phase and neutral
  conductor positions and terminal identities to be verified on site.

Remaining safety-critical verification: confirm the actual circuit and
protective devices, conductor and terminal identities, motor-specific relay
or switching-device suitability, isolation and earth, enclosure and
power-supply protection, bypass behavior, commissioning, and all applicable
professional requirements.
