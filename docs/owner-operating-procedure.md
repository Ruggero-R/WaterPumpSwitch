# Owner operating procedure

This procedure is for an owner using the completed, professionally approved
installed system. It is not an electrical work instruction or permission to
install, alter or energize mains equipment.

## Normal use

- Read the GIGA primary status first:
  - **ON** means the acknowledged relay command is ON.
  - **OFF** means the acknowledged relay command is OFF.
  - **Unknown** means no current valid status is available.
  - **Bypass** means a maintenance bypass is active or removal is pending.
- ON and OFF are relay commands, not proof that the pump is operating.
- Use the touchscreen schedule or a confirmed temporary manual override for
  normal control. Confirm the shown result before relying on a requested state.
- The Opta continues local schedule control when the GIGA is unavailable.
- Do not infer pump operation from a relay command, Wi-Fi connection or status
  heartbeat.

## Protective isolation

- Before inspecting, cleaning or working near the pump, controller or mains
  wiring, turn off the independent two-pole protective isolator and follow
  the professional isolation procedure for the installation.
- Confirm isolation locally at the worksite before work. The relay and a
  maintenance bypass are not protective isolation.
- Keep isolation and enclosure covers in place during normal operation.
- Do not remove, bypass or defeat protective devices. Only a qualified
  professional may approve or change the electrical arrangement.

## Maintenance bypass

- A maintenance bypass may be used only when it was professionally approved
  and its physical state is visible to the GIGA.
- Activating or releasing the physical bypass must follow the approved
  procedure. Do not use the bypass as a substitute for protective isolation.
- While **Maintenance bypass: Active** is shown, normal schedule and manual
  override relay commands are inhibited.
- After physically removing the bypass, the GIGA must show
  **BYPASS REMOVED - ACKNOWLEDGE** and the owner must select
  **ACK REMOVAL** before normal control resumes.
- Do not touch or alter bypass wiring. Record bypass use and its reason in
  the operating or maintenance log.

## Stale status

- After five seconds without a valid GIGA reply, status becomes
  **Stale/Unknown**. Do not read the retained display value as current status.
- Check Wi-Fi and controller status using the detail view and the
  troubleshooting procedure. Communication loss does not itself change the
  Opta's local schedule evaluation.
- Do not issue another write if a previous result is unconfirmed. Re-read the
  accepted state first.
- A stale or unknown display does not establish pump operation or prove that
  the pump is safe to approach.

## Fault response

- Stop relying on automatic control if the GIGA reports an active fault,
  repeated Stale status, an invalid trusted clock, a switching fault or
  communication loss.
- Use the independent protective isolator before local inspection or
  intervention.
- Do not assume a relay command, normally-open contact or software watchdog
  guarantees OFF or pump health. Welded contacts and active bypasses require
  professional inspection.
- Record the date, time, displayed status and any observed relay-command
  change. Retain serial or validation evidence without claiming pump-operation
  confirmation unless independent evidence exists.
- Restore normal control only after the cause is understood and the relevant
  professional or owner recovery steps are complete. Remove and acknowledge
  maintenance bypass state explicitly.
