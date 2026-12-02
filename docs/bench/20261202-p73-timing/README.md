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
