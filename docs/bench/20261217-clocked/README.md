# CL86-C Shutdown after ten SYNCs, 17 December 2026

**Node 1 changed state without an eleventh SYNC.** The first changed
status was processed after the nominal next slot. This rules out using
a missing SYNC to hold Shutdown indefinitely. It leaves the time of the
transition inside or outside the last cycle unresolved. No enable, start
edge, position change command or parameter save was sent.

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

## Restoration

Node 1 still needs a cold restart and a comparison with run 1063. Leave
motion and further SYNC trials closed until the temporary map is gone.
