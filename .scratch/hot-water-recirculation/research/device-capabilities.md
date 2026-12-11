# OPTA WiFi and GIGA R1 WiFi device capabilities

Research date: 2026-12-11. Scope: public device and software capabilities, not a tested design.

## Summary

Both boards document compatible 802.11b/g/n Wi-Fi and AP and station modes. An AP on one and station on the other is therefore a **candidate** router-independent topology, not demonstrated interoperability. Both also have BLE, but a working inter-board BLE connection is not established by the sources below. Both have nonvolatile flash; neither flash contents nor an RTC alone establishes a recoverable, correctly running application. Opta's datasheet lists approximately 10 days for its RTC without stating the conditions there; GIGA exposes a VRTC input for an external backup supply.

## Wireless

### Established

- **Opta WiFi AFX00002:** Arduino identifies this SKU as the Wi-Fi variant, with 2.4 GHz 802.11b/g/n and BLE. Its datasheet §5.7 states AP, station and simultaneous AP/STA modes; BLE 4.2 is supported by firmware and 5.1 by hardware (§3.1). [Opta collective datasheet, §§1, 3.1, 5.7](https://docs.arduino.cc/resources/datasheets/AFX00001-AFX00002-AFX00003-datasheet.pdf).
- **GIGA R1 WiFi ABX00063:** its datasheet lists 802.11b/g/n, AP, station and simultaneous AP/STA; it specifies BLE 4.2 via Arduino's stack and 5.x via Cordio. It also describes Classic Bluetooth at the module level, which does not establish a common Classic Bluetooth mode with Opta. [GIGA datasheet, pp. 2 and 10](https://docs.arduino.cc/resources/datasheets/ABX00063-datasheet.pdf).
- Arduino's Mbed WiFi library exposes station `begin` and AP `beginAP`. In the cited revision, `beginAP` uses WPA2 and enables a DHCP server when the 4343W backend is available; both [OPTA](https://github.com/arduino/ArduinoCore-mbed/blob/a7b3f94b985cf08ac0f3bd2932cec2e220f7dcf6/variants/OPTA/defines.txt) and [GIGA](https://github.com/arduino/ArduinoCore-mbed/blob/a7b3f94b985cf08ac0f3bd2932cec2e220f7dcf6/variants/GIGA/defines.txt) variant definitions enable that backend. See the [WiFi implementation](https://github.com/arduino/ArduinoCore-mbed/blob/a7b3f94b985cf08ac0f3bd2932cec2e220f7dcf6/libraries/WiFi/src/WiFi.cpp) and [library board architectures](https://github.com/arduino/ArduinoCore-mbed/blob/a7b3f94b985cf08ac0f3bd2932cec2e220f7dcf6/libraries/WiFi/library.properties). These are source-level capabilities for that revision, not a successful cross-board test.

### Assumptions and unknowns

- Matching radio standards and AP/station roles suggest an AP hosted by either board with the other as station, without a separate router or internet. They do **not** prove association, IP exchange, application communication, security configuration, or reconnection for a particular board-core/firmware combination. Nor do they establish Wi-Fi Direct or ad-hoc mode. Test the chosen versions and both devices together.
- BLE is another candidate, not an established compatible configuration: common BLE version alone does not demonstrate the needed central/peripheral roles, GATT behavior, pairing, or interoperability in the selected libraries and firmware. Test those explicitly.
- Range, wall attenuation, interference, long-term reliability and recovery after either board restarts are not specified for a particular installation. No site or hardware tests were performed.

## Persistent storage

- **Opta:** Arduino specifies 2 MB MCU flash and 16 MB QSPI flash shared between manufacturer's internal use and data logging; RAM is 1 MB. [Opta datasheet §3.1](https://docs.arduino.cc/resources/datasheets/AFX00001-AFX00002-AFX00003-datasheet.pdf). Arduino also documents data logging to an additional USB memory stick on Opta. [Opta USB storage tutorial](https://docs.arduino.cc/tutorials/opta/usb-data-logging/).
- **GIGA:** Arduino specifies 2 MB MCU flash, 16 MB QSPI NOR flash, 1 MB SRAM and 8 MB SDRAM. [GIGA datasheet, pp. 2 and 11](https://docs.arduino.cc/resources/datasheets/ABX00063-datasheet.pdf).
- Flash is nonvolatile storage, unlike ordinary RAM, but application data is not automatically saved: software must write it to an appropriate region and recover it. The capacities are **not** guaranteed free application space. Arduino's [Portenta H7 Mbed flash tutorial](https://docs.arduino.cc/tutorials/portenta-h7/reading-writing-flash-memory/) illustrates persistence across disconnect/reconnect, limited write endurance, erase-block constraints and shared QSPI storage including Wi-Fi firmware. That example is for Portenta, not proof of a ready-to-use partition on either target board. The cited Mbed [WiFi implementation](https://github.com/arduino/ArduinoCore-mbed/blob/a7b3f94b985cf08ac0f3bd2932cec2e220f7dcf6/libraries/WiFi/src/WiFi.cpp) also checks for Wi-Fi firmware in a filesystem.
- Available safe regions, library support, wear, behavior during an interrupted write, recovery after power cycling and firmware updates must be checked for the actual core and storage layout. A power cut during an update must not be assumed atomic or lossless.

## Clock retention

- **Opta:** The [datasheet §3.1](https://docs.arduino.cc/resources/datasheets/AFX00001-AFX00002-AFX00003-datasheet.pdf) lists “RTC ~10 days” and NTP synchronization over Wi-Fi or Ethernet, but does not state the backup duration's charging, temperature, or other conditions in that table. Arduino's [Opta manual, RTC section](https://docs.arduino.cc/tutorials/opta/user-manual/#real-time-clock-rtc) describes the hardware calendar and says time tracking continues as long as RTC power is uninterrupted. Treat the ten-day figure as approximate, not a guaranteed outage duration; establish actual backup conditions and performance before relying on it. NTP synchronization needs a reachable time server; RTC operation itself is not evidence that a network time source is available.
- **GIGA:** The [datasheet, p. 2](https://docs.arduino.cc/resources/datasheets/ABX00063-datasheet.pdf) describes VRTC as powering the RTC while the board is off. Arduino's [GIGA manual, VRTC pin](https://docs.arduino.cc/tutorials/giga-r1-wifi/cheat-sheet/#vrtc-pin) says a coin cell can maintain time when the board is off; its [pinout](https://docs.arduino.cc/resources/pinouts/ABX00063-full-pinout.pdf) says VRTC cannot power the board. This requires an appropriate external backup source; no particular backup duration or unbacked outage retention is established here.
- For either board, verify initial time setting, retained time and accuracy over the required outage, behavior after backup is exhausted, and recovery without network time. Flash can preserve a stored timestamp but does not by itself advance it while unpowered.
