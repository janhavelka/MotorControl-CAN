# CL86-C controlword timing, 16 December 2026

**The drive acted before the next host SYNC.** The status transition
on node 1 is stronger evidence than the [earlier 607A read](../20261216-targets/README.md#target-only-result).
It invalidates the assumption that a stored type 1 alone holds a controlword
until SYNC on this fixture. It does not measure a start edge or shaft skew.

The [captures](runs.zip) continue the same attended free-shaft bench. The
[S2 build and upload](upload.zip) includes the manifest, tool versions,
release checks and boot log. COM15, ESP-Prog-2 94A990398B40, OPTAK S2,
TJA1051, TX17/RX16/S18, 1 Mbit/s. Both CL86-C drives reported model
0400, firmware 0200, hardware 0C and software 20 in hex. No setting was saved.

## Startup regression

Runs 980 to 985 verified the previous image and compared all 190 communication
and 44 readiness reads with runs 975 to 977. All matched. Startup runs
986, 987, 989 and 990 ended unresolved despite replies. Run 988 read node
1 normally. Run 990 lost 177 diagnostic copies. The startup policy refused
a bench read in 991 before transmission. The [native reproducer](../../reports/prompt_70.md)
explains why later operation numbers can succeed. In 992 only node 1
passed, in 993 both passed. Run 994 ended startup and closed the console.

Runs 995 to 997 provided fresh released, stationary observations and closed
both sessions before flashing. All 316 source hashes in the upload manifest
matched the tested sources. Run 998 matched ELF prefix `7d7fe754845c46e9`.
Runs 999 and 1000 started CAN and observed both heartbeats. Run 1001
matched all 190 communication reads from 982. The very first startup after
inventory passed on both nodes in 1002 with zero blocking differences.
Axis attachment is separate. The checked startup console placed one axis
at a time because of memory. Runs 1003 and 1004 selected each in turn.
Both reported zero position and velocity. Node 1 had 8050, node 2 had 8031.
Both reported 2100=0011. In run 1005 startup passed again and node 1 was
still released in mode 1.

## Type 1 and a released drive

Trial 161220 used the owner's attended authorization of 16 December, fixture
1001, firmware identity 1002 and the [prompt 51 procedure](../../sync.md#shutdown-trial).
The [standards review](../../reports/prompt_51.md#controlword-timing) distinguishes
a readable target from a change in drive state. Times below are S2 processing
times. They bound the observation, not the physical latency.

| Run | Evidence |
| --- | --- |
| 1006 | Pre-operational RPDO4, ID 501 hex, type 1, event 1000, single word 60400010. Operation 10 reported seven acknowledged writes and five matching reads. The recheck required acknowledgement and inhibited motion. |
| 1007 | Addressed NMT Start. Status 8050, mode 1, release monitor 0011, position and velocity zero. |
| 1008 | Operational heartbeat 701 05. Empty SYNC at 080, local TX 158104384 us. Reply 581 `4B41600050800000` at 158483098 us. Mode 1 and released standstill confirmed again. |
| 1009 | One 501 DLC 2 `0600`, local TX 167204445 us. Reply 581 `4B41600031800000` at 167373200 us, **168.755 ms later**. Still 8031 at 170852199 us. Position and velocity zero, monitor 0011. No second host SYNC. |
| 1010 to 1012 | Releasing 19 again was refused locally because the read sequence had released it. Released map operation 10. Startup exit returned `release_unproven` while Operational. Addressed Pre-operational, refreshed startup and ended it. |
| 1013 to 1016 | Inventory refused while a route was reserved. The state check found 8031, 1001 and 603F zero, unchanged target 2100 and standstill. Closed sessions. Both nodes reported Pre-operational. Only 1403:02, 1603:00 and 1603:01 differed from the 190-read baseline, exactly the intended map. |

The S2 reported no foreign SYNC. Run 1008 ended with 16 pending diagnostic
copies and a truncated last line. Run 1009 reported zero dropped copies
and no change in the overwrite counter. This is a local trace, with no
independent bus monitor. The interval from primer to RPDO was 9.100 s.
It checks the one-shot scheme. It cannot characterize a continuously
clocked 10 ms implementation, prove a timeout reaction or establish
whether 6040 bit 4 has its own latch. No start, enable or quick stop
was sent in this trial. Keep pending-trigger withdrawal and common
SYNC starts closed.
