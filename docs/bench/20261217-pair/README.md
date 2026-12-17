# Independent CL86-C starts, 17 December 2026

**Node 2 started about 0.23 s after node 1.** Both shafts moved concurrently
and reached their respective targets. The host started the second command
219.108 ms after the first. This single measurement includes the console,
axis selection and command admission. It cannot establish CAN wire timing,
intrinsic drive delay, repeatability or common SYNC start skew.

## Trial

The [capture](runs.zip) continues the [S2 fixture](../20261216-sync/README.md#restoration-and-s2-memory)
on main at `f0466f32`, ELF prefix `8fe1c55713a99655`. The two free shafts
had visible marks. The owner attended with an independent cutoff. The
[ledger](../20261210-attended/campaign.jsonl) records both enables and
the pair reservation in entries 703 through 707. No save or remap occurred.

- Runs 1043 through 1046 matched both sets of 22 readiness reads from
  1029 and 1030. Both axes started at zero in mode 1. Runs 1047 and 1048
  each sent 0006, 0007 and 000F once. Both reported 8437, monitor 0001,
  position zero and speed zero, confirmed in 1049 and 1050.
- The first camera harness invocation lacked the serial baud argument
  and ended before opening COM15. The corrected session used 2000000 baud.
  It kept the input guards on and used two separate TY checks, 161305
  and 161306. The stack watermark at arming was 9012 bytes, minimum
  free heap 1816 bytes. No arming records were lost.
- Reservation 161307 used the [HM1 procedure](../20261202-p73-timing/README.md)
  with two independent absolute SDO moves. Both used 1000 steps per turn,
  30 rpm, 500 ms ramps and a 12 s deadline. The first admission took
  155.984 ms and the host selection between moves took 63.117 ms.
  Move operations 1 and 2 completed with OBSERVED. Group quick stop 3
  reported OBSERVED for each member. Neither separate fallback stop ran.
- Runs 1051 and 1052 read positions 2100 and 1000, velocity zero, 8050,
  monitor 0011 and zero errors on both. Stack watermark 5044 bytes.
  Run 1053 closed sessions. Run 1054 showed both heartbeats, no pending
  requests, bus errors or receive overflows.

## Camera measurement

The left mark belongs to node 1 and the right to node 2. The camera
delivered 1972 frames over 16.348 s, averaging 120.6 frames/s. The host
timestamped each frame on receipt. The average interval was 8.3 ms,
with gaps up to 16.0 ms near onset. Exposure times are unknown.

For each 288 by 288 crop, count pixels between radii 72 and 130 about
(144,144) whose grayscale value differs by more than 40 from the integer
median of frames 1217 through 1246. Take the first of three consecutive
frames reaching the chosen count, searching from frame 1252. The maximum
baseline count was zero on both axes.

| Changed pixels | Left frame | Right frame | Receipt gap |
| ---: | ---: | ---: | ---: |
| 80 | 1272 | 1300 | 228.2 ms |
| 150 | 1273 | 1302 | 239.9 ms |
| 250 | 1275 | 1304 | 239.5 ms |
| 400 | 1279 | 1305 | 219.5 ms |

The archive includes raw serial replies, console commands and events,
host timestamps, per-frame counts, original MJPEG packets for frames
1200 through 1335 and five later samples, and the full local video's
hash. Decoding the retained JPEGs separately changed counts by at most
two pixels and reproduced all eight frame numbers. The method files
document the run and depend on local fixture helpers. There was no
independent CAN capture. [The earlier RPDO finding](../20261216-sync/README.md)
still rules out relying on one-shot SYNC as the start barrier.
