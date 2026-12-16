# CL86-C persistence and RPDO2 on 16 December 2026

The [captures](runs.zip) continue the [attended campaign](../20261210-attended/README.md)
at run 836. The [upload archive](uploads.zip) preserves both full build directories. Each directory includes the host command and timing. Use the raw
records for the inventory and the console log for individual operations. A console
trace is a bounded diagnostic copy. Missing records cannot establish silence.

## Fixture and baseline

The owner confirmed the same free shafts and independent power cutoff.
The OPTAK ESP32-S2 on COM15 used the TJA1051 at 1 Mbit/s, TX17, RX16,
silent control 18. Runs 836 to 845 checked the two CL86-C nodes. Both reported
model 0400, firmware 0200, hardware 0C, software 20 (hex), mode 1,
6041=8031, 2100=0011, zero velocity and zero 1001 and 603F. Run 839 read
95 communication fields per node. RPDO2 was empty on both, type 255,
event value 1000, identifiers 301 and 302 (hex). The EDS default mapping
would have given the wrong baseline.

The [first upload](20261216T144509Z-s2-upload.json) was built
before the commit from the S2 sources in `1c277444`. Its base is `f10d7d8f`.
Run 846 verified ELF prefix `1cafec11f875ed35`. Run 847 started CAN.

## Persistence

Runs 848 and 850 each sent a single standalone upload of 2300:00.
The replies were `4B00230002000000` and `4B00230000000000` on 581 and
582. Offline replay found one complete transfer each. This demonstrates
readability on these specimens. The word alone cannot establish flash contents.

Node 2 has I/O, tuning and limit inventories in 840 to 842 and a 30-field
baseline in 852. Position and target were both 1000, velocity zero, profile
speed 30 rpm, both ramps 500 ms, 2201=1000, 2202=0 and 2500=2.
The stored velocity target 60FF was 120 even at rest. Run 854 changed
1017 from zero to 1000 ms in RAM. Run 855 read it back with the same
position, target and released state. The startup table still expected zero
and 100 ms ramps on node 2. Run 859 reported those differences without
writing the expected values.

Run 868 rechecked node 2 at rest. Its trial ID 161202 made 1217 obsolete.
In 869 the bench refused 1217 before CAN work. With a new attendant code,
run 870 trial 161203 sent exactly one download, `602 2B00230002000000`.
The drive acknowledged it and the value changed from 0 to 2. Offline replay
confirmed 20 terminals, 60 traffic records and no uncertain result. Four
tail records accumulated during the dump. Run 871 checked position, target,
mode, speed, ramps and heartbeat again. Run 872 closed the sessions.

## First mapping attempt

Trial 161201 used fixture read 839, identity 843, the [prompt 51 procedure](../../reports/prompt_51.md)
and the 16 December authorization for a volatile map with a physical restart
available. Runs 856 to 861 checked startup and standstill. Run 858 showed
one unresolved axis and a refused raw heap query while startup held the
console. A fresh startup pass succeeded in 860. A retained read blocked
the next read until release in 861. Node 1 reported position 3100 and
zero velocity. SYNC was disarmed with no producer conflict.

Run 862 operation 4 reported `RPDO_CONFIGURATION_FAILED`, detail 127,
uncertain, at 602627588 us. Run 863 reported 274 dropped trace copies.
The startup recheck required acknowledgement and reported a new map in
864. The independent communication check was reserved in 865. After closing
sessions, 867 confirmed type 1, count 1, word 607A0020, event 1000 and
identifier 301 on node 1. Node 2 retained its original map. Both still
reported Pre-operational. **The drive had applied the configuration despite
the failed local operation.** No marker or SYNC was sent in this attempt.

The native startup regression reproduced seven acknowledged downloads,
then withdrawal after one readback. The binding change queued a startup
probe that replaced the operation ID during a gap between transfers.
Startup now observes the change immediately and waits to use that node's
session. The regression checks five successful uploads, an acknowledgement
requirement on the changed axis and continued availability of the peer.

## Power interruption

The owner reported cycling both drives and confirmed power and CAN connection.
Runs 873 to 879 show the heartbeat gap. One 702 frame arrived after a gap of
about 12 seconds. Neither node then showed a steady heartbeat. The S2 saw
no boot-up frame. Run 880 sent one upload request for 1001:00 on node 1.
It expired after 100 ms without local confirmation. It remained pending in
TWAI, and the bench would not release the record. Runs 881 to 885 show
`NO_LISTENER`, TEC 128, REC 0, no bus-off and rising error counts. This
distinguishes one application request from the controller's retransmissions.
These observations cannot identify which component lost communication.
No drive write was requested during the outage. With both shafts still the
owner accepted a guarded [S2 update](20261216T150649Z-s2-upload.json).

Run 886 matched the new image to ELF prefix `2e68f84d65b3afaa`.
Its build base was `8a2e96e2` and all 316 source hashes matched the
working sources at `c373d1dc`. Run 887 opened CAN at 1 Mbit/s. Through
897 the controller recorded zero frames received, zero transmitted and zero
errors. This clears the old pending transmission. It does not confirm the
drive state or the contents of either drive's flash.

## Second cold restart

The owner confirmed both drive LEDs went dark before power returned.
In run 899 the S2 had received two frames and transmitted none. It recorded
one bus error, one node 2 Pre-operational heartbeat (`702 7F`, processed
at 358868559 us) and one node 1 boot-up (`701 00`, 361874880 us).
The full restart interval is unknown. The heartbeat may have preceded
power loss. Through 916 no further frame arrived in more than 400 seconds.
The last response time and a cached NMT state are insufficient for reuse.

The [previous campaign](../20261210-attended/README.md) saw a similar
outage in runs 592 to 635. Reseating the S2 CAN connector preceded recovery
in 636. That is a troubleshooting lead. No capture independently locates
a cable fault.
