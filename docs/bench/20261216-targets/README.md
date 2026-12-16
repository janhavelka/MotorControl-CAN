# CL86-C persistence and RPDO2 on 16 December 2026

The [captures](runs.zip) continue the [attended campaign](../20261210-attended/README.md)
with runs 836 to 979. The [upload archive](uploads.zip) preserves both full build directories. Each directory includes the host command and timing. Use the raw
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

## Node 2 alone

The owner switched node 1 off and left node 2 powered. Runs 918 to 921
show sporadic communication followed by a burst of heartbeats. Run 922
retained 20 consecutive standard data frames `702 7F` from 1071077503
to 1090093547 us of S2 processing time. The 19 gaps ranged from 999949
to 1002003 us, mean 1000844 us. Earlier trace records were overwritten.
This is evidence that node 2 produced a one-second heartbeat after the
witnessed cold restart and before any reapplication. It does not show
continuous availability or the exact stored value of 1017.

I opened the shared console to inspect the trace, expecting passive
diagnostics. Opening also started supervision. Node 1 had an unresolved
route after its boot frame. `NodeSupervisor::probeDue` and
`SupervisedTransfer::serviceProbe` permit a marker even on an unselected
row. The trace shows one upload request `601 4000100000000000` for
node 1 at 1137594346 us. It expired with no listener. Runs 923 to 925
show the pending transmission and a refused recovery without a selection.
After explicit selection, controller recovery in 926 returned `RETIRED`.
Runs 927 to 929 show zero expired transmissions pending and no further
increase in bus errors. The interface remained offline. No controlword or
parameter download was sent. Use the raw bench counters with the shared
console closed for passive observation.

## Cold readback after reseating the connector

The owner reseated the S2 CAN plug and restored power. Runs 930 to 933
show both heartbeats advancing and no additional bus error between 931
and 933. The earlier intermittent link is consistent with a connector issue.
We cannot separate the effects of reseating and restoring power.

**Node 2 retained 1017=1000 ms.** Run 934 read it before any reapplication.
Run 935 reopened node 1 by a single 1000:00 marker. Run 936 found both
actual position and velocity zero on node 1. Its target was 2100, compared
with 3100 in RAM before power loss. Both nodes were released, mode 1,
with zero 1001 and 603F. Node 1 reported 8050, node 2 reported 8031.
No torque was measured.

| Before and after | Fields compared in order | Differences |
| --- | ---: | --- |
| 839 and 938, communication | 95 per node | Only node 2 heartbeat, 0 to 1000. Node 1's unsaved RPDO2 returned to empty, type 255. |
| 852 and 939, node 2 motion | 30 | Only actual position, 1000 to zero. The target stayed 1000 and 60FF stayed 120. |
| 840 and 941, node 2 I/O | 37 | Only actual position, sampled twice. 60FE:00 returned two bytes despite the documented one-byte width. |
| 841 and 942, node 2 tuning | 45 | Only actual position, sampled twice. |
| 842 and 943, node 2 limits and identity | 38 | Only actual position. |

The comparisons count uploads, including repeats. Matching a default alone
cannot show it was saved. Offline replay confirmed complete captures for
934, 936, 939 and 941 to 943. Passive records accumulated during the dumps.
Never use a retained target as the post-restart shaft reference.

## Target-only result

After closing the bench sessions, runs 945 to 948 varied the start time
of the read-only startup check. The first two runs reported both axes
unresolved, the third only node 2, the fourth passed both. Direct state
reads in 946 succeeded. This intermittent startup problem remains open.
The S2 placed one console axis at a time. The later pass does not explain
the earlier results.

Trial 161211 used live configuration 938, node 1 identity 945 and the
same procedure and authorization as 161201. In run 949 the updated firmware
confirmed the complete RPDO2 map (operation 4, acknowledged mask 127,
`RPDO_READBACK_MATCHED`). The expected startup recheck followed and
required acknowledgement. Motion stayed inhibited. Run 950 read target
2100 before and after the addressed NMT Start. Run 951 captured the
Operational heartbeat and confirmed release, position and velocity zero.

| Runs | Wire or terminal observation | Interpretation |
| --- | --- | --- |
| 952, 953 | 301 DLC 4 `FFFFFFFF`. Local TX at 1524348787 us. Reply `581 437A6000FFFFFFFF` at 1524531251 us, repeated at 1533713766 us. | Target changed from 2100 to -1 before SYNC. It was still -1 over nine seconds later. |
| 954, 955 | Zero transmitted. The next marker was refused with the first result held. After releasing operation 16, 607A read zero. | The owner has one RPDO result slot. Wait for local TX and release it before the next send. Keep the map result. |
| 956 | -1 then +1, local TX at 1567605867 and 1567916863 us. 607A returned +1 at 1568214526 and 1570090359 us. | The later target was visible before SYNC, including after a further 1.5 s pause. |
| 957 to 959 | One 080 DLC 0, local TX at 1591912105 us. 607A returned +1 at 1592238216 us. | No visible change after the single SYNC. The command ended with drive effect unknown. SYNC was disarmed. |
| 960 to 963 | Addressed Pre-operational, released reservations, fresh 8050/0011, 1001 and 603F zero, position and velocity zero, target +1. Both heartbeats 7F. | No enable, motion trigger or save. Restore the volatile map and target with a cold restart. |

Times are S2 processing times. A 607A upload tells us what the object exposes.
It cannot reveal an internal set-point latch or prove how a controlword would
behave. No foreign SYNC was reported. The event setting was raw 1000.
These observations do not establish its unit or expiry behavior. No synchronized
start, remote cancellation, shaft skew or continuous shaft tracking was tested.

## Restoration

The owner cold restarted only node 1. Run 972 recorded network state 0
at epoch 5 with dropped diagnostic copies. Run 973 counted three boots.
The explicit 1000:00 read in 974 reopened the route. Run 975 matched
all 95 communication reads per drive from 938. Both RPDO2 maps were empty
again, type 255, event value 1000. Both nodes were Pre-operational.

Runs 976 and 977 matched all 22 reads per node from 936 and 934.
The targets were 2100 and 1000, both actual positions and velocities zero,
2100:00 was 0011 on both, 6041 was 8050 and 8031, and 1001 and 603F were
zero. Both heartbeat settings were 1000 ms. Offline replay found 22 complete
transfers per node with four additional tail records each during the dumps.
Run 978 closed both sessions. Run 979 showed active CAN, both heartbeats,
no pending requests or expired transmissions awaiting retirement and no
new bus errors since 973.
