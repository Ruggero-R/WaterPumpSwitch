# Implementation and verification

This document defines the implementation handoff and acceptance evidence for
the hot-water recirculation control system. It is an internal home-project
record, not a professional, signed or legally binding certification.

## Implementation handoff

The implementation handoff contains:

- Arduino source and configuration for the Opta and GIGA.
- The retained schedule format and integrity validation.
- The direct Wi-Fi and TCP protocol.
- Retry, timeout and stale-status behavior.
- Build and configuration instructions sufficient to reproduce the software.
- Test source, test reports and relevant logs.
- The owner-maintained wiring and commissioning record.
- Photographs and diagrams of the actual installed arrangement.
- An unresolved-risk register.
- An owner operating procedure, including protective isolation and the
  maintenance bypass.

### Issue 12 firmware test and build seam

The foundation for software validation is a host-runnable C++ control core
with thin Opta and GIGA hardware adapters. Unity runs the native test suite
on a development host; it does not require an Arduino board, relay, pump,
Wi-Fi network, or mains connection.

The core and test seam distinguish:

- the weekly-schedule request,
- the relay command issued by the Opta, and
- pump-operation confirmation, which the control core may not infer from a
  relay command, TCP reply, watchdog, or software heartbeat.

The `sketch.yaml` profile in each board's sketch folder provides reproducible
Opta or GIGA build configuration. Their exact core and board details are build
inputs, not implicit proof of board behavior. Library or core changes must be
deliberate and tested against both targets.

Board validation is separate from the host test suite. Issue 12 establishes
the native seam and reproducible builds; real-board compilation, pump-free
runtime smoke testing, and direct-Wi-Fi integration occur after the foundation
works. A board smoke test must not energize or connect the pump.

## Validation levels

The following levels are independent; passing software tests does not prove
electrical safety or physical pump behavior.

### Software tests

Software tests run through the native control core and thin adapters. Unity
tests cover external behavior and state transitions without implementing
hardware details as test expectations. Controlled clock and persisted-state
setup provide schedule, first-boot, invalid-state, override, and recovery
cases.

Cover schedule membership and transitions, overnight and Sunday-to-Monday
periods, deduplication, overlapping periods, edits and copies, skipped and
repeated local times, daylight-saving behavior, schedule integrity,
retained state, invalid clocks, manual overrides and maintenance-bypass state.
Clock tests also cover the 2026–2100 calendar range, regression against the
integrity-protected last trusted timestamp, missing or corrupt trust state,
owner confirmation, and immediate schedule reevaluation after an acknowledged
correction without catch-up.

Tests distinguish schedule request, relay command and pump-operation
confirmation. The implementation does not plan a permanent operation or flow
sensor.

### Direct-Wi-Fi integration test

The bench or installed communication link is tested without the home router.
The practical acceptance target is:

- an 8-hour continuous soak;
- 100 command/reply pairs;
- at least 95% valid replies;
- 10 disconnect or power-recovery cycles; and
- announce Stale within 30 seconds after communication becomes unavailable.

The GIGA may mark status stale/Unknown after five seconds as specified by
ADR-0003. Switching and communication faults leave the last relay command
unchanged and report a fault. The test must record whether this command was
actually issued or only remembered by the controller.

The 30-second limit applies to announcing Stale, not to recovering from Stale
back to Live. It does not require the relay to change merely because the GIGA
becomes unavailable.

#### Issue 13 status exchange

The Opta is the direct-Wi-Fi access point at `192.168.4.1` and TCP server on
port `8080`; the GIGA is the station and TCP client. The GIGA requests status
once per second using versioned newline-delimited JSON:

```json
{"v":1,"type":"get_status"}
```

The protocol permits a response such as:

```json
{"v":1,"relay_command":"ON"}
```

`relay_command` may also be `"OFF"`. The current Opta sketch always reports
the placeholder `OFF`; it is not connected to the control core or a physical
relay. Only a complete version-1 response with one of these values is valid.
A TCP connection, heartbeat, malformed frame, unsupported version or
incomplete response does not refresh status freshness.

The GIGA measures freshness with its own monotonic elapsed timer. It displays
Unknown until the first valid response, then Live while valid responses arrive.
After 5,000 ms without a valid response, it marks communication Stale and
retains the last acknowledged relay command as stale. If the connection remains
silent, it closes and reconnects at the stale threshold, using bounded backoff
starting at one second and capped at five seconds. This cap applies to the
delay between attempts, not their execution time or the total recovery time.
Communication returns to Live only after a valid response.

This exchange is status-only: GIGA polling and retries do not send schedule or
relay-control commands. The intended local schedule and relay control are not
yet integrated into the Opta sketch. Displayed status is not pump-operation
confirmation. Wi-Fi security and credential provisioning are outside this issue.

Issue 13 software verification covers valid and invalid frames, startup
Unknown, the five-second stale transition, recovery to Live, and unchanged
control-core decisions during communication loss. On isolated boards, an Opta
firmware re-upload caused the GIGA to report Stale while retaining OFF, then
return to Live automatically. This restart test did not verify physical relay
or pump operation, a full power cycle, the eight-hour soak, or the remaining
integration acceptance targets.

#### Router connectivity and Opta discovery

Both boards join the house modem as DHCP Wi-Fi clients and the GIGA discovers
the Opta from its UDP announcement (port `8081`, every 2 s) before connecting
to TCP port `8080`; see [ADR 0005](./adr/0005-router-connectivity-and-opta-discovery.md).
Native tests cover the Opta announcement, the GIGA connecting only after a
matching announcement, ignored malformed announcements, and rediscovery at a
new address after Stale.

On isolated boards with the pump disconnected:

- The GIGA discovered the Opta and reported Live, so the modem passes
  broadcasts between its Wi-Fi clients.
- Power-cycling the modem made the GIGA Stale. The Opta rejoined at a
  different address and the GIGA discovered it and returned to Live without
  reflashing. The GIGA went Live about 30 s after the Opta rejoined, probably
  its own Wi-Fi retry backoff.
- Rebooting the GIGA alone rediscovered the Opta.
- A one-hour passive soak showed 61 Live status lines, no Opta Wi-Fi
  disconnects, and one 2.4 s Stale event that recovered without
  rediscovery. The 16:00 schedule change reached the GIGA while it stayed Live.

Not yet verified: the eight-hour soak, the Opta's control-loop timing while an
announcement is in flight, physical relay or pump operation, and GIGA
behavior when the modem drops broadcasts or isolates clients.

### Issue 14 trusted retained-schedule recovery

The Opta boot path starts OFF and restores only a valid retained schedule slot.
Retained slots use a version and checksum; the newest valid of the two slots is
selected, and corrupt, missing, unsupported, or invalid slots leave recovery
faulted. Manual override state is not written to retained state.

The Opta and GIGA use status protocol v2 for boot-recovery and switching-fault
reporting:

```json
{"v":2,"relay_command":"OFF","fault":"CLOCK_UNAVAILABLE","switching_fault":"NONE","pump_operation":"UNCONFIRMED"}
```

`relay_command`, the recovery `fault`, `switching_fault`, and
`pump_operation` are independent fields. `switching_fault` is `NONE` or
`ACTIVE`; this prototype supports software injection at the control seam, not
physical relay feedback or hardware fault detection. The available recovery
fault values distinguish missing persisted state, unavailable or invalid
clock state, and invalid persisted schedule state. Update Opta and GIGA
firmware together because older GIGA firmware rejects unknown status fields.
A confirmed local time request may use:

```json
{"v":2,"type":"confirm_time","year":2026,"month":12,"day":28,"weekday":1,"minute":550}
```

Native tests must cover valid and corrupt retained slots, clock calendar/range
and regression checks, missing or corrupt last-trusted-time state, explicit
owner confirmation, v2 parsing, correction acknowledgement ordering, and
sketch boot status. GIGA result handling must distinguish rejection from an
unconfirmed result after five seconds without acknowledgement, accept a late
acknowledgement, and allow only owner-initiated retries. These tests do not
prove RTC hardware behavior or EEPROM wear, retention across real power loss,
or owner-console wiring.

### Issue 15 Opta clock correction and next activity

The GIGA can send an owner-confirmed local wall-clock correction using:

```json
{"v":2,"type":"confirm_time","year":2026,"month":12,"day":28,"weekday":1,"minute":550}
```

The Opta validates the requested calendar value and its relationship to the
integrity-protected retained trusted time. It sends no acknowledgement until
the accepted value has been stored and applied. The acknowledgement is
`APPLIED` or `REJECTED` in a version-2 `confirm_time_ack` response:

```json
{"v":2,"type":"confirm_time_ack","result":"APPLIED"}
```

Status responses include `clock_status` and, when a trusted clock and schedule
exist, the next schedule transition. Transition fields use the next local date,
minute of day, weekday and target relay command:

```json
{"v":2,"relay_command":"OFF","fault":"NONE","pump_operation":"UNCONFIRMED","clock_status":"TRUSTED","next_present":true,"next_year":2026,"next_month":12,"next_day":28,"next_weekday":1,"next_minute":540,"next_relay":"ON"}
```

The GIGA displays `Applied` only after the Opta acknowledgement, `Rejected`
after a rejection, or `Unconfirmed` five seconds after sending with no result.
Late acknowledgements update the result but retries remain owner-initiated.
The GIGA display uses the next local date and time plus `ON` or `OFF`; it does
not display a countdown. It shows no scheduled transition when the trusted
clock or schedule cannot produce one.

#### Issue 15 bench test, 2026-12-28

The Opta and GIGA ran firmware from commit `f53b547` on a pump-free bench.
Both uploads succeeded. The owner confirmed using the host's local time and
power-cycled the Opta during the test.

- The GIGA reported `Applied` for a current-time correction and `Rejected`
  for a 2025 date.
- After the Opta power cycle, a correction one minute before the previously
  accepted time was `Unconfirmed` on the first attempt and `Rejected` on an
  owner-authorized retry. This is consistent with retained regression
  protection but does not independently prove the retained clock is valid:
  storage errors also cause rejection.
- The final current-time correction was `Unconfirmed` on one attempt and
  `Applied` on an owner-authorized retry.
- The GIGA reported communication `Unknown`, not `Live`, with these results.
  Its displayed clock and fault fields were therefore not verified Opta status.

Inspection of that revision identified two communication risks: the GIGA's 128-byte
receive buffer cannot hold a 144-byte v2 status frame reporting
`PERSISTED_STATE_UNAVAILABLE`, and serial clock requests are forwarded without
a newline terminator. The raw Opta status frame was not captured during this
test, so the exact cause of the observed `Unknown` state was not proven.
At that revision the Opta also did not refresh its confirmed clock from the
RTC in `loop()`; schedule progression over time was not established.

Next-transition display, RTC advancement and retention, actual relay operation,
late acknowledgements, the eight-hour soak, 100 command/reply pairs and ten
recovery cycles were not verified. Do not connect or energize the pump based on
these results.

#### Issue 15 follow-up bench test, 2026-12-28

The pump-free boards were reflashed with the subsequent fixes based on
`f53b547`. The GIGA reported `Live`, an unavailable persisted schedule,
`OFF`, and a trusted clock. A current-time correction was acknowledged
`Applied` in 3.21 seconds. One hundred sequential invalid-date corrections
received 100 `Rejected` replies while the GIGA reported `Live`.

During an Opta firmware re-upload, the GIGA reported `Stale` and then `Live`;
the observed interval between those two reports was 24.1 seconds. This was
one software-restart test, not a full power cycle or proof of the complete
30-second recovery target.

Native tests cover longer and fragmented status frames, correction framing,
RTC-driven schedule changes without a connected client, invalid RTC behavior,
and a next transition at midnight. The bench had no valid retained schedule,
so RTC-driven switching and next-transition display were not verified on the
boards. The eight-hour soak, ten power-recovery cycles, physical relay and pump
operation, and electrical safety remain unverified. Do not connect or
energize the pump based on these results.

#### Issue 15 retained-schedule bench test, 2026-12-28

On the pump-free bench, temporary Opta firmware installed a one-minute
schedule after verifying that its entire flash sector was blank. The GIGA
reported the relay command changing from `OFF` to `ON` and back to `OFF`,
with the expected next transition dates and times.

The retained schedule and trusted clock recovered after ten full Opta power
cycles. In nine monitored cycles, the GIGA returned to `Live` with `OFF`,
no recovery fault, a trusted clock, and the expected retained transition.
The first cycle's stale duration was not measured.

For the nine monitored cycles, the reported `Stale`-to-`Live` recovery
interval was 26.4–39.5 seconds. These intervals include time when the Opta was
intentionally powered off; the monitor did not independently measure the time
from power restoration to `Live`. They do not measure the separate
Stale-announcement criterion.

After testing, the temporary firmware erased and verified the test sector as
blank. Normal Opta firmware was restored, and the GIGA reported `Live`, `OFF`,
an unavailable persisted schedule, and no scheduled transition.

The eight-hour soak was not run. Relay-command status does not establish
physical relay or pump operation, and these tests do not establish electrical
safety. Do not connect or energize the pump based on these results.

### Issue 16 weekly-schedule editor implementation

The GIGA serial JSON path can replace one weekday's complete period set or
explicitly copy a source weekday's complete set to selected weekdays. Each
weekday accepts up to four unique periods; identical periods are deduplicated.
Periods include the start and exclude the end, support overnight and
Sunday-to-Monday wrap, and reject equal start/end times. Overlap membership and
next-transition reporting use the union of all active periods. See the
repository README for request examples.

The Opta validates the whole request before changing the accepted schedule,
retains and verifies accepted schedule data, reevaluates the current relay
command, then acknowledges `APPLIED`. Invalid or failed writes receive
`REJECTED` and do not change the in-memory accepted schedule. Native tests
cover schedule membership, overlap boundaries, deduplication, edits, copies,
retained checksums and both sketch protocol paths.

An accepted schedule that differs from the current schedule cancels an active
manual override after the retained write succeeds. A no-op edit or copy
preserves the override, and a rejected edit leaves both accepted states
unchanged. GIGA touchscreen mutations show `Applying` until acknowledgement;
rejections include a concise reason. If the connection drops before an
acknowledgement, the result is unconfirmed and the owner must read accepted
state before retrying.

The two schedule slots occupy separate Opta flash erase sectors. An accepted
replacement is written and verified in the inactive sector while the previous
valid slot remains intact. The retained clock uses a third sector; legacy clock
and single-period schedule data are migrated before the old clock sector can be
reused. The native suite does not exercise flash erase/program behavior or an
interruption during an update, so this recovery behavior still needs pump-free
board validation. Direct-Wi-Fi integration, physical relay operation, pump
operation and electrical safety remain unverified.

#### Touchscreen bench test, 2026-12-29

The Opta and GIGA were uploaded on a bench with the pump and mains disconnected.
The Opta upload initially failed through the serial-by-id path; retrying with
the identified serial port succeeded. The owner calibrated the GIGA Display
Shield touch coordinates and confirmed that Schedule/Home and Clock/Back
navigation worked on the restored application firmware.

The owner added a Tuesday period and copied it to Wednesday on the touchscreen;
both requests displayed Applied. Serial readback verified both changes. The
two affected days were restored, and all seven weekdays matched the recorded
baseline. A touchscreen local-time correction displayed Applied. Following
one Opta power cycle, the owner observed Stale and then Live, a trusted clock,
no recovery fault, and the expected next transition; another complete readback
matched the baseline schedule.

The four native test suites and both board-profile builds passed. These checks
did not establish response-time or soak targets, interrupted flash-write
recovery, every touchscreen edge case, physical relay or pump operation, or
electrical safety. Keep the pump disconnected until the separate commissioning
requirements are met.

### Issue 17 manual overrides

The GIGA touchscreen submits a temporary ON or OFF override only after the
owner reviews the resolved local end and confirms. Replacing an active
override requires confirmation; cancellation clears it and reevaluates the
weekly schedule. Duration overrides expire from the Opta's monotonic elapsed
clock. End-time previews retain the selected local wall-clock minute, even if
a clock correction later skips over it. The override expires at the first
observed local time at or beyond that target. During a repeated hour, the
first occurrence expires the override. The Opta does not use time-zone rules
to normalize previews or distinguish repeated occurrences. Overrides are
volatile and are never included in retained schedule or clock records.

Native tests cover duration limits and elapsed-time rollover, local end-time
resolution and expiry, stale or invalid request rejection, active replacement
and cancellation, status reporting, and override loss on restart. The native
tests do not establish RTC/DST behavior on the Opta, physical relay or pump
operation, or electrical safety.

### Installed-system commissioning

Before energizing or accepting the installed system, all relevant safety
checks must be completed and recorded. The owner-maintained commissioning
record includes the date, actual equipment and terminal observations,
photographs, checklist results, the electrician conversation summary,
measured observations where available, and all open risks.

The record does not claim signed professional certification or legal
compliance. Failed or undocumented checks for protective isolation, motor
and switching-device suitability, circuit protection, enclosure, power
supplies or the maintenance bypass block energizing or acceptance.

At commissioning, observe the pump once with the relay command ON and once
with it OFF after the protective isolator and any bypass design have been
checked. These observations confirm the arrangement at the time of
commissioning; they do not add a permanent pump-operation or flow sensor.

## Acceptance matrix

| Area | Pass condition | Fail condition |
| --- | --- | --- |
| Schedule | Multiple periods per weekday, deduplication, overnight/week-wrap, overlap union, weekday replacement, explicit complete-set copy, and acknowledged retained edits produce the agreed requests. | Wrong membership, partial weekday replacement/copy, missed intended transition or catch-up. |
| Clock and DST | Valid owner-confirmed local time is in the 2026–2100 range and does not regress from the integrity-protected last trusted time; repeated/skipped times follow ADR-0001. | Missing, invalid, corrupt, or regressed clock trust permits scheduling, or repeated/skipped times create catch-up activity. |
| Clock correction | GIGA reports Applied only after Opta validates, stores, applies, and acknowledges the correction; Opta immediately reevaluates schedule membership. | Correction is reported Applied before acknowledgement, rejection changes the accepted clock, or crossed periods are replayed. |
| Clock correction result | After five seconds without a result, GIGA reports Unconfirmed rather than Applied or Rejected; a late acknowledgement updates the result, and retries are owner-initiated. | Missing acknowledgement is presented as proof of rejection or application, or a retry is sent automatically. |
| Next transition | GIGA shows the next local date/time and ON/OFF state, or clearly shows no scheduled transition; it updates after clock or schedule changes and shows no countdown. | Transition is stale, lacks its target state, or an empty schedule appears to have a next transition. |
| First boot | Valid schedule and trusted clock resume automatically; invalid state remains OFF with a fault. | Schedule resumes with invalid state or remains OFF with valid state. |
| Power loss | Pump defaults OFF; manual overrides are discarded; valid retained schedule resumes when trusted state returns. | Override or invalid schedule is restored. |
| GIGA loss | Opta scheduling continues locally; GIGA shows Unknown before its first valid reply and marks retained status Stale after five seconds without a valid reply. | Link loss disables local scheduling or stale/Unknown status is shown as Live. |
| Switching fault | Last relay command remains unchanged and a fault is reported. | State is silently changed or watchdog/TCP activity is treated as pump proof. |
| Invalid edit | Rejected edit leaves the accepted schedule and active override unchanged. | Rejected edit partially applies or is reported as applied. |
| Manual override | Confirmed replacement, elapsed-duration expiry, local end-time expiry and cancellation restore schedule control; power loss discards the override. | A dismissed replacement changes the active override, an expired override remains active, or power loss restores one. |
| Maintenance bypass | Bypass disables schedule and override relay commands and requires acknowledgement after removal. | Relay commands bypass bypass protection or removal clears it silently. |
| Commissioning | Pump and relay observations, isolation and professional discussion are recorded and no safety risk is open. | Required safety check is failed or undocumented. |

## Evidence retention

Keep test reports, source/configuration records and the commissioning record
in this repository. Record final live observations in a comment on issue
#10. Update the unresolved-risk register rather than deleting or overwriting
it.

Issue 20 software and build evidence is retained under
[`docs/evidence/`](./evidence/). Run
[`scripts/retain-validation-evidence.sh`](../scripts/retain-validation-evidence.sh)
after native or board-profile changes to refresh configuration, build, and
CTest records. Direct-Wi-Fi and commissioning observations must be recorded
separately and must not be inferred from a passing software suite.
