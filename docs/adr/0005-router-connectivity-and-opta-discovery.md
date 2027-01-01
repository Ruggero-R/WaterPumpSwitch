# Router connectivity and Opta discovery

The Opta's own Wi-Fi access point had insufficient range, so both boards join
the house modem (an old Telecom Italia/Technicolor ADSL2+ Wi-Fi N) as Wi-Fi
clients over DHCP. This replaces the provisional direct access-point topology
in [ADR 0002](./0002-local-control-ownership.md); control ownership is
unchanged. The Opta remains the TCP server and the GIGA the TCP client.

The GIGA learns the Opta's address from a UDP announcement the Opta broadcasts
every two seconds, not from a fixed address. The modem's DHCP reservations and
pool settings did not survive a modem restart, and the Opta came back at a
different address, leaving the GIGA Stale. A fixed Opta address was rejected
because it could collide with the modem's pool. The announcement is sent only
from the Opta's Wi-Fi worker thread, never from the control loop, so a blocked
send cannot delay schedule, clock or relay evaluation. The GIGA takes the
sender's address from a packet that matches the announcement exactly, and
never drops an open connection because of an announcement.

## Considered options

- **GIGA queries, Opta replies:** needs receive and reply code on the Opta for
  no recovery benefit.
- **Multicast or mDNS:** the Arduino Mbed core has no mDNS, and multicast is
  less reliable on old access points.
- **Scanning the modem's address pool over TCP:** slow, blocks while
  connecting, and probes other devices.

## Consequences

- The announcement is unauthenticated and can be forged, like the TCP
  protocol. The network must stay isolated and trusted. A forged announcement
  can only steer the GIGA's status display and commands, and the Opta still
  controls the pump locally.
- The modem must pass broadcasts between its Wi-Fi clients. If a future router
  does not, try the subnet broadcast, then multicast, then a static address.
- Status freshness is unchanged: Stale after five seconds without a valid
  reply, and Live only after a valid reply. Discovery does not confirm pump
  operation.
- Local credentials are `MODEM_SSID` and `MODEM_PASS` in the ignored
  `arduino_secrets.h`.
