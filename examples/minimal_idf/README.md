# Read one CL86-C mode with ESP-IDF

This ESP32-S3 project uses only ESP-IDF 5.5.5 and the matching core and bus
packages. It needs no console framework, bench files or Python runner at runtime.
The default image prints `CAN inactive` and exits without opening TWAI.
The local firmware gate links the passive default and a separate compile-only
image with the read option enabled. Host tests use synthetic TWAI replies to
exercise passive startup, invalid settings, a successful read and a rejected
read through the same startup function. See [step 10](../../docs/reports/P8.md#10).

## Build a standalone copy

From the repository root in an ESP-IDF 5.5.5 shell, use a new directory outside
the checkout. These PowerShell commands copy the application and install the two
source packages.

```powershell
Copy-Item -Recurse examples/minimal_idf ../axis-read
python scripts/export_package.py ../axis-read/core.zip
python scripts/export_package.py --component bus ../axis-read/bus.zip
Set-Location ../axis-read
Expand-Archive core.zip components/MotorControlCAN
Expand-Archive bus.zip components/MotorControlCANBus
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
```

In **MotorControl-CAN single axis**, set the board's actual TX and RX GPIOs,
CAN bitrate and node ID. Use a board with an external CAN transceiver already in
normal mode. This example does not control standby or silent pins. Check board
wiring, strapping pins, termination and the console route. Keep the main task
pinned to CPU 0 and the driver in internal RAM.

Enable **Read one CL86-C mode at each boot** only on a verified, isolated
interface using the CANopen predefined identifiers. You must have exclusive use
of a fresh SDO session with no pending exchanges or delayed duplicate replies.
Resetting the ESP32 alone cannot establish that condition. Each boot with this
option selected initiates a new read.

## What the firmware does

`app_main` owns the controller and calls `prepareReadMode` once. The single
service loop processes TWAI events, dispatches all received traffic through
`CanBusOwner`, promotes queued frames and advances the axis. The status block
reads the statusword (`6041`) and displayed mode (`6061`). The one-second
deadline and one-tick yield are example application choices.

Only a successful terminal and checked `getMode` produce a mode, for example
`Node 1 mode: position`. An unrecognized value prints `unknown`. Failure prints
the failed stage and the numeric `ActionOutcome` and `ActionExecution` from
`MotorControlCAN/ActionOperation.h`. A timeout can cause a protocol cleanup
abort. The application never retries, sends NMT, writes drive parameters or
commands motion. It invalidates the controller state and requests TWAI shutdown
after the attempt. A failed shutdown is reported separately.

For ongoing firmware, keep one pinned task servicing the same owner after the
read. Keep the session and result storage alive, and give any later drive
commands their own prerequisites and pre-transmission checks.
