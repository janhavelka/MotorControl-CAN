# CAN task and headless job on the two-node S2 fixture

The fixture uses the OPTAK ESP32-S2 on COM15, ESP-Prog2 serial `94A990398B40`,
1 Mbit/s Classical CAN and two CL86-C drives. Every command ran under the existing
owner-absence waiver. Drive position and velocity are drive-reported values.

[Raw records](s2-records.zip) include the actual UART bytes, host commands, responses,
request metadata and serial associations. Flash records include the image identity and
source hashes. Job event times use the host monotonic clock. Firmware processing times
and service gaps use microseconds supplied by the CAN owner.

The archive SHA-256 is `fbcd474956365a0ed42df9ffacd54d76539b42571cd8028f1590710bc461a6d5`.

| Record | Observation |
| --- | --- |
| `preflight` | On image `3ada5d1e`, 22 successful SDO uploads per node, zero velocity and released state. |
| `stage1`, `stage2` | Each drive completed an outward move, then a HALT during its return to the original target. The following stationary QUICK_STOP and readback confirmed released standstill and the original settings before selecting the other node. |
| `open-d1866a11`, `regression2-d1866a11` | The first integrated image opened the ordinary console, reported an empty job and completed another 44 uploads through the configured routes. |
| `regression-27b439ea`, `close-read-sessions` | Both nodes passed 22 reviewed uploads. Closing the two idle typed sessions released their reservations for the separate raw reader. |
| `job-live`, `heap-after-arm1` | Both raw inventories and explicit enables completed. The second TY attachment refused for memory before job admission. The retained stop and readback records confirm released standstill and original settings on both drives. |
| `pre-heap-image`, `regression-e6b81b10` | The 44-upload regression passed before and after the heap correction was flashed. The new image matched its ELF and started with the controller silent. |
| `qualification` | On `e6b81b10` both axes armed. Job 1 moved both drives toward their original targets, requested HALT on node 1 after the 1000 ms dwell and requested FAST on node 2 when the interrupted move reported uncertainty. All four original native operation IDs remained available. |
| `final-regression`, `final-stats` | Two further sets of 22 uploads confirmed the original five settings and stable intermediate positions. Both reported zero velocity and released state. Node 2 retained its running bit after the moving QUICK_STOP. |
| `regression-e8e52df9`, `regression-868a5c47` | The mixed-producer fix and the integrated runtime audit each booted silent with a matching ELF. After explicit controller start, each image passed the 44-upload read-only regression without changing either drive. |
| `witness-868a5c47`, `witness-stats-868a5c47` | On the final firmware two read-only coordinate witnesses placed both real axis record banks while the drives remained released. Each witness read the reviewed native position twice. |

The two drives had stored targets −1520 and 4000, profile speeds 1 and 30 RPM,
ramps 1000/1000 ms and 500/500 ms, and `60FF=120` on both. The command increment
scale was 1000 per motor revolution. The fixture's DI0 through DI2 are unwired.
The host declared the wiring, read the input assignments and polarity and kept
the motion input guard enabled. No settings were saved to nonvolatile memory.

The motion image's ELF SHA-256 was
`365cf7756d19e46a27f9fbf68cdc13b00e03e230b1802c98f501b7eebc82ff9e`.
The original moves both reported cancelled with uncertain arrival. Job run 1 stayed
in `waiting` with `reason=uncertain`, `stop_confirmed=3` and `stop_unconfirmed=0`.

| Node | Start / target / released position (increments) | Move token / native ID | Stop token / native ID | Released readback |
| --- | --- | --- | --- | --- |
| 1 | −1440 / −1520 / −1454 | 32 / 36 | 36 / 37, HALT | The later stationary QUICK_STOP released the drive. `2100=0010`, `6041=0050`. |
| 2 | 1859 / 4000 / 2209 | 33 / 47 | 37 / 48, FAST | `2100=0014`, `6041=4050`, zero velocity. |

The first end-state checker required a clear running bit on both drives and stopped at node 2.
The existing mode-1 moving QUICK_STOP contract checks two zero-velocity reads at the same
position when release leaves that bit set. The native operation had met that criterion.
The independent read-only follow-up confirmed the same position again on both drives, no
alarm, unchanged settings and continued node responses. It issued no motor writes.

At the sample taken with both axes admitted, CanTask reported 313 passes/s. The next sample
reported 299 passes/s. Between them it completed 752 passes in 2.478 s (303/s). The largest
task service gap since boot was 9557 µs, the longest measured pass was 7935 µs and the
minimum free stack was 6716 of 16384 bytes. Through the later readback, command, result, TX
and RX overflow counts stayed zero. The eight-entry event queue counted 47 overwrites and
the trace counted 566. The four per-axis motion and stop records were still inspectable.

The final integrated firmware was `868a5c47`, ELF SHA-256
`9cf3693105b932730e188159737f930919bee5ebd525c46862444a8e6d66349b`. During its short
regression it reported 333 passes/s, a maximum task service gap of 6435 µs and 9844 bytes
minimum free stack. The moving workload and its measurements above were taken on `e6b81b10`.
Free internal heap before the witnesses was 29796 bytes. After the first attachment it was
17848 bytes. Both attachments fit with 5900 bytes left and a largest allocatable block of
2816 bytes. All 36 witness transfers were uploads.
