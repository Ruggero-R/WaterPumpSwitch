# Local control ownership

The Opta is the authority for the weekly schedule, manual overrides,
control clock and relay command. The GIGA is the house interface, not a
second control authority. This allows normal scheduling to continue when
the GIGA is unavailable, provided the schedule and time are valid, and
avoids conflicting schedule owners. The accepted schedule is retained on
the Opta across power loss.

The provisional router-independent connection used the Opta as a Wi-Fi
access point and TCP server and the GIGA as a station and client. It had
insufficient range and was replaced by router-based connectivity; see
[ADR 0005](./0005-router-connectivity-and-opta-discovery.md). Detailed failure
behavior and acceptance tests remain separate decisions.
