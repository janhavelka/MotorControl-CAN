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

Original byte SHA-256:

| File | SHA-256 |
| --- | --- |
| [ping.bin](ping.bin) | `79e39927f6ac8893b465bc33d0b25e6e41e0a86f1d0d7bb203bcf21c19d3125b` |
| [ping.json](ping.json) | `33b556f3edc1e47d3a9a0784f460b368d2b0d341e0b54c01bb488e7c70a15b94` |
| [raw1/request.json](raw1/request.json) | `a0653afbe68d69036c722ed37de6c1bc3a1efa223fe0ee5cb55809d34b7604ee` |
| [raw1/rx.bin](raw1/rx.bin) | `96a58c311ba72418a96923dde040634deeabc578bb4764647003ed6e7c87df52` |
| [raw2/request.json](raw2/request.json) | `8f5e5c81cff4782888c1ae67ff39359ff481e5270d602c0866f6b98b19460bbc` |
| [raw2/rx.bin](raw2/rx.bin) | `96a58c311ba72418a96923dde040634deeabc578bb4764647003ed6e7c87df52` |
