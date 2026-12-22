# Hardware and electrical architecture

This is a planning reference, not an installation specification. The
electrician's proposal below is based on information supplied by the owner;
the record does not establish which on-site inspections or measurements were
performed. Installation, final component selection and verification remain
the responsibility of qualified professionals.

## Purpose and status

The project aims to control the domestic hot-water recirculation pump using
an Arduino Opta WiFi near the pump and a GIGA R1 WiFi with Display Shield
in the house, without depending on the home router. The Opta owns the
schedule, overrides, control clock and relay command; the GIGA is the house
interface. This distribution is recorded in
[ADR-0002](adr/0002-local-control-ownership.md).

On 19 December 2026, an Opta access point and GIGA station exchanged
simulated commands on a bench without a router. Intermittent communication
failures occurred, and a later short test is not proof of a fix. No pump or
relay was controlled. Range, long-term reliability, recovery and security
remain unverified.

## Local control and communication

The Opta retains the latest accepted weekly schedule across power loss,
evaluates it and manages active manual overrides. While the schedule and
time are valid, normal scheduling continues when the GIGA is unavailable.
The GIGA submits owner requests; a schedule edit is shown as applied only
after the Opta validates, stores and applies it. A relay command is not
confirmation that the pump is operating.

The Opta is the time authority. The owner can set or correct its date and
time through the GIGA. One local time zone is configured for the
installation. Automatic daylight-saving adjustment is the goal if a
compatible library can be integrated without substantial additional effort;
otherwise the decision will be revisited. Time-zone rule changes may require
a software update. RTC retention, clock accuracy and recovery from invalid
time remain to be verified and specified.

The provisional connection uses the Opta as a Wi-Fi access point and TCP
server, and the GIGA as a station and client. It must not depend on the home
router or cloud. Any client with the Wi-Fi password may send control
requests; there is no separate device-specific authentication requirement.
The wireless configuration and secure handling of the password remain to be
verified. Arduino Mbed is the prototype baseline, not a permanent core
selection.

## Weekly schedule semantics

The weekly schedule is a repeating set of weekday-anchored periods. Each
period has an explicit local start and end on the same or immediately
following weekday; start is inclusive and end is exclusive, and equal
start/end times are invalid. Multiple periods per day are supported.
Identical periods are deduplicated, and overlapping periods are interpreted
as a union, producing one continuous on-request, including across the
Sunday-to-Monday week boundary.

An edit affects only the selected weekday and immediately re-evaluates the
schedule. An explicit copy action replaces the complete period sets of
selected weekdays. Period activity follows local wall-clock membership across
clock changes: skipped times do not trigger catch-up, and repeated times are
evaluated as local times, not by elapsed duration. These semantics are
recorded in [ADR-0001](adr/0001-weekly-schedule-semantics.md).

## Equipment and sources

| Equipment | Available information | Status |
| --- | --- | --- |
| Pump | DAB VS 16/150 EVO, code 60182216H; label: 230 V~, 50 Hz, P1 41 W, I 0.19 A, 1.5 µF, IP44, TF 110, S1, Class F. | Transcribed from the pump label. The [DAB VS page](https://www.dabpumps.com/en_en/products/catalog/va/vs#Download) identifies the family as domestic-hot-water circulators. |
| Pump technical sheet | [DAB's sheet](https://www.dabpumps.com/content/dam/dabpumps-dam/products/dab/eng_master/circulators/vs/documentation/mkt-documentation/technical-sheet/vs_dab_technical_sheet_eng_50250007.pdf) lists VS 16/150 **M** at 230 V, 50 Hz, 41 W, 0.19 A and 1.5 µF. | The values match the label, but equivalence of the M and EVO variants has not been established. |
| Controller | Opta WiFi AFX00002; four normally-open relay outputs; 12–24 V DC supply. | [Opta datasheet](https://docs.arduino.cc/resources/datasheets/AFX00001-AFX00002-AFX00003-datasheet.pdf). |
| Power supply | Finder 78.12.1.230.2482, reported as 24 V DC, 0.5 A output. | Proposed; model, rating, protection and installation still require confirmation. |
| Pump-circuit protection | Hager MJN 506A, reported as C6, 6 A and bipolar; the electrician refers to the existing pump switch as bipolar. | Reported, not independently verified here; confirm exact device, poles, condition and circuit. |
| Upstream protection | AVE 53222Nx16, reported as C16, 30 mA. | Reported in the supplied architecture; identity, role and adequacy require confirmation. |
| Enclosure | The supplied architecture reports three free modules and proposes an additional enclosure for the Opta and power supply. | Site dimensions, clearances and enclosure suitability require confirmation. |

## Electrician's proposed approach

In the owner's account, the electrician proposed using an Opta relay to
switch the pump's 230 V circuit directly, with the Opta supplied by the
Finder power supply. The electrician stated that the existing 6 A pump
breaker protects the proposed arrangement; an additional DIN fuse or
breaker for the power supply was presented as optional. They also suggested
an optional manual switch to operate the pump if the Arduino has a problem.
The supplied sketch shows a proposed manual bypass of the Opta relay.

On 21 December 2026, the owner documented the electrician's proposal in
written form. According to that account, the phase from the left side of
the existing two-pole pump isolator would be disconnected and rerouted to
both the Opta relay input and the Finder 230 V supply input. The right-side
neutral conductor would remain the pump neutral and also feed the Finder
neutral input. The pump would remain on the same 6 A protected circuit.
The account proposes an optional manual switch at the Opta output to bypass
the relay for manual operation.

This was not an on-site inspection report and did not establish that the
proposed arrangement was installed or commissioned. The owner-provided
sketches and account remain to be reconciled with the actual devices,
terminals, pole arrangement, conductor identities and circuit condition.

This records professional advice on the proposed arrangement, not a
completed installation or a blanket approval of the supplied terminal-by-
terminal diagram. The account does not document measurements of motor
starting current, a motor-specific relay suitability check, or the detailed
design of the bypass and protection. These remain to be confirmed with the
electrician for the actual installation. The nameplate's 0.19 A running
current alone does not establish relay suitability for motor starting and
the expected switching duty.

The Opta datasheet lists 10 A at 250 VAC and separate AC1/AC15 load ratings;
these figures alone do not prove compatibility with this pump's motor load.
It states that the relay outputs need external short-circuit protection.
The [DAB instruction manual](https://www.dabpumps.com/content/dam/dabpumps-dam/products/dab/eng_master/circulators/vs/documentation/r-d-documentation/instruction-manual/vs_dab_instruction_manual_printed_version_multi_60178539.pdf)
requires installation, electrical connection and commissioning by
specialised personnel and specifies a two-pole mains switch with at least
3 mm contact opening. The electrician must determine how these requirements
apply on site. An automatic relay or manual bypass is not, by itself,
established as protective isolation.

## Open decisions and verification

Use the [electrician's checklist](electrician-checklist.md) to document the
site assessment, motor switching and protection, manual operation, enclosure,
failure behavior, and final inspection. A heating professional must also
confirm operating restrictions and hot-water system requirements.
Use the [implementation and verification](implementation-and-verification.md)
record for the handoff, acceptance matrix and test evidence requirements.

A normally-open relay opens when its coil is de-energized **if the contacts
operate correctly**. It does not ensure the pump is off during every
output fault, welded-contact fault or manual bypass. Failure and recovery
behavior is recorded in [ADR-0003](adr/0003-failure-and-recovery.md):

- No operating restriction or additional continuous-run limit is established.
- The control defaults OFF when a valid schedule or trusted switching state
  is unavailable.
- At boot, the schedule and clock are retained and trusted only when schedule
  integrity checks pass and the clock is plausible or has been confirmed by the
  owner. Otherwise the pump remains OFF with a clock or status fault.
- The weekly schedule resumes automatically after first boot with valid
  schedule and clock state. No explicit owner recovery action is required.
- A manual override is not retained or restored across power loss.
- Wireless loss leaves the Opta schedule operating locally. The GIGA shows
  stale/Unknown status after five seconds without a valid reply and retries.
- Missing or implausibly invalid RTC time disables schedule activity until a
  valid owner-confirmed time is available. The owner-confirmed clock is
  authoritative; the system does not assume an external time source.
- Switching/control faults leave the last relay command unchanged and report a
  communication or switching fault. The design does not use a watchdog or TCP
  heartbeat to prove relay health.
- The two-pole protective isolator remains a mandatory independent boundary;
  a relay or bypass is not a substitute.
- A **maintenance bypass** may be used only when professionally approved and
  kept separate from schedule and **manual override** behavior. It disables
  schedule and override relay commands and must be explicitly acknowledged
  after physical removal.
- A relay command or indication is not required to have independent
  pump-operation feedback.
