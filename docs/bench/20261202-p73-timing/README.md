# Prompt 73 timing trials on two CL86-C drives

The S2 ran revision 0d9db374 on COM15 at 1 Mbit/s. ESP-Prog2 serial 94A990398B40
identified the interface. The running image returned ELF SHA-256
`fd2ff379079300d41fa6f6ffe174882b936af17342541674c228628c7bb9a62c`.
The flash tool checked the image and the source hashes. A pending public-header
comment edit was present when building the image.

[Single-axis records](single-axis.zip) include command bytes, raw UART, ordered console
events, SDO route readbacks, trial metadata and the verified image identity. Times in
`console-events.jsonl` are seconds on the host's monotonic clock. The firmware reports
operation completion in owner microseconds.

| Record directory | Observation |
| --- | --- |
| `long-live` | Fresh identity, DI assignments and released state. The first move was refused on DI1 before admission. Explicit QUICK_STOP was observed. The original settings read back unchanged. |
| `long-wired` | After the application's wiring declarations for the documented unconnected inputs, the first move completed. During the return a replacement was refused locally at an occupied observation boundary. QUICK_STOP was observed. |
| `same-node-verified` and `restore-n1` | Released with a latched running bit and zero measured velocity. The saved target had been written and 6081 still read 2 rpm. Two consistent stationary reads preceded a new 1-rpm return to the saved endpoint. Stationary QUICK_STOP and readback confirmed the original five settings before any peer operation. |
| `late-boundary` | At 1 rpm a 584-increment absolute move completed in 38.156 s. On the return, a single replacement request was admitted 10.844 s into the 18 s original deadline after a complete seven-upload observation. A sequenced HALT and a separately requested QUICK_STOP both reported OBSERVED. The second request was sent 5.328 s after the HALT terminal reached the host. |

The replacement acknowledged its trigger. The original and replacement move records
retain cancellation and execution uncertainty after supersession and the explicit HALT.
The driver reported released, zero velocity, 607A = -1520, 6081 = 1 rpm,
6083 and 6084 = 1000 ms, and 60FF = 120. All tests used the existing PDO map.
The drive status and encoder reports are the physical evidence available without an observer.

## Independent arming on the S2

The first HM3 run on revision `0d9db374` admitted node 1's arming. Node 2's
arming returned `TRIAL_REFUSED reason=memory; no work` before either move.
The controller had 20,744 bytes free. Its largest allocatable block was
7,680 bytes, and the axis attachment requested 12,608 contiguous bytes.
Both sequenced QUICK_STOPs completed. Each drive read back 6041 = 0050,
2100 = 0010 and zero velocity. Positions were −1360 and 1280.

The corrected S2 build places each axis's motion helper in a 7,424-byte
block and its arming evidence and records in a 4,512-byte block. Each axis
owns its data throughout both moves. The fragmented-allocation regression
also checks that a failed second allocation releases the first block.

The corrected fixture image was built from `3ada5d1e`. A separate ping
matched the flashed ELF SHA-256
`48c940cb1f5cabb272a71e83b3ce47aa9d97deeb2a89f68239932f3e0bd7d05d`.
The drives were released and stationary before the MCU restart. Each drive
then supplied a 30-upload readiness record on the new boot. Every trial
also read the current limits, drive state and settings before enable.

| Trial | Independent arming and observed motion |
| --- | --- |
| HM3 | During overlapping moves, group HALT interrupted node 1 at −1368 and node 2 at 1510, from −1360 and 1280. Each axis reported an observed HALT. Group QUICK_STOP was requested 5.359 s after the HALT terminal and was observed on both axes. Both interrupted move records retain uncertainty. |
| HM2, first run | Node 1 halted partway. Node 2 reported completion 4.355 s later, and both QUICK_STOPs completed. After release, node 2 read 6064 = 4001 for 607A = 4000. The host's exact-position assertion therefore failed. This capture has no endpoint read between completion and release. |
| HM2, repeat | Node 1's addressed HALT interrupted its move. Node 2 completed 3.787 s later. Its 22-upload read after completion and before QUICK_STOP returned 6064 = 607A = 4000. The released position also read 4000. The first run's one-count difference remains in the evidence. |
| HM1 | Both moves were active together. Node 1 traveled from −1360 to −1520 and node 2 from 1819 to 4001. Both drives reported completion. Before and after group QUICK_STOP, node 1 read −1520 for target −1520, and node 2 read 4001 for target 4000. The one-count difference was already present while enabled. |

The trials used each axis's saved position target, speed and ramps. To create travel
for the next pair trial, node 2 made a separately armed move and a partial return.
The host verified its original five settings and released standstill before selecting
node 1. After both axes had been attached, the S2 reported 9,604 bytes free and a
largest allocatable block of 4,352 bytes.

The final read-only regression matched each of 44 typed upload results to its CAN
request and checked timing and link health for each node. Both reported 6041 = 8050,
2100 = 0011 and zero velocity. Their original targets, speeds, ramps and velocity
setpoints read back unchanged.

[Two-axis records](two-axis.zip) include the failed and successful trials, allocation
diagnostics, enabled and released endpoint reads, staging runs, regression, image
identity, campaign ledger and the final host helpers. HM5 requires both drives in
velocity mode. Both currently use position mode, and the unattended rules require
restoring each drive before selecting its peer. The owner-return task is recorded
in the [deferred table](../../prompts/README.md#deferred-to-owner-return).
