# Residual software audit

27 December 2026 · [Backlog](../backlog.md) · [Earlier review](../audit/2026-12-26_finding_review.md) · [Driver progress](../prompts/driver/PROGRESS.md)

The starting revision was `7b106560` on `main`. This report tracks the
remaining application, tooling and integration questions after P4.
Host fault injection, compile checks and observations on a running image
have different scopes.

## Shared image startup

On the original code a valid `MotorControl-CAN: reset reason=power_on raw=1`
after the inactive banner produced `ready_line_missing` from
[smoke](../../scripts/s2_smoke.py) and `output_after_startup` from
[console](../../scripts/s2_console.py). Both exited with status 2 and zero
bytes sent. The old positive fixtures omitted this line.

The runners accept one exact diagnostic in that position and retain
support for older images. A smoke check still requires the recorded
ELF, SDK and project. A read that finishes at or after the readiness
deadline cannot trigger the image. Console startup now counts JSON as
output too and requires a full quiet interval after the diagnostic.
Tests include split reads, a late read, wrong identity, duplicate,
unknown, out-of-range and partial diagnostics, and stray JSON.
`s2_smoke_test.py` passed 39 tests, `s2_console_test.py` 42 and
`s2_console_account_test.py` 28. No live shared image was booted.

## Two-drive bench

[Raw captures and metadata](../bench/20261227-residual.zip) cover
09:12–09:14 UTC. Windows assigned COM15 to two devices. The ordinary
COM name was ambiguous. Windows listed a unique enabled serial interface
with USB parent `303A:1002`, serial `94A990398B40`. A local transport
adapter supplied that native interface path to the unmodified
[`s2_bench.py`](../../scripts/s2_bench.py) and repeated the identity
check before opening. The archive includes the initial and final
interface records. DTR and RTS stayed deasserted at 2 Mbaud.

The [December fixture](../bench/20261217-clocked/README.md#fixture-and-reproduction)
uses an OPTAK ESP32-S2 and TJA1051, TX17/RX16/S18, 1 Mbit/s, two
CL86-C drives at addresses 1 and 2. The recorded model and firmware
are 0400 and 0200 with versions 0C/20. The running image still identified
itself as `429aa761`, ELF prefix `8a7a81f5bc45f7ab`, protocol 21,
ESP-IDF `v5.5.5-dirty`. These tests check the installed image. They
neither certify new firmware nor independently identify the specimens.

| Capture | Observed result |
| --- | --- |
| 01–04 | Both heartbeats current, both Pre-operational, link available, no pending request. All five runtime queues other than trace reported zero overflow. The bounded trace had already overwritten 1,674,705 records. The network history separately reported 1,670,922 drops. Neither counter describes an RX FIFO overflow. |
| 05 and 07 | `readiness-actions` 271201 and 271202 each returned 22 successful uploads, no lost trial records, no aborts. Both reported `6041=8050`, `2100=0011`, `6061=01`, zero velocity, `1001=00` and `603F=0000`. Actual positions were 0 and 1000. All 44 object, width and raw value tuples matched [1115–1116](../bench/20261217-clocked/restoration.zip). |
| 06, 08 and 09 | Released each retained trial and closed both sessions. The retained masks matched 1117. Node 1 kept the prior motion-write history bit `20`, node 2 kept `00`. |
| 10–11 | Each node gained 22 answered services. No unresolved or pending request, bus error, abort, RX overflow, new boot-up or controller recovery. Same image, no active trial, motion or retained record. |

The two trials recorded maximum service gaps of 6,694 and 6,721 µs,
7,300 bytes of minimum task stack remaining and a largest free block of
49,152 bytes. These measurements apply to the existing image and load.
No drive write, enable, reset, NMT change, SYNC, fault injection, save or
flash was performed. No shaft motion, holding torque, LED or electrical
response was independently observed. No drive setting required restoration.
