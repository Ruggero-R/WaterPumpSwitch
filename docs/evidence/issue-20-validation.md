# Issue 20 validation record

Issue: #20 - Validate the complete control seam and retain evidence

## Summary

The native control, Opta, GIGA, and touchscreen suites cover schedule
boundaries, retained state, clock changes, overrides, stale status, bypass
state, request acknowledgements, and communication-loss behavior. The suites
also distinguish schedule requests, relay commands, and unconfirmed pump
operation.

Passing native tests and board-profile builds do not prove a direct-Wi-Fi soak,
relay switching, pump operation, or electrical safety.

## Software evidence

Run:

```sh
scripts/retain-validation-evidence.sh
```

The script retains configuration and build records in this directory:

- `issue-20-config.txt`
- `issue-20-cmake-configure.log`
- `issue-20-native-build.log`
- `issue-20-native-tests.log`
- `issue-20-native-tests.xml`
- `issue-20-opta-build.log`
- `issue-20-giga-build.log`

## Direct-Wi-Fi soak

The GIGA ran the direct-Wi-Fi soak on 2026-12-29/30 UTC:

- Continuous polling duration: 8 hours, from 2026-12-29 21:07:05 UTC to
  2026-12-30 05:07:05 UTC.
- Command/reply pairs: 100 sent, 100 acknowledged (100%).
- The requests were invalid 2025 clock corrections; each was rejected by the
  Opta. These pairs verified response delivery and rejection, not an accepted
  schedule or clock change.
- The GIGA reported Live throughout the soak, with no Stale or Unknown lines.
- Reported relay command remained OFF; recovery fault was None, clock status
  Trusted, and maintenance bypass None. Pump-operation confirmation remained
  Unconfirmed.

The machine-readable summary and serial capture are
[`issue-20-direct-wifi-soak-20261229-2202.json`](./issue-20-direct-wifi-soak-20261229-2202.json)
and
[`issue-20-direct-wifi-soak-20261229-2202.serial.log`](./issue-20-direct-wifi-soak-20261229-2202.serial.log).
The serial logger captured status output at about one-minute intervals; it
does not provide per-poll timestamps.

Accepted owner actions were also observed in the earlier 2026-12-29
touchscreen bench test documented in
[`implementation-and-verification.md`](../implementation-and-verification.md):
the Opta acknowledged a schedule edit, a complete-set copy, and a clock
correction, and serial readback verified the schedule.

Ten Opta power-recovery cycles were reported completed by the owner during the
interrupted attempt on 2026-12-29. Its partial serial capture recorded
Stale/Live transitions; see
[`issue-20-direct-wifi-soak.serial.log`](./issue-20-direct-wifi-soak.serial.log).
Those cycles were not repeated during the completed uninterrupted soak.
The partial capture records 12 Stale announcements, each 6–23 seconds after
the preceding logged Live status. This supports the requirement to announce
Stale within 30 seconds. A Stale-to-Live recovery interval reached 31 seconds;
recovery duration is distinct from the stale-announcement requirement.

## Acceptance status

| Acceptance item | Status | Evidence or unresolved risk |
| --- | --- | --- |
| Schedule boundaries and retained state | Covered by native tests | Control and Opta suite records |
| Clock changes and manual overrides | Covered by native tests | Control, Opta, and touchscreen suite records |
| Stale status and communication loss | Covered by native tests | Control and GIGA suite records |
| Bypass and switching faults | Bypass and software-injected switching-fault behavior covered by native tests | No physical switching-fault input or relay feedback is present |
| Direct-Wi-Fi 8-hour soak | Passed | Completed 8-hour GIGA run; no Stale or Unknown status reported |
| At least 100 reply pairs | Passed (reply transport/rejection only) | 100 individually logged invalid-clock requests received valid rejection replies |
| At least 95% valid replies | Passed (reply transport/rejection only) | 100/100 valid rejection replies (100%); this does not verify accepted operations |
| 10 disconnect or power-recovery cycles | Owner-confirmed; incomplete retained evidence | Ten Opta cycles confirmed during interrupted attempt; partial serial capture has transitions but no numbered cycle record |
| Announce Stale within 30 seconds | Supported by retained cycle capture | Twelve logged transitions occurred 6–23 seconds after the preceding logged Live status; the uninterrupted soak's about-one-minute snapshots are not precise timing evidence |
| Test reports, configuration, logs | Retained | Evidence files listed above |
| Unresolved risk register | Retained | See below |

## Unresolved risks

1. A Stale-to-Live recovery interval reached 31 seconds; the agreed 30-second
   criterion applies to announcing Stale, not recovering to Live.
2. Ten power-recovery cycles were owner-confirmed, but the partial capture
   does not provide a numbered record for independent verification.
3. Switching-fault behavior is verified only through software injection;
   physical relay feedback and fault detection are not implemented.
4. No permanent pump-operation or flow sensor is implemented; relay commands
   remain unconfirmed operation.
5. Electrical commissioning and professional approval remain incomplete.
