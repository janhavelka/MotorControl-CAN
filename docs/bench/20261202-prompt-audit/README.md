# December 2 two-node audit

The OPTAK ESP32-S2 on COM15, ESP-Prog2 serial `94A990398B40`, ran the
audit on the existing 1 Mbit/s CAN fixture. Released-state snapshots on the
previous protocol 18 image agreed with the December 1 final captures. The
upload verified the three flash regions. The following ping matched the built
protocol 19 image at software revision `83d90d2c`, ELF SHA-256
`f40fc463a432314f660cb3e2e228c53845d2f7c3ac77624380267c90d996cf7c`.
The CAN controller started on an explicit local request.

| Trials | Route and observation |
| --- | --- |
| 7771, 7772 | B1 and B3 on nodes 1 and 2. Each completed 38 typed uploads with no loss. The soft-limit selector was disabled and the inactive declared inputs passed the motion guard. The four homing checks refused at DI2, DI1, DI0 and DI0 for methods 17, 18, 24 and 29. |
| 7781–7785 | Node 1 DI3 polarity was inverted and restored. DI3, DI4, DI5 and DI6 each changed function from 0 to 7 and back in separate trials. |
| 7786, 7787 | Node 2 repeated the DI3 function and polarity trials. All seven edit records contain 107 completed results, three monitor samples, a confirmed restore and zero trace or tail loss. |
| 7811, 7812, 7821, 7822 | The ordinary actions and tuning readiness acquisitions completed 22 and 45 uploads respectively on each node. Both reported zero velocity and no current fault. |
| 7841, 7842 | Both signed outward-velocity B4 requests were refused before acquisition with `travel-qualification; no work`. The shipped fixture has no measured relation between `6064` and absolute command coordinates across enable. |
| 7851, 7852 | Both final B1 snapshots matched all 38 original objects, widths and values. Node 1 reported `6041=8050`, `2100=0011`, position −1534. Node 2 reported `6041=0050`, `2100=0010`, position 1275. Both were released at zero reported velocity. The final link showed active CAN, no pending or unresolved request, no RX overflow and zero TEC and REC. |

Both DI3 polarity trials reported effective bit 3 on their first scheduled
sample, 187 ms or less after the edit acknowledgement. The three samples
were scheduled 100 ms apart. Raw `60FD` stayed zero and the final `2101`
returned to zero. The seven edit trials recorded a maximum owner service gap
of 5,531 µs, a minimum free task stack of 10,752 bytes and minimum free heap
of 66,864 bytes. Physical shaft, switch and LED behavior was unobserved.

The first final node 1 snapshot used trial 7791 after 7842. The firmware
refused the out-of-order ID without issuing work. The subsequent read-only
checks used increasing IDs. The archive retains that refusal and both
successful final checks.

[Raw captures, campaign ledger, build and flash records](records.zip) include
the original bytes, request metadata and per-file SHA-256 sums. The archive's
SHA-256 is `30cde7adc5dd78d4242c6ca4af3c519022cca6bcba1d3ba23ef99a20d2e59665`.
Extract it to replay a capture, for example
`python scripts/s2_evidence.py EXTRACTED/b2-n2-polarity-di3 --require-complete --expect-terminals 107`.
