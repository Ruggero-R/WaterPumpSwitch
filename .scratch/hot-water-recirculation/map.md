# Hot-water recirculation control

## Destination

An implementation-ready specification for controlling the domestic hot-water recirculation pump from the house, with a configurable weekly schedule that works without the router or cloud.

## Notes

- Planning only: implementation and installation follow the specification.
- Prefer the Arduino OPTA WiFi AFX00002 and GIGA R1 WiFi with GIGA Display Shield, while allowing alternatives if needed.
- The GIGA display in the house is the intended control interface. The connection to the pump location must be wireless and independent of the house router.
- Support multiple scheduled periods per day, including overnight periods.
- Preserve protective isolation; a qualified electrician must assess the pump circuit and installation, and a heating professional should verify the intended operation.
- Consult the grilling and domain-modeling skills for decision tickets.

## Decisions so far

## Not yet specified

- The actual pump, circuit, site conditions and professional safety requirements may reveal additional constraints.
- Detailed hardware, enclosure, power supply and wireless placement depend on the chosen architecture and site assessment.
- Screen flows, diagnostics and acceptance criteria need refinement as operating and failure behavior is decided.

## Out of scope

- Implementation and installation: this map ends at an implementation-ready specification.
- Away-from-home control: the requested control location is inside the house.
- A separate local control interface at the pump location; protective isolation remains required.
