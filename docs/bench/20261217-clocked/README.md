# CL86-C Shutdown after ten SYNCs, 17 December 2026

**Node 1 changed state without an eleventh SYNC in both trials.**
Withholding SYNC did not keep Shutdown pending. In both runs the S2
processed the first changed status after the next nominal instant, so
the drive may have acted before or after that instant. No enable, start
edge, position command or parameter save was sent.

## Fixture and reproduction

[Captures](runs.zip) and [S2 build and upload](upload.zip). Same attended
free-shaft bench as the [independent starts](../20261217-pair/README.md).
COM15, ESP-Prog-2 94A990398B40, OPTAK ESP32-S2, TJA1051, TX17/RX16/S18,
1 Mbit/s. Both CL86-C units identified as model 0400, firmware 0200,
hardware 0C and software 20 in hex. See the [procedure](../../sync.md#ten-millisecond-shutdown-check)
and [standards and drive evidence](../../reports/prompt_51.md#controlword-timing).

The upload manifest records all 316 source hashes. The tested image
precedes the same-pass RPDO dispatch change. To reconstruct those sources
from this change, take CanBusDiagnostics.cpp and FirmwareProbe.cpp/.h from
69d4c452 with CRLF and omit the rpdoPending declaration from CanBusTypes.h.
The other 312 source hashes matched. Run 1060 reported ELF prefix
`741acbff5767dc25`.

| Run | Observation |
| --- | --- |
| 1055 to 1059 | Checked the prior image, both releases and standstill. Closed sessions before flash. |
| 1060 to 1064 | New image, CAN on, both heartbeats. All 190 communication uploads matched run 1034. Checked startup passed both nodes with no blocking differences. Only node 1 fit as an attached startup axis. |
| 1065 to 1068 | The ordinary error plan was refused locally under Q20. Reviewed readiness reads showed 1001 and 603F clear on both nodes. All 44 values matched 1057 and 1058. |
| 1069 to 1071 | Both stationary witness sequences passed without motion. With both attached the S2 had 1784 bytes free. Closed both sessions, reopened checked startup and verified the devices and release. |
| 1072 | Trial 161321. Operation 4 returned RPDO_READBACK_MATCHED with detail 127. Node 1 RPDO4, ID 501 hex, type 1, timer 1000, single mapping 60400010. Startup inhibited motion pending acknowledgement. |
| 1073 | Addressed NMT Start. Node 1 status 8050, mode 1, monitor 0011, position 2100 and velocity zero. |
| 1074 | Operational heartbeat 701 05, node 2 Pre-operational 702 7F. One clocked Shutdown. Ten confirmed SYNCs, no foreign SYNC, producer disarmed. Zero trace drops, overwrite count unchanged and no pending copies at debug off. |
| 1075 to 1079 | Confirmed 8031, mode 1, unchanged position, zero velocity and monitor 0011. Released map record, requested Pre-operational and ended startup. Both nodes released, stationary, 1001 and 603F zero. Closed sessions. |
| 1080 to 1082 | Both Pre-operational. Exactly three of 190 fields changed from 1063, all on node 1. 1403:02 went from 255 to 1, 1603:00 from zero to one and 1603:01 from zero to 60400010. No boot-up yet. No reported bus errors, RX overflows or aborts. |

## Timing in run 1074

Times are S2 processing times in microseconds. The schedule origin was
250457977. Handoff intervals ranged from 8676 to 11108 us. The next
nominal instant was 250557977. No eleventh frame was scheduled.

| Time | ID in hex | Observation |
| ---: | --- | --- |
| 250549498 | 080 | Tenth empty SYNC handed to the adapter |
| 250550779 | | TX report processed |
| 250555279 | 501 | Only Shutdown, DLC 2, `0600` |
| 250559154 | | RPDO TX report processed |
| 250563923 | 181 | `31800134080000` decodes to 8031, mode 1, position 2100 under the type-255 TPDO1 map in 1063 |
| 250563923 | 601 | Read 6041, `4041600000000000` |
| 250569590 | 581 | `4B41600031800000` confirmed 8031 |
| 250580879 | 581 | `4F61600001000000` confirmed mode 1 |

The TPDO was processed 14.425 ms after the tenth SYNC handoff, 8.644 ms
after RPDO handoff and 5.946 ms after the next nominal instant. The SDO
confirmed the new state 20.092 ms after that SYNC handoff. No independent
wire timestamp or drive sampling instant was available. The frame ordering
does not distinguish immediate action from an internal timeout. These
observations concern 0006 on one released drive. They cannot establish
the behavior of bit 4 or the skew of two physical starts.

## First restoration and retest

[Second set of captures](dispatch-runs.zip) and [firmware build and upload](dispatch-upload.zip).
The owner cold restarted node 1 alone. Run 1083 was the last passive
check before that restart. Run 1084 showed one node 1 boot-up and none
on node 2. Run 1085 identified the prior image and 1086 reopened the
node 1 route with one 1000 upload. All 190 communication entries in 1087
matched 1063. The type-255 empty map was back.

Runs 1088 and 1089 showed both drives released and stationary with 1001
and 603F clear. Compared with 1067 and 1068 only the two node 1 position
readings changed. Actual position went from 2100 to zero while 607A
remained 2100. Do not treat a retained target as a reference after boot.

Runs 1090 to 1094 closed both sessions, checked the new S2 image from
`429aa761` (ELF prefix `8a7a81f5bc45f7ab`), started CAN and reproduced
both heartbeats and all 190 communication values. All 316 source hashes
matched. Runs 1095 and 1096 matched all 44 release readings after the
restart. Runs 1097 and 1098 closed the sessions and checked startup.
Both identities matched. As in 1064 only node 1 fit as an attached
startup axis. No blocking differences or other SYNC producer appeared.

Trial 161328 in 1099 used the same temporary type-1 RPDO4, ID 501 hex,
timer 1000 and single 60400010 entry. Operation 4 returned
RPDO_READBACK_MATCHED with detail 127. Motion remained inhibited.
Run 1100 requested addressed NMT Start and verified 8050, mode 1,
monitor 0011, position and velocity zero. Run 1101 recorded heartbeat
701 05 on node 1 and 702 7F on node 2, ten confirmed SYNCs and one
Shutdown. The diagnostic overwrite count stayed at 1839, with zero
dropped or pending trace copies at debug off.

## Timing in run 1101

The clock origin was 73262999 us and the next nominal instant was
73362999 us. SYNC handoff intervals ranged from 8699 to 11201 us.
Times below use the same S2 processing clock as run 1074.

| Event | S2 time in us | After tenth SYNC handoff in ms |
| --- | ---: | ---: |
| Tenth 080 handoff | 73354501 | 0 |
| SYNC TX report | 73355807 | 1.306 |
| 501 `0600` handoff | 73359627 | 5.126 |
| RPDO TX report | 73360754 | 6.253 |
| Next nominal instant, no frame sent | 73362999 | 8.498 |
| 181 `31800100000000`, then 601 `4041600000000000` | 73365462 | 10.961 |
| 581 `4B41600031800000` | 73371290 | 16.789 |
| 581 `4F61600001000000` | 73381876 | 27.375 |

The S2 processed the RPDO transmit report **2.245 ms before** the next
nominal instant, then processed the changed TPDO **2.463 ms after** it.
The first observation moved from 14.425 to 10.961 ms after SYNC handoff.
These two runs do not establish an improvement in drive latency.
The S2 cannot place the transition on either side of that boundary.
A timestamped bus capture of 080, 501 and 181 could establish an early
response if 181 appears before the boundary. A late TPDO would still
leave the internal update time unknown.

Runs 1102 to 1106 verified 8031, mode 1 and standstill, returned node 1
to Pre-operational, ended startup and closed both sessions. Only node
1's two statusword reads changed among the 44 readiness values. Both
release monitors were 0011 and both fault registers on each drive were
zero. Run 1107 confirmed both Pre-operational and matched 1080 exactly.
Only the same three volatile fields differed from 1094. Run 1108 had
zero bus errors, overflows and aborts. SYNC was off. No setting was saved.

## Second restoration

**The retest map is gone.** The [restoration captures](restoration.zip)
cover runs 1110 to 1118. After the owner cold restarted node 1 alone,
the S2 boot-up count changed from zero to one on node 1 and stayed zero
on node 2. Run 1112 matched the S2 upload from `429aa761`. One explicit
1000 upload reopened the node 1 route in 1113.

Run 1114 matched all 190 communication entries in both baselines, 1063
and 1094, by object, width and raw value. Only three entries changed
from 1107, all on node 1. The RPDO4 type (1403:02) returned to 255,
the count (1603:00) returned to zero and the entry (1603:01) cleared.

Runs 1115 and 1116 matched all 44 readiness readings in 1095 and 1096.
Both drives were Pre-operational, released (6041=8050, 2100=0011) and
stationary with 1001 and 603F clear. Node 1 still had target 2100 and
actual position zero. Node 2 had target and actual position 1000.
Run 1117 closed both sessions. Run 1118 showed both heartbeats, no
pending work, no bus errors, no RX overflows and no aborts. The checks
sent no drive writes, NMT commands or SYNC frames.
