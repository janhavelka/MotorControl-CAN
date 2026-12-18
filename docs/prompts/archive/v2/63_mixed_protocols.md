> Completed prompt of promptset version 2, archived on 2026-12-16 for traceability. Do not execute this copy. [PROGRESS](../../PROGRESS.md) records its state. [Report 63](../../../reports/prompt_63.md) describes the results and limits. The [prompt index](../../README.md) lists the active prompts. Relative links in this copy point to the current files.

# Prompt 63 Other CAN protocols on the same bus as CANopen

Apply [COMMON.md](../../COMMON.md). Prerequisites: [46](46_consumer_contrasts.md), [55](55_self_repair.md).

## Objective and boundaries

The user's question, verbatim (2026-11-12): "CANopen - ok, is there a simple way to 'enable' this functionality for
CANbus operation but not CANopen protocol? (like fieldcore-node - using rs485, but once modbus and once proprietary
protocol - both on same bus)".

Facts ([self-repair and mixed-protocol report](../../../reports/2026-11-12_self_repair_and_mixed_protocols.md) section 5):
CANopen's predefined connection set gives default 11-bit identifier ranges per node (NMT `0x000`, SYNC/EMCY
`0x080`-`0x0FF`, PDOs `0x180`-`0x57F`, SDO `0x580`-`0x67F`, heartbeat `0x700`-`0x77F`, LSS `0x7E4`/`0x7E5`) and CiA 301
restricted ranges (`CO_driver.h:418-427`). The defaults are not fixed: the Lichuan EDS lists the PDO, SYNC, EMCY and
SDO COB-IDs (`1400`-`1403:01`, `1800`-`1803:01`, `1005`, `1014`, `1200:01/02`) as RW, and CANopenNode treats the
predefined set as configurable defaults ([`CO_PDO.h`](../../../reference/public_code/canopennode/301/CO_PDO.h), lines 72-91).
`0x680`-`0x6DF` is outside the default and restricted ranges, so it is a candidate block only after every device's
actual configured identifiers, broadcasts and frame-format behavior are checked; 29-bit frames are the other
separation. Format-blind devices are the trap: moteus ignores the IDE bit up to `0x7FFF`, ODrive's node-ID pairs need
CANopen nodes of 32 or more. How the Lichuan treats 29-bit frames is unknown. On CAN, unlike FieldCore-node's
half-duplex RS485, protocols are separated by identifier, not by time slots.

Deliver the foundation for a second protocol on the same physical CAN interface, under the one owner: an identifier
plan checked at configuration, a receive route for frames in the plan, and a raw transmit kind ranked below stops.
A concrete proprietary or other protocol backend (for example ODrive CANSimple) is a later profile through
[ADD_DRIVE.md](../../ADD_DRIVE.md); no placeholder backend.

Boundaries: one receiver per interface; AGENTS.md's rule holds: one protocol domain per interface by default, and
sharing needs this explicit identifier, broadcast and format analysis; the owner never retries raw frames; TX success
is never remote acceptance; one fault domain: a controller restart or bus-off is notified to every protocol module, and
each invalidates its own evidence.

**Requests from family promptsets (2026-11-19).** The [MKS SERVO CAN set](../../optional/mks_servo_can/README.md) needs, beyond
this prompt's shared-interface plans: an exclusive non-CANopen protocol domain on its own interface using the whole
standard-ID space (MKS uses `0x000` as broadcast, which collides with NMT); stop precedence within that domain; a
per-frame TX disposition for each admitted frame; retirement of a queued or handed-off frame with proof that it
cannot transmit later (a final `TxReport` or a true `Transport::retire`), or a disposition saying that a later
transmission is not excluded, so a superseded MKS start cannot follow an MKS stop unreported; each routed frame
with its capture time or bounds (`ReceivedFrame`); and restart and bus-off notification to the domain's service. Keep
the restricted-range refusals for shared interfaces. Until a tested extension lands (seam S9 in
[canopen_shared](../../optional/canopen_shared/README.md)), only the dependent MKS owner work is blocked.

## Read and audit

For this prompt, refresh MotorControl-RS HEAD and dirty state and read its multi-protocol owner seams; RS is
authoritative for ecosystem conventions. Inspect FieldCore-node read-only for how its RS485 owner keeps Modbus and the
proprietary protocol apart. If HEAD, dirty state and seam match the last recorded row, write "unchanged since prompt N"
and do not reread. A sibling row must name a behavior adopted or rejected, with path and symbol. This does not relax
vendor evidence, safety, uncertainty or verification rules. Read the report, `CanBusOwner.cpp` `observe` and
`unmatchedFrames` (`:625-666`), `Frame.h`, the multi-drive decision and the non-CANopen fixtures of prompt 46. Apply
[CONVENTIONS.md](../../CONVENTIONS.md), [MULTIDRIVE.md](../../MULTIDRIVE.md), [DOCUMENTATION.md](../../DOCUMENTATION.md),
[MAINTAINABILITY.md](../../MAINTAINABILITY.md) and [DELEGATION.md](../../DELEGATION.md).

## Implement

1. A fixed-capacity identifier plan (11-bit ranges, 29-bit ranges, flags for format-blind devices and broadcasts),
   validated against every configured CANopen node's actual identifiers (configured routes and COB-IDs, not the
   predefined defaults) and the restricted ranges.
2. A receive route that delivers plan-matched frames to an application callback, built on the existing passive path,
   without delaying CANopen dispatch.
3. A raw transmit kind with its own admission class below stops and above ordinary SDO, with local TX evidence only.
4. Restart and bus-off notification to every module.
5. The exclusive protocol domain (the MKS request above): one non-CANopen domain owns the whole standard-ID space
   of an interface that has no CANopen binding, and the plan validator refuses it in both admission orders (a
   CANopen binding on an exclusive interface, an exclusive domain on an interface with a CANopen binding). Its raw
   frames carry a per-frame TX disposition with the controller hand-off time (or its bounds) and a final `TxReport`
   (with its completion time or bounds) or true `Transport::retire` when one exists; routed frames carry their
   `ReceivedFrame` capture time. Activation is checked atomically at the owner boundary and refused while the
   interface has a CANopen binding, a configured CANopen route or COB-ID (bound or not), an armed CANopen producer
   (prompt 51's SYNC schedule or another periodic CANopen TX) or a CANopen frame queued or handed off without a final
   `TxReport` or a true `Transport::retire`. From activation, before its first binding too, an active exclusive
   domain refuses new CANopen configuration (binding, route, COB-ID, producer) and every CANopen TX on its interface,
   with zero TX.
6. Bench, drives released: a 29-bit frame whose low bits look like `0x601` with a read payload (expect no `0x581`
   reply), and, after reading both drives' PDO, SYNC, EMCY and SDO server (`1200:01/02`) COB-IDs, 11-bit frames in `0x680`-`0x6DF` (expect no
   EMCY, statusword change or error counts); never an NMT-looking payload.

## Verify and exit

Host tests: overlapping, restricted-range and format-blind plans refused; a `0x680`-`0x6DF` plan refused when a
configured PDO uses `0x680` (default-range separation alone never passes); a 29-bit plan accepted; plan and CANopen
frames routed separately; stop ordering ahead of raw frames; restart notification; for the exclusive MKS domain, a
superseded frame retired before a stop, a frame held below the owner queue reported as possibly transmitting after
the stop, and routed frames carrying capture times; whole-space admission on an empty interface; refusal in both
admission orders with zero TX; restart and bus-off delivered to the exclusive service; TX hand-off times and RX
capture times reported with uncertain bounds where the adapter cannot give exact ones; exclusive-domain activation
refused with a configured but unbound CANopen route or COB-ID, with an armed CANopen producer, and with a CANopen frame
queued or handed off without a final report; on an active exclusive domain with no binding yet, a CANopen binding,
route, COB-ID or producer configuration and a CANopen TX request each refused; all with zero TX. Run the native, firmware, stack and
documentation gates and CI on the actual final commit.

## Documentation and delegation

Update the owner and CANopen services guides, the multi-drive decision, CHANGELOG and Doxygen in the same stage. A
stronger reviewer challenges the identifier rules. The lead integrates and runs combined checks. Record
`docs/reports/prompt_63.md`. Commit and sync on the current branch before handoff.
