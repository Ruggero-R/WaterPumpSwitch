# Failure and recovery behavior

The Opta defaults OFF whenever trusted schedule and clock state are unavailable.
After a restart, it resumes the weekly schedule only after integrity-valid schedule
data and a plausible, retained or owner-confirmed clock are available. Manual
overrides are not retained across power loss. Wireless loss does not stop the
Opta's local schedule; the GIGA shows stale status after five seconds without a
valid reply. Switching and control faults leave the last relay command unchanged
and report a fault, with no watchdog or TCP heartbeat assumed to prove relay
health. A maintenance bypass disables schedule and manual-override commands and
requires explicit owner acknowledgement after removal.
