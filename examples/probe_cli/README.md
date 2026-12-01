# Arduino shared application build

This ESP32-S3 example builds the same application, CAN owner, TWAI adapter and
USB platform as the [native ESP-IDF example](../probe_idf/README.md).
The thin Arduino entry creates the shared static owner task and idles. That task
services the shared `ProbeConsole`, including while CAN is inactive. Local
commands are available; no startup route selects a drive or admits motion.

**ESP32-S2 under Arduino is blocked** with the pinned package: its prebuilt
`esp32s2` SDK libraries enable the UART0 console, which conflicts with the shared
platform's exclusive UART0 ownership. `pio run -e probe_cli_s2_compile` reproduces
the single guard error; it is not a passing build and no S2 parity is claimed.
The [shared contract](../../docs/firmware_examples.md) records the evidence and
what would resolve it. Build the shared S2 image with ESP-IDF instead.

Use PlatformIO Core **6.1.19**, pioarduino **55.03.311**, Arduino **3.3.11** and
its ESP-IDF **5.5.5** libraries. The extra script rejects different resolved
framework versions and verifies the retained CANopenNode source hashes.
The board `esp32-s3-devkitc-1` is the N8 8 MB QD, no-PSRAM **compile fixture**;
it does not identify an available CAN bench.

From the repository root:

```text
pio run -e probe_cli_compile
pio run -e probe_cli_compile -t compiledb
```

Build artifacts and the compilation database go under
`.build/platformio/probe_cli_compile/`. Set `PLATFORMIO_BUILD_DIR` to choose a
different ignored output directory. The maintained
[source inventory](../common/firmware_sources.json) supplies every shared source
and include directory; the portable core is consumed through `lib_deps`.
An ordinary native/offline build needs neither PlatformIO nor an ESP SDK.

The local compile check used the existing isolated installation without installing
another Core or changing global settings:

```powershell
$env:PLATFORMIO_CORE_DIR = 'C:/p55s'
$env:PLATFORMIO_BUILD_DIR = '.build/p28-pio'
& C:/p55s/penv/Scripts/pio.exe run -e probe_cli_compile
& C:/p55s/penv/Scripts/pio.exe run -e probe_cli_compile -t compiledb
```

Both commands passed on 2026-11-01 with Xtensa GCC 14.2.0
`esp-14.2.0_20260121`. The linked compile fixture used 50,696 bytes of static RAM
and 342,861 bytes of application flash; SDK runtime allocations and task stack
high-water marks were not measured. Its compilation database includes all 18
shared inventory sources and the portable core. Logs were retained under
`.build/p28-source/`; firmware and database under `.build/p28-pio/`.
Building `probe_cli` without controller definitions failed as required.
These are compilation results; no firmware was flashed or run.

`probe_cli_compile` sets `MOTORCONTROLCAN_COMPILE_FIXTURE=1`. CAN stays disabled,
including if this fixture binary is flashed. USB initialization is local and
does not issue CAN/NMT, enable, movement, parameter or recovery requests.
Expected local startup status is `CONFIGURATION_REQUIRED`; diagnostics are
bounded best-effort USB bytes, without a host-delivery guarantee.
A configured build boots `INACTIVE`: startup never starts the controller.

For an actual application use `probe_cli` with explicit build definitions
`MOTORCONTROLCAN_CAN_TX_PIN`, `MOTORCONTROLCAN_CAN_RX_PIN`,
`MOTORCONTROLCAN_CAN_BITRATE` and `MOTORCONTROLCAN_CAN_RX_DEPTH` (1..16), alongside
`MOTORCONTROLCAN_COMPILE_FIXTURE=0`. A transceiver silent input adds
`MOTORCONTROLCAN_CAN_SILENT_PIN` and its `MOTORCONTROLCAN_CAN_SILENT_LEVEL` (0 or 1).
Supply them in that environment's `build_flags`, retaining `${env.build_flags}`.
An optional [wired stop line](../../docs/firmware_examples.md#wired-stop-line-prompt-62)
uses the same definitions as the ESP-IDF image: `MOTORCONTROLCAN_STOP_RUN_PIN` and
`MOTORCONTROLCAN_STOP_RUN_LEVEL`, optionally `MOTORCONTROLCAN_STOP_PULSE_PIN`,
`MOTORCONTROLCAN_STOP_PULSE_HALF_US` and `MOTORCONTROLCAN_STOP_TRIP_GAP_US`, and
`MOTORCONTROLCAN_STOP_PERMIT_PIN` with `MOTORCONTROLCAN_STOP_PERMIT_LEVEL`; no defaults.
The same `build_flags` set the image's [capacity set](../../docs/can_owner.md#capacity-set),
for example `-DMOTORCONTROLCAN_SDO_CHANNELS=8`; they reach every shared source, so the
whole image sees one set. No working pin/bitrate defaults exist. Pins are checked against the SDK capability
masks of the target. GPIO19/20 belong to the S3 USB Serial/JTAG console; automatic
Arduino CDC startup is disabled. GPIO43 (the ROM's boot-message output, U0TXD) and
GPIO26..32 (the flash bus) are refused as well, at compile time. A valid local
configuration boots `INACTIVE`: startup checks the board and requests a configured
transceiver silent level, and the controller opens only on an explicit
`FirmwareProbe::start`. Nothing selects or commands a drive.

Before physical use establish the actual board/flash layout, external CAN
transceiver and its enable/standby requirements, TX/RX wiring, bus termination,
bitrate, drive/motor/firmware, node identity and applicable authorization. RS bench
pins, ports and authorization do not establish these facts. After that review,
PlatformIO upload/monitor commands require explicitly selected ports; this stage
only compiles and does not flash or open a port.

See the [shared platform and capacity guide](../../docs/firmware_examples.md)
for the static owner stack (`FIRMWARE_STACK_BYTES` in `examples/common/EspProbeMain.h`), queues, service budgets, clock semantics,
USB backpressure and separate host versus physical evidence.

Prompt42 compiles the same `ProbeConsoleMotion`, `MotionIntent`, `ProbeMotion` and
`AxisSession` sources in native/Arduino/IDF. [The motion CLI contract](../../docs/cli_contract.md#finite-motion-and-actions-prompt-42)
records exact command grammar, units, deadlines and stop/result retention. Default
startup selects/qualifies no motion context. An application that supplies an actual
registered session and exact native prerequisites can attach that same public
`ProbeMotion` bridge; no CLI command grants missing firmware or physical evidence.
Since prompt 57 `mode AXIS_ID 1|3|6`, `enable AXIS_ID` and `motor-release AXIS_ID` are regular commands
on the report the application names (`ProbeMotion::setActionPrerequisites`) or, with none named, on their
own fresh identity and state reads (`ProbeMotion::startAction`), through `prepareModeSelect`, the measured
`prepareEnable` and `prepareRelease`; `release ID` still frees a retained result and sends no frame.
The firmware places its axis (`SelectedAxis`, declared CL86-C; session, motion and commissioning helpers,
about 60 KB of internal RAM, estimated from the host build and not measured on a board) on the first
`useaddr` or `host` selection, never at boot, and routes every ordinary download through it. When the block
cannot be placed it prints `no memory for the selected axis` once, and those commands and the console's
persistence are refused at once with their reason, never admitted, with nothing transmitted. Every motion terminal carries `firmware_unqualified`. `position-clear` is zero-only and sends no save.
Native tests use manufactured owner/server events; compile/fake results qualify no
movement, stopping, wiring, service latency or output delivery on a physical fixture.
The shared IDF S2 console uses UART0/core0; Arduino S2 remains blocked by the pinned
SDK console conflict. S3 builds do not stand in for S2 evidence.
