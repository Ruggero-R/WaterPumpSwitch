# WaterPumpSwitch development

The Opta is the designated local control authority and TCP server.
For this router experiment, both boards join the same Wi-Fi network; the GIGA
is the TCP client and polls Opta status once per second.
The GIGA shows the Opta's acknowledged relay command on the Display Shield and
over serial; stale or unknown status is not pump-operation confirmation. The
GIGA connects to `192.168.1.50` on TCP port `8080`; the router must reserve
that address for the Opta. After a wireless disconnect both boards retry.
This is a test of a router-based alternative to the provisional direct-Wi-Fi
topology in ADR-0002, not a decision to replace it permanently.

## Router experiment

Use the router as a separate local network; internet or an ADSL connection is
not required. Both boards need the same 2.4 GHz SSID and password in the local
`arduino_secrets.h`. Leave DHCP enabled. The TCP control protocol does not
authenticate clients, so do not expose this network to untrusted devices or
the internet.

1. With the pump and mains safely disconnected, upload the Opta sketch and
   monitor its USB serial port at 115200 baud. It reports its DHCP address
   when connected, or reports failed attempts and retries.
2. In the router's DHCP settings, reserve `192.168.1.50` for the Opta. On
   the Telecom Italia ADSL2+ Wi-Fi N Technicolor, the manual calls this
   **Pre-assegnazione IP LAN**: select the connected Opta, set **Assegna IP**
   to `192.168.1.50`, enable **Assegna**, and save. Check the actual dashboard
   before changing settings; similar modem models may differ.
3. Restart the Opta so it obtains the reserved address. Verify its serial
   output says `192.168.1.50` before proceeding. The GIGA cannot connect
   until the address matches. If another device uses that address, choose an
   unused address in the router's subnet, reserve it, and change
   `opta_address` in `libraries/WaterPumpControl/src/boards/NetworkConfig.h`
   before building the GIGA.
4. Upload the GIGA sketch and verify that it reports Live. Check router-loss
   and restoration before measuring range; this experiment still requires
   the documented soak, reply-rate and recovery tests.

The router must allow communication between its Wi-Fi clients. The Opta
continues evaluating local control while a connection attempt is in progress;
router power loss makes the GIGA status stale, not a pump-operation reading.

## Touchscreen

Use the GIGA Display Shield in landscape orientation with the USB connector on
the right. The touchscreen uses an Italian, high-contrast 800 × 480 layout.

The home screen shows the Opta connection and clock at the top. The status
card shows the last acknowledged relay command and when it is scheduled to
change (**fino alle**) or when an active manual override expires. Values marked
`?` are not current. **Confermato Opta** confirms the relay command, not pump
operation; the pump has its own confirmation label.

The arrow at the top left of a screen goes back.

Choose **Programmazione** to read a weekday from the Opta. Days are shown
Monday through Sunday. Tap a period to select it and tap it again to edit it.
Use the **Inizio** and **Fine** tabs for the two steps. **Applica** stages the
change; it does not send it to the Opta.
**Aggiungi** adds a period and
**Rimuovi** removes the selected one; **Salva** replaces that day's complete set
only after confirmation. **Copia...** opens the destination days, and
**Sostituisci** on that screen replaces their complete sets.
**Rileggi** discards unsaved changes. If no valid schedule can be
read, the display warns before offering to initialize one; initialization can
replace unavailable retained data. A lost connection requires a fresh read
before further editing.

Tap the clock on the home screen to enter local date and time in the **Data**
and **Ora** tabs, then choose **Verifica orologio** to review the value before
confirming. The displayed entry is not automatically synchronized. A blue
banner indicates that a request is in progress, green confirms a successful
response, and red reports errors. An
accepted schedule change cancels an active override; saving the already
accepted schedule leaves that override active. Rejections show a concise
reason. If a result is unconfirmed, check the accepted state before retrying;
writes are not automatically retried.

Choose **Manuale** to request a temporary ON or OFF state. Duration can be
selected from 5 minutes through 24 hours in 5-minute increments, with
shortcuts for 30 minutes and 1, 2, or 4 hours and a one-hour default.
Alternatively, choose **Ora di fine** to select a local end time. **Verifica
ON** or **Verifica OFF** asks the Opta for the end date and time before
confirmation. When replacing an active override, review the current and
new requests side by side. **Torna a programmazione** cancels the active
override. Duration expires by elapsed time, while an end-time override
expires when the local clock reaches or passes its resolved end. Overrides
are volatile and are discarded on Opta restart. The touchscreen and status
output do not provide a maintenance bypass command.
Maintenance-bypass state may be supplied only from a professionally approved
physical feedback interface. Physical removal changes the state to
removal-pending, and only an explicit GIGA acknowledgement resumes normal
control. This prototype does not establish the physical feedback interface or
claim electrical commissioning.
For bench hardware testing only, hold the Opta **USER** button for five seconds
to activate bypass feedback. Release it to enter removal-pending state; normal
control resumes only after GIGA acknowledgement.

## Serial console

The GIGA serial console accepts newline-terminated version-2 schedule requests.
For example, replace Monday's complete period set with two periods:

```json
{"v":2,"type":"schedule_edit","weekday":1,"periods":[["08:00","09:00"],["21:00","23:00"]]}
```

Weekdays use `0` for Sunday through `6` for Saturday. Each weekday supports up
to four unique periods; identical entries are deduplicated. A period includes
its start and excludes its end. An end earlier than the start means the
following weekday, including Sunday-to-Monday; equal start and end times are
rejected. `24:00` is allowed as an end time, but `00:00` to `24:00` is not
accepted as a single period. Overlapping periods request one continuous union.
An empty `periods` array clears that weekday.

Copy Monday's complete set to Tuesday and Wednesday explicitly:

```json
{"v":2,"type":"schedule_copy","source_weekday":1,"target_weekdays":[2,3]}
```

The GIGA shows `Applying` until the Opta responds. The Opta validates the
complete edit and reports `Applied` only after accepting it. An actual
accepted schedule change cancels an active manual override, while a no-op
save preserves it. A rejection includes a concise reason; rejected or
incomplete requests do not partially change accepted state. If an
acknowledgement is lost after a request is processed, its result is
unconfirmed; read accepted state before retrying. The Opta retains changed
schedule data and reevaluates the current relay command before acknowledging.

The Opta also accepts a read-only request for a weekday:

```json
{"v":2,"type":"get_schedule","weekday":1}
```

Its `schedule_day` response contains the weekday, a `configured` flag, and
the accepted `periods`. An unconfigured schedule is not evidence that a
previous schedule was empty. Invalid requests receive a rejected response.

An owner-confirmed local wall-clock correction is sent as a version-2
`confirm_time` frame. The GIGA reports `Applied` only after an Opta
`confirm_time_ack` response, `Rejected` for a rejected correction, or
`Unconfirmed` after five seconds without an acknowledgement. It may later
accept a late acknowledgement but never retries automatically. Status output
also shows trusted/untrusted clock state and the next local ON/OFF transition
or "No scheduled transition", without a countdown.

The touchscreen first asks the Opta to resolve a preview against its current
trusted local clock. For example:

```json
{"v":2,"type":"preview_override","mode":"ON","kind":"DURATION","minutes":60,"expected_year":2026,"expected_month":12,"expected_day":29,"expected_minute":540}
```

The Opta replies with `override_preview` and the resolved local end. Only after
the owner confirms does the GIGA send `manual_override`, including both the
previewed end and the clock minute used to calculate it. A changed clock or a
different resolved end rejects the apply request, leaving any active override
unchanged.

`mode` is `ON` or `OFF`. `kind` is `DURATION` with `minutes` in 5-minute
increments from 5 through 1440, or `END_TIME` with `end_minute` from 0 through
1439. An end-time request resolves to the next occurrence strictly after the
current local minute. Duration previews use the Opta's local clock plus the
selected elapsed duration, and the override itself expires using elapsed
time. `cancel_override` clears an active override. Apply and cancel operations
receive an `override_ack`; a rejection leaves the active override unchanged.
End-time expiry follows local wall-clock comparisons: a skipped end time
expires on the first later local-time observation, and a repeated time
expires at its first crossing. The owner remains responsible for daylight-
saving clock corrections.

The current Opta sketch is connected to the native control core and retained
schedule data, but relay and pump hardware integration is not established.
Do not treat the sketches as a working pump controller.

## Set up a computer

1. Install Git and [Arduino CLI 1.3.1](https://github.com/arduino/arduino-cli/releases/tag/v1.3.1).
   Download the Windows 64-bit, Linux 64-bit, or macOS ARM64 archive for your
   computer. Extract it and put `arduino-cli` (`arduino-cli.exe` on Windows)
   on your `PATH`. Open a new terminal and check:

   ```sh
   git --version
   arduino-cli version
   ```

   The profiles do not install or pin the CLI itself. Use 1.3.1 as the
   baseline; changing it requires rechecking the workflow.
2. Clone the repository, keeping `WaterPumpSwitch` as the folder name:

   ```sh
   git clone https://github.com/Ruggero-R/WaterPumpSwitch.git WaterPumpSwitch
   cd WaterPumpSwitch
   arduino-cli core update-index
   ```

   Open this folder in VS Code and use its integrated terminal, or use a
   regular terminal. No container or editor extension is required.
3. Copy `arduino_secrets.h.example` to the ignored `arduino_secrets.h` in the
   repository root and replace its placeholders. Both sketches use this file;
   builds fail if it is missing. Never commit the local header or credentials.
4. Compile each sketch using its profile as shown below. The first profile
   build downloads its pinned core and tools, so it needs an internet connection
   and can take longer. The CLI caches these dependencies locally.

On Apple Silicon, the CLI has a native ARM64 download, but the Mbed core's
compiler package is for Intel macOS. Rosetta 2 may be required; macOS can
prompt to install it, or it can be installed with
`softwareupdate --install-rosetta`. This combination still needs verification
on the target Mac.

## Build profiles

The checked-in profiles use Arduino CLI 1.3.1 and Arduino Mbed 4.6.0. Their
exact board identifiers are:

| Profile | FQBN |
| --- | --- |
| `opta` | `arduino:mbed_opta:opta:split=100_0,target_core=cm7,security=none` |
| `giga` | `arduino:mbed_giga:giga:split=100_0,target_core=cm7,security=none` |

Each sketch has its own `sketch.yaml` profile selecting Arduino Mbed 4.6.0
and the M7 main core:

| Profile | Board | Flash split |
| --- | --- | --- |
| `opta` | Opta WiFi | 2 MB M7 |
| `giga` | GIGA R1 WiFi | 2 MB M7, M4 in SDRAM |

Build from the repository root:

```sh
arduino-cli compile --profile opta sketches/Opta
arduino-cli compile --profile giga sketches/Giga
```

Each sketch folder contains its board-specific `.ino` file. Both profiles
reference the repository-local `libraries/WaterPumpControl` library directly;
Arduino CLI 1.3.0 or later is required for local profile libraries.

Profile builds use their pinned platforms and declared libraries rather than
globally installed ones. When firmware adds an indexed library, add its exact
version to the relevant profile, including any needed transitive libraries,
and commit the profile change. Upgrade the CLI, core, or library versions
deliberately and rebuild and retest both affected targets. The Mbed version is
a prototype baseline, not a permanent core choice.

## Software test seam

The shared library keeps control decisions in
[`control`](libraries/WaterPumpControl/src/control) and wire replies in
[`protocol`](libraries/WaterPumpControl/src/protocol). The Opta owns the
schedule and clock; its [retained storage module](sketches/Opta/RetainedStorage.h)
handles flash records and legacy recovery. The Opta hosts the TCP server.
The GIGA polls it once per second and sends schedule requests over the
same link. Losing the link does not stop the Opta's local schedule evaluation.
Each decision exposes
pump-operation confirmation separately from its relay command and remains
`unconfirmed`; the core cannot prove that a command operated the pump.

The GIGA touchscreen registers each touch target as it draws the corresponding
control. Native tests run the same GIGA sketch with display and touch fakes.

Run the host-native Unity tests from the repository root:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

CMake 3.14 or newer is required. CMake fetches Unity v2.7.0 at the pinned
commit `b6763fbd9cedfacaa89e2ad9fd00d615a234e355`; the first configure
therefore requires network access. The native tests cover representative schedule
boundaries, override precedence, rejected-request state preservation, and
explicit fail-off statuses when clock or persisted state is unavailable. The
core accepts time and state snapshots as inputs so tests need no board, RTC, or
storage hardware.

Issue 12 establishes a host-runnable C++ control core with thin Opta and GIGA
hardware adapters. Native Unity tests exercise control decisions without an
Arduino board, pump, relay, Wi-Fi network, or mains connection. Test-only
controlled clock and persisted-state setup may be used for boundary cases.

The native test suite is the first validation level. It must keep these concepts
separate:

- the schedule request,
- the relay command, and
- pump-operation confirmation, which may only come from independent evidence
  and is not planned as a permanent sensor.

Once the native test runner is present, run it from the repository root with
its documented command. A board compile is separate from a board runtime smoke
test: compile both firmware targets with the profiles above, then run a board
smoke test on the real devices only with the pump and mains safely disconnected.
Real-board and direct-Wi-Fi validation do not establish electrical safety.

## USB upload and serial monitoring

Upload replaces the board's existing firmware. Only upload with permission to
do so on a safely isolated bench setup; do not connect or energize the pump
for development tests. Software builds and USB tests do not establish
electrical safety or confirm pump operation.

Connect one intended board with a USB data cable and identify its serial port:

```sh
arduino-cli board list
```

Ports are computer-specific, such as `COM3` on Windows, `/dev/ttyACM0` on
Ubuntu, or `/dev/cu.usbmodem...` on macOS. Replace `PORT` below with the
actual port:

```sh
arduino-cli compile --profile opta --upload --port PORT sketches/Opta
# Or, for the GIGA:
arduino-cli compile --profile giga --upload --port PORT sketches/Giga
arduino-cli monitor --port PORT --config baudrate=115200
```

With both boards running, the GIGA serial monitor reports
`Communication: Live` after a valid response. If responses stop, it reports
`Stale` after five seconds and retains the last acknowledged command; it
returns to `Live` after a valid response. Reconnection time can exceed the
five-second maximum backoff because Wi-Fi and TCP connection attempts also
take time.

### Maintenance-bypass hardware smoke test

With both boards uploaded and connected, hold the Opta **USER** button for at
least five seconds to activate the bench bypass state. The GIGA should show
`Maintenance bypass: Active` and `MAINTENANCE BYPASS` in the home detail view.
Release the USER button to enter removal-pending; the GIGA should show
`BYPASS REMOVED - ACKNOWLEDGE` and offer **ACK REMOVAL**. Tap **ACK REMOVAL**
to resume normal schedule control. The GIGA serial status should report
`Maintenance bypass: None` after acknowledgement.

Use the baud rate expected by the firmware; serial output requires a sketch
that initializes and writes to the serial interface. Stop the monitor before
uploading again. Keep only the intended target connected while uploading,
especially if several identical boards are present. Upload uses DFU and the
board can disconnect and reappear during the transition; check the port again
afterward. If `board list` shows an unknown board, identify the port from the
operating system and select the target with the profile.

If the board is not detected, check the data cable, power and operating
system's device list. On Windows, check Device Manager and Arduino's board
driver guidance. On macOS, check the `/dev/cu.*` device list and any system
security prompts. On Ubuntu, check access to the serial device and the USB
device in DFU/bootloader mode: serial group membership alone may not grant DFU
access. Ask an administrator to configure appropriately scoped udev
permissions when needed, then reconnect the board. Avoid running the IDE or
CLI as root. If upload fails, close other serial applications, check the
selected board and port, and consult the board's bootloader recovery
instructions before retrying.

On Ubuntu, `ls -l /dev/ttyACM0` shows the serial device's group; replace the
path with the actual port. If that group is `dialout`, a local administrator
can add your user with `sudo usermod -aG dialout "$USER"`; log out and back in
before retrying. Do not assume this also grants DFU access. For a local
graphical login, an administrator can instead configure narrowly scoped udev
rules for the Mbed 4.6.0 DFU IDs in `/etc/udev/rules.d/99-water-pump-arduino.rules`:

```udev
SUBSYSTEM=="usb", ATTR{idVendor}=="2341", ATTR{idProduct}=="0364", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="2341", ATTR{idProduct}=="0366", TAG+="uaccess"
```

Run `sudo udevadm control --reload-rules` and reconnect the board. These rules
grant access to active local sessions and do not cover every host or
remote-login setup; check the actual DFU device and system permissions if
access still fails. They have not been verified on hardware.

Do not commit Wi-Fi passwords or other secrets. Firmware credential handling
uses a gitignored local configuration and a committed non-secret template.
Generate or refresh the local secrets header before the build; the build must
fail or make the board compile unusable if required credentials are absent.

Hardware uploads, serial monitoring, and setup on Windows and macOS must be
verified on those systems; they are not established by a Linux build.
