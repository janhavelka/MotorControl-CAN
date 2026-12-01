# Prompt 77 bench preflight, 2026-12-01

The recorded ESP-Prog2 on COM15 (303A:1002, serial `94A990398B40`) was
opened without reset. [Ping](ping.json) received the running S2 firmware's
protocol 16 banner. Each explicitly addressed read-only acquisition was
attempted once, [node 1](raw1/request.json) and [node 2](raw2/request.json).
Both identity replies were `IDENTITY refused; no work`. The independent
30-upload readiness acquisition then completed on [node 1](readiness1/rx.txt).
The peer initially refused while that record was retained. An explicit local
[record release](release-readiness1/rx.txt) allowed the readiness acquisition
on [node 2](readiness2-after-release/rx.txt). This preflight sent no settings
or motion request.

| Report | Node 1 | Node 2 |
| --- | --- | --- |
| `6041` | `0x8050` | `0x0050` |
| `2100` | `0x0011` | `0x0010` |
| `606C` | 0 | 0 |
| `2101`, raw `60FD`, `2202` | 0, 0, 0 | 0, 0, 0 |

Both reports show released and stationary state. DI functions read
1/2/3/0/0/0/0 at polarity zero, matching the November records.
The [hash list](capture.sha256) identifies all retained source bytes.
Physical standstill, wiring and input reaction remain unobserved.

## Protocol 18 acquisition

The [first upload record](protocol18-upload/build.json) identifies the image by
its input hashes and ELF. The [running ping](protocol18-ping/rx.txt) matched the
image, with the controller silent before the explicit local start.
[Trial 7701](b1-n1/rx.txt) and [trial 7702](b1-n2/rx.txt) completed 30 uploads
each before a width mismatch at `6099:00`. Both drives replied
`4B 99 60 00 00 00 00 00`. The client sent abort `06070010` because both
initial plans expected the EDS U8. In each trial the preceding reported
state was released and stationary, `607C=0` and `6098=24`.
The subsequent child speeds, ramp and full soft-limit group were unobserved.

The [link record](post-b1-link/rx.txt) showed both channels unresolved while
heartbeats continued. The bounded explicit [node 1](b1-marker-n1/rx.txt) and
[node 2](b1-marker-n2/rx.txt) markers reopened their routes under the existing
accepted-premises policy. The [follow-up link](b1-link-after-markers/rx.txt)
records both reopened routes and keeps the original errors. The acquired
traffic contained uploads and the client aborts, with no settings download.

The [corrected image](measured-upload/build.json) used the explicit measured
`6099:00` width. [7711](measured-b1-n1/rx.txt) and [7712](measured-b1-n2/rx.txt)
completed all 38 uploads and the local guard and homing input checks. Both
programmed `2202` values were zero. The local homing checks each refused the
required unconnected switch without sending a command.

[7721](b2-n1-polarity-di3/rx.txt) changed and restored DI3 polarity on node 1
with full readback and three observation cycles. All 107 service terminals
and 323 active traffic records were captured. Two 1 Hz producer heartbeats
filled the 16-record tail during printing. The [original campaign
ledger](input-campaign.jsonl) marks the capture unsettled. [7722](b2-verified-n1/rx.txt)
independently matched all 38 original snapshot values on the same node.
The [link check](b2-verified-link/rx.txt) reported no queued or unresolved
request before the diagnostic capacity update.

## Settled input trials

The [S2 build](tail-upload/build.json) at `0a95ed28` increased the diagnostic
tail to 32 entries. Its [running ping](tail-ping/rx.txt) matched the flashed
ELF, `aa85b36f1a8d304c444cc80e6a38d845737e20b19fd2323b5de523524705be77`.
It reported `v5.5.5-dirty`. Git on the local SDK reported the pinned
`b774170ff46c393eeb5e495ea37936038d3f4f4f` revision with an empty diff after
ignoring end-of-line whitespace. Explicit local start preceded the equal
[node 1](tail-b1-n1/rx.txt) and [node 2](tail-b1-n2/rx.txt) read-only
baselines. The original campaign ledger retained its unsettled result. A
separate campaign began on the verified new image and fresh baselines.

| Trial | Volatile change, then matched restore | Record |
| --- | --- | --- |
| 7741 | Node 1 DI3 function 0 → 7 → 0 | [Capture](tail-b2-n1-function-di3/rx.txt) |
| 7742 | Node 1 DI4 function 0 → 7 → 0 | [Capture](tail-b2-n1-function-di4/rx.txt) |
| 7743 | Node 1 DI5 function 0 → 7 → 0 | [Capture](tail-b2-n1-function-di5/rx.txt) |
| 7744 | Node 1 DI6 function 0 → 7 → 0 | [Capture](tail-b2-n1-function-di6/rx.txt) |
| 7745 | Node 2 DI3 function 0 → 7 → 0 | [Capture](tail-b2-n2-function-di3/rx.txt) |
| 7746 | Node 2 DI3 polarity 0 → 1 → 0 | [Capture](tail-b2-n2-polarity-di3/rx.txt) |

Each edit and restore read back all nine raw `2400` words. Each capture has
107 terminals, 323 active traffic records and 16 or 17 post-terminal traffic
records with no loss. The [campaign ledger](input-campaign-full.jsonl)
retains each settlement. No fault report or change in `6041`, `2100` or
`603F` was observed. No drive enable, motion, persistent save or protective
input change was performed.

On both polarity trials the three effective `2101` samples read `0x0008`
and the three raw `60FD` samples read zero. On node 1 the `2101` completions
were 101.0 and 99.0 ms apart. On node 2 they were 100.0 ms apart. `2101`
first showed the new level within 186.7 ms and 180.7 ms of the acknowledged
write on nodes 1 and 2, respectively. It returned to zero within 90.7 ms and
84.7 ms of the acknowledged restores. These are sample bounds on the
controller's reports. Terminal voltage and the exact device transition time
were unobserved.

Final read-only trials [7751](tail-final-n1/rx.txt) and [7752](tail-final-n2/rx.txt)
matched all 38 pre-edit values on each node. Both reported released,
zero velocity, zero DI polarity and all four functions restored to zero.
Both trial records were released. The [final link](tail-final-link/rx.txt)
showed active CAN with zero unresolved or pending requests and zero overflow.

Original byte SHA-256:

| File | SHA-256 |
| --- | --- |
| [ping.bin](ping.bin) | `79e39927f6ac8893b465bc33d0b25e6e41e0a86f1d0d7bb203bcf21c19d3125b` |
| [ping.json](ping.json) | `33b556f3edc1e47d3a9a0784f460b368d2b0d341e0b54c01bb488e7c70a15b94` |
| [raw1/request.json](raw1/request.json) | `a0653afbe68d69036c722ed37de6c1bc3a1efa223fe0ee5cb55809d34b7604ee` |
| [raw1/rx.bin](raw1/rx.bin) | `96a58c311ba72418a96923dde040634deeabc578bb4764647003ed6e7c87df52` |
| [raw2/request.json](raw2/request.json) | `8f5e5c81cff4782888c1ae67ff39359ff481e5270d602c0866f6b98b19460bbc` |
| [raw2/rx.bin](raw2/rx.bin) | `96a58c311ba72418a96923dde040634deeabc578bb4764647003ed6e7c87df52` |
