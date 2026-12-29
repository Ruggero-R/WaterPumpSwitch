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

## Acceptance status

| Acceptance item | Status | Evidence or unresolved risk |
| --- | --- | --- |
| Schedule boundaries and retained state | Covered by native tests | Control and Opta suite records |
| Clock changes and manual overrides | Covered by native tests | Control, Opta, and touchscreen suite records |
| Stale status and communication loss | Covered by native tests | Control and GIGA suite records |
| Bypass and switching faults | Bypass covered; switching fault hardware unverified | Last relay-command preservation is covered by native control tests; physical switching remains unverified |
| Direct-Wi-Fi 8-hour soak | Not performed | Requires both boards and a direct-link test session |
| At least 100 reply pairs | Not performed | Requires the direct-link soak |
| At least 95% valid replies | Not performed | Requires the direct-link soak |
| 10 disconnect or power-recovery cycles | Not performed | Requires observed board power recovery |
| Stale state beyond 30 seconds | Not established | Existing bench observations exceeded the target; see unresolved risk |
| Test reports, configuration, logs | Retained | Evidence files listed above |
| Unresolved risk register | Retained | See below |

## Unresolved risks

1. The 8-hour direct-Wi-Fi soak has not been run.
2. The 100-pair reply count and 95% valid-reply threshold are not established.
3. Ten disconnect or power-recovery cycles are not recorded.
4. Recovery to Live may take longer than 30 seconds; no independent post-power
   measurement establishes the target.
5. Physical relay switching and pump operation are unverified.
6. No permanent pump-operation or flow sensor is implemented; relay commands
   remain unconfirmed operation.
7. Electrical commissioning and professional approval remain incomplete.
