# Shared Arduino and ESP-IDF firmware

Default Arduino/IDF entries now service the same [local console](cli_contract.md)
after the application/owner turn, including while CAN remains inactive.
`ProbeConsole` and `ProbeAppLocal` are in the checked shared build inventory.
Explicit smoke hooks bypass console input because they own their test protocol.
The separate S2 bench image also carries this shared console, alongside its fixed
evidence parser, over the same application and receive owner. Prompts 41–42
implement conditional typed device and finite motion routes in the shared console;
each assembly must supply their native prerequisites and handoff guards. No local
inspection command implicitly starts CAN.

Ordinary firmware downloads require the explicit pending-work dispatcher described
in [commissioning](commissioning.md#explicit-communication-commissioning). A null
or unrelated preflight refuses before enqueue. Raw acquisition, fixed PDO trials
and motion share that one owner; no helper constructor installs a hidden guard.

The requested target set is ESP32-S2, S3 and P4. Current evidence differs by layer:

| Target | Portable core/component | Shared application image | Special bench image | Physical qualification |
| --- | --- | --- | --- | --- |
| S3 | Compiled and linked | Arduino and IDF compile fixtures link ELF/BIN; host tests pass | None | Pending |
| S2 | IDF compile/link passed | IDF compile fixture and OPTAK board images link ELF/BIN; configured console defaults to CAN-inactive. **Arduino S2 is blocked** by the pinned package (below) | UART/core-0/TWAI bench image with shared console builds; existing bench runs are recorded separately | Specimen- and image-specific bench evidence; no complete platform qualification or electrical silence proof |
| P4 | Isolated IDF compile/link passed | Target lifecycle/USB routing, silicon selection and build registration pending | None | Pending |

The [board intake](reports/2026-11-02_s2_bench_intake.md) records actual S2/P4
compiler evidence and precise remaining work. Do not flash the S3 example onto
the connected S2 or treat core compilation as a functioning hardware adapter.
The S2 shared image and the S2 bench image are different programs; a result of
one is not evidence for the other. Arduino/IDF parity is **not** claimed for S2.

Arduino and ESP-IDF stage both published source packages inside the build directory.
The shared probe and S2 bench use the bus package for `CanBusOwner` and the TWAI
driver. The examples compile their board, console and fixture code from the
checkout. Firmware verification compares the compiled package sources against the
[reviewed inventory](../examples/common/firmware_sources.json) byte for byte. S3
uses USB Serial/JTAG; S2 uses exclusive UART0 on GPIO43 TX/GPIO44 RX at the shared application baud,
8N1, with the SDK console disabled. The installed core remains SDK-free C++11.
By default the shared entry points admit no startup work. An explicit `startup start` or the optional boot recipe opens CAN and performs finite reads. The separate S2 bench image adds
fixed evidence controls and its own `RawEvidence` collector, plus `BenchConsole`
over the shared `ProbeConsole`. Its explicit arming routes supply measured motion
prerequisites. The ordinary shared S2 console omits those bench arming routes. See the [bench console contract](../examples/s2_bench/README.md#shared-console).
[Native examples](native_application.md)
remain independent of either SDK. SocketCAN is deliberately omitted: the current
owner and fake fixtures already exercise the transport boundary without another
adapter or Linux dependency.

On 2026-11-15, `check_firmware.py --target s2` passed at source revision
`bf8a0d9518c6b42ff06d4f29516bf82ee66abf79` with ESP-IDF 5.5.5, all 43 reviewed
SDK source hashes, the S2 compiler/target and resolved configuration checked, and
linked ELF/BIN outputs. The final image was flashed and its reported ELF identity
matched. Two finite velocity/quick-stop trials and their limits are recorded
separately in [report47](reports/prompt_47.md); a build does not qualify motion.

## Configuration and target policy

The supported build pin is pioarduino 55.03.311 / Arduino 3.3.11 / ESP-IDF 5.5.5,
with the reviewed ESP32-S2/S3 TWAI node API. See [SDK evidence](adapters/twai_sdk.md)
and the [additional original USB/time/task source hashes](adapters/esp_platform_sources.json).
The USB implementation copies complete one-byte writes or returns zero; the
zero-tick read returns immediately. Its ISR silently drops a full RX ring. These
are source-backed SDK facts, not physical loss/timing measurements.
The [S2 UART proof](adapters/esp32s2_uart.md) records its zero-tick one-byte read
and FIFO-only `uart_tx_chars` write, with no TX ring or FIFO-space wait. Its SDK
TX mutex is uncontended only under exclusive same-task UART ownership. Neither
console provides complete overflow accounting or lossless host delivery.

`FirmwareConfig::target` selects the pin policy through two functions.
`firmwareConsolePin`: S3 reserves GPIO19/20 (USB Serial/JTAG), S2 reserves
GPIO43/44 (UART0). Neither target reserves the other's console pins, so GPIO19/20
are ordinary pins on S2. `firmwareSystemPin` covers pins the chip drives itself
before and outside this firmware: GPIO26..32 on both targets, the MSPI flash/PSRAM
bus (`soc/spi_pins.h`) that the ROM, bootloader and cache use from reset, and on S3
GPIO43 (U0TXD), where the ROM prints its boot messages unless eFuse
`UART_PRINT_CONTROL` disables them (`esp_efuse_table.csv`; the default enables them).
On such a pin the chip's own traffic would reach the CAN TX line or the silent input,
or contend with the transceiver's RXD output, before any check runs, so every role is
refused. Strapping pins (GPIO0, GPIO45, GPIO46, and GPIO3 on S3) are not refused:
whether a transceiver there changes the boot depends on the board's reset levels.
`FirmwareTarget::UNSPECIFIED` applies no reservation; the shared entries always set
the compiled target, and the S2 bench application, which fixes TX17/RX16 itself,
still leaves it unspecified.
`checkFirmwareConfig` reports the first refused board fact: `NOT_CONFIGURED`,
`MISSING_PIN`, `CONSOLE_PIN`, `SYSTEM_PIN`, `PIN_CONFLICT` (TX equals RX, or the
silent pin equals either) or `SILENT_INCOMPLETE` (pin without level, level without
pin, or no GPIO callback). A given silent pin faces the console, system and conflict
checks even without its level. A refused board drives no GPIO and starts no
controller. `FirmwareProbe::lastCheck` keeps the reason; `INVALID_PLATFORM` marks
platform callbacks without a clock or with an idle hook. Pin capability is the SDK's
fact: `FirmwareBoard.h` checks the build's pins at compile time against the pinned
`soc_caps.h` masks for the current target (`SOC_GPIO_VALID_GPIO_MASK`,
`SOC_GPIO_VALID_OUTPUT_GPIO_MASK`), refuses console and system pins, and checks the
two functions' literals against the SDK constants (`U0TXD_GPIO_NUM`,
`U0RXD_GPIO_NUM`, `USB_INT_PHY0_DM_GPIO_NUM`/`DP`, `MSPI_IOMUX_PIN_NUM_*`) in every
real build. `IdfTwaiDriver` and the GPIO drive repeat `GPIO_IS_VALID_*` at run time.
`checkFirmwareConfig` itself does not check capability, so a caller that passes its
own pins at run time sees an SDK refusal of an absent or input-only GPIO later, as
`TRANSCEIVER_FAILED` or `CONTROLLER_FAILED` rather than `CONFIGURATION_REJECTED`; the
shared entries cannot, because their pins are checked at compile time.
`FirmwareBoard.h` refuses any target other than S2/S3: the P4 driver guard is
unchanged and no P4 board policy exists.

The default shared Arduino/IDF build is a **compile fixture**: CAN stays disabled
even if someone flashes it. Deployable configuration requires established TX/RX
GPIOs, bitrate and copied RX capacity, and, if the board has one, the transceiver
silent input with its level. An actual board, external CAN transceiver, electrical
wiring and termination must be supplied. No RS UART/DE pins, COM port, node or
bitrate default applies. Define no drive binding or session evidence merely from
controller setup.

The shared OPTAK_FGI_2025 S2 board configuration lives in the IDF example's
application files, [`sdkconfig.optak_s2`](../examples/probe_idf/sdkconfig.optak_s2):
TX GPIO17, RX GPIO16, silent GPIO18 with level 1, 1 Mbit/s, RX depth 16. These are
the user-reported board facts recorded in [the bench record](hardware_bench.md);
the transceiver's actual silent behaviour on this board is physically unverified.

## Transceiver silent input

The silent input is application-owned. `FirmwareProbe` receives a `SilentPin`
callback (the ESP-IDF one is `espSilentPin()` in `EspTransceiverPin.cpp`); the
core, `TwaiAdapter` and `IdfTwaiDriver` never drive it. Polarity is explicit board
data: `SilentLevel::HIGH` for a TJA1051 S input (high = transmitter off, receiver
kept; [NXP TJA1051 datasheet](https://www.nxp.com/docs/en/data-sheet/TJA1051.pdf)),
`LOW` for the inverse. The ESP drive bounds the pin, checks the SDK output
capability, latches the level with `gpio_set_level` and only then enables the
output with `gpio_set_direction`, so it never drives the reset level first.

| Step | Silent input | Controller |
| --- | --- | --- |
| `prepare` (startup, before the console) | Silent level requested | Not started |
| Refused board | Untouched | Never started; owner invalidated |
| Silent level refused | `FAILED`: level unknown | Never started; owner invalidated |
| `start` (explicit) | Normal level requested after the controller started | Started |
| Controller start refused | Silent level kept | Owner invalidated, shut down once at once |
| Normal level refused | Silence requested again, then | Owner invalidated, shut down once |
| Progression failure | Silence requested before shutdown | Owner invalidated, shut down once |
| `stop` (explicit), also before `start` | Silence requested before shutdown | Owner invalidated unless already, shutdown only if unconfirmed |

Every path that leaves the controller closed for the rest of the boot goes through
one retirement: the owner is invalidated once, at its own last time, and from then
on refuses new work and settles the requests it holds, instead of admitting a read
that no service turn will ever run. A read that `ProbeApp` already holds when its
controller start is refused was never handed to the controller; the application
ends it with `ProbeApp::cancelRead`. A confirmed shutdown is never repeated; a
refused one is repeated only by an explicit `stop`. `FirmwareProbe::retired()`
reports whether any controller resources may remain.

`TransceiverState` reports the last **requested** level (`NOT_CONTROLLED`,
`SILENT_REQUESTED`, `NORMAL_REQUESTED`, `FAILED`). It means the SDK accepted the
GPIO calls. After `FAILED` the controller is not running, but it is retired only
when its shutdown also succeeded (`retired()`); a refused shutdown leaves both
inhibitors unknown. It never proves a silent bus, the transceiver's mode or the pin's
electrical level; that needs a measurement on the board. Without a silent input,
the closed controller is the only inhibitor. The board's own default matters
before firmware runs: in the inspected OPTAK design R3 pulls S low (normal mode),
so reset and boot cannot be assumed silent. `prepare` requests silence after the
owner task starts; neither that request nor the GPIO return values measure it.
Before `start`, no firmware routes the controller to the CAN TX pin.

## Wired stop line (prompt 62)

The shared firmware can drive the example [`StopLine`](../examples/common/StopLine.h) through
[`EspStopLine`](../examples/common/EspStopLine.h), in both the ESP-IDF and Arduino builds. The circuit and its
reasons are in [When the host MCU fails](host_loss.md#wiring-sketch-practice). Every value is a board fact with no
default; the build refuses inconsistent ones (`FirmwareBoard.h` static assertions):

| Macro (`CONFIG_` in Kconfig) | Meaning |
| --- | --- |
| `MOTORCONTROLCAN_STOP_RUN_PIN`, `_RUN_LEVEL` | Output that energizes the line, and its run level 0 or 1; -1 means no line, and then every other stop macro stays unset |
| `MOTORCONTROLCAN_STOP_PULSE_PIN`, `_PULSE_HALF_US` | Watchdog WDI and the time between edges |
| `MOTORCONTROLCAN_STOP_TRIP_GAP_US` | Age of the last pulse edge (without a pulse: owner-turn gap) that latches stop. Required with a pulse; longer than the half period plus the longest normal owner turn, and no longer than the chip's minimum timeout (1.00 s for SP706R), so a chip timeout is latched before edges resume |
| `MOTORCONTROLCAN_STOP_PERMIT_PIN`, `_PERMIT_LEVEL` | Readback input (for example nWDO) and the level that permits run |

All fitted pins must be usable GPIOs separate from CAN, the transceiver control, system and console pins.
Keep RUN, WDI and readback off boot strapping pins and distinct from one another.
The [fitted compile check](verification.md) uses synthetic S3 pins. It installs no pin hooks.
Startup checks the final board overrides before installing GPIOs. A missing
permit pin with a declared permit level, an incomplete pulse setting or
a target mismatch refuses the board. Leave all unused pins and levels
at `-1` and unused pulse timing at zero. The owner writes STOP before
opening the controller. Bias RUN to STOP externally during reset
and power loss. The GPIO hook sets the latch before enabling the output. The optional WDO readback pulls toward
STOP on an open wire. Invalid board wiring or a failed initial output write inhibits CAN startup.
An observed line trip requests a fast group stop for the attached axes. If the preceding group still owns its
result, the trip waits for release of that result. Raising RUN requires an explicit `stopline release`.
An intervening STOP or trip cancels any older queued release. On a clock
failure the owner attempts STOP using its last line time and withholds WDI.
It skips input sampling and timed dispatch while the clock is unavailable.
The line requires a healthy controller, channels and axes even without a
declared external chip. A configured gap bounds both the owner evidence
and the WDI edge when fitted. A delayed GPIO service cannot renew the
owner timestamp. At the gap itself the evidence has expired. After a
health loss or watchdog trial, only owner passes completed after the
interruption can qualify new pulse edges. Even a refused release advances
the line's time check. Without a trip gap, service the line at the same
timestamp as release.

### Upper-firmware inputs, outputs and external watchdog

The shared board hook runs in both Arduino and ESP-IDF real-board builds. Define
`MOTORCONTROLCAN_APPLICATION_IO_HEADER` as a quoted include name visible to the firmware build. That header defines
`MotorControlCANExample::configureApplicationIo(FirmwareConfig&)`. Keep GPIO numbers, electrical levels and
measured timing in the board's own pin map. The fragment below shows how to connect its constants for a normally
closed stop button, an enable permit, a limit and a spring-applied brake. The remaining roles follow the same
input/output arrays. Unfitted pins keep their `-1` defaults.

```cpp
namespace MotorControlCANExample {
inline void configureApplicationIo(FirmwareConfig& config) {
    auto& io = config.applicationIo;
    const unsigned stop = unsigned(AppInput::STOP_BUTTON);
    const unsigned permit = unsigned(AppInput::ENABLE_PERMIT);
    const unsigned limit = unsigned(AppInput::LIMIT_0);
    io.inputs[stop] = AppIoPin(fixture::stopPin, fixture::stopOpenLevel);
    io.debounceUs[stop] = fixture::stopDebounceUs;
    io.inputs[permit] = AppIoPin(fixture::permitPin, fixture::permitClosedLevel);
    io.debounceUs[permit] = fixture::permitDebounceUs;
    io.inputs[limit] = AppIoPin(fixture::limitPin, fixture::limitOpenLevel);
    io.debounceUs[limit] = fixture::limitDebounceUs;
    io.logicalAxisId[0] = fixture::axisId;
    io.responseBudgetUs[0] = fixture::limitResponseBudgetUs;
    io.outputs[unsigned(AppOutput::BRAKE_0)] = AppIoPin(fixture::brakePin, fixture::brakeReleasedLevel);
    io.brakeEngageUs[0] = fixture::brakeEngageUs;
    io.brakeReleaseUs[0] = fixture::brakeReleaseUs;
    config.ioObservationAgeUs = fixture::feedbackAgeUs;

    // The stop-line configuration above supplies RUN, WDI, optional WDO and the edge/trip intervals.
    config.watchdog.chip = WatchdogChip::SP706REN_L_TR;
    config.watchdog.minimumTimeoutUs = fixture::watchdogMinimumUs;
    config.watchdog.resetToEn = fixture::resetToEn;
    config.watchdog.wdoToMr = fixture::wdoToMr;
    config.watchdog.wdoReadback = fixture::wdoReadback;
}
}
```

Wire normally closed stop, limit and home contacts so an open circuit reads asserted. Wire the enable permit so
an open circuit denies enable. The ESP input hooks select the corresponding pull direction. Set debounce for every
fitted input, use distinct nonzero logical axis IDs for mapped axes, and set both mechanical intervals and a nonzero
observation age for each board with a brake. Size external drivers for the actual relay and brake load, and bias
the relay off and the brake engaged while GPIOs are unpowered. The example initializes all outputs inactive.

The finite-velocity recipe starts with the drive released and supplies a nonzero target before its
6/7/15 enable sequence. It refuses an axis with a fitted brake because motion could start before the
drive reports enabled and the brake releases. Use a supported brakeless axis for the attended watchdog
velocity trials. Test a fitted brake with a stationary enable and fresh drive feedback.

The board permit gates explicit enable, velocity setup and the homing trigger through the last
application check before SDK submission. A permit opening during velocity setup withdraws queued
work. The run can still issue its stop. An active velocity run or home can owe a checked stop while
its owner continues to feed WDI. An unresolved stop obligation after that operation ends withholds WDI.

The stop button drops RUN and requests a fast group stop. Each MCU limit/home switch requests its mapped axis's stop.
MCU reaction adds contact debounce, task scheduling, settlement of the current service, queueing and bus arbitration.
A host or CAN failure can prevent delivery. A limit that must act without the host belongs on a drive input or the
wired stop line. Record edge, request, confirmed local TX and observed standstill under the trial's actual load.
There is no established latency for the unwired fixture.

Gate RUN in hardware with SP706 WDO and provide a RUN pull-down. The CAN task supplies WDI edges only after recent
healthy service without a stuck channel or unrecoverable axis. RESET, a WDI edge, floating WDI and recovery from
a supply dip can each clear WDO. Returning WDO or WDI to normal leaves the software STOP latched. Tying WDO to MR
without routing RESET to MCU EN can create only a brief STOP pulse with the MCU frozen. The example refuses release
for this wiring. For attended trials, compile the firmware sources with `MOTORCONTROLCAN_WATCHDOG_TRIALS=1`.
Qualification of wiring, fail-safe polarity and drive reaction is pending. See the [wiring and chip evidence](host_loss.md#external-sp706-on-the-can-owner),
[shared controls](cli_contract.md#application-io-and-watchdog) and [bench trials](hardware_bench.md).

## Startup

Both entry points call `startProbeFirmware(firmwareBoardConfig())`. The pinned `CanTask` uses one
16384-byte internal stack. Board defaults are priority 1, core 0 on S2 and core 1 on a dual-core S3.
An IDF board selects `MOTORCONTROLCAN_WORKER_CORE` and `MOTORCONTROLCAN_WORKER_PRIORITY` in
menuconfig. An Arduino board can supply those names as build definitions. Invalid core or priority
refuses task creation. The S2 bench runs its existing evidence parser on the same worker.

Other tasks obtain the ingress from `espCanRuntime()` after the worker starts. They submit a
`CanCommand` and inspect or take the retained result by the returned identity. The zero-wait
FreeRTOS command queue holds identities, while the static ingress stores the complete admitted
commands, per-axis stops, terminals and lossy event notifications. A submit wakes the worker only
after releasing the ingress lock. The worker calls the owner, the console backend, the runtime and
the headless job. Only this worker receives CAN frames.

The shared Arduino and ESP-IDF worker checks the attached binding's EMCY evidence on every
pass, including while a job is dwelling or waiting for input. Its download preflight uses
the same fault observation.

CanTask queries the task watchdog, initializes or reconfigures it with the board SDK's idle-core
mask and panic policy, and subscribes itself. Every completed pass feeds it, reports stack minimum in
bytes and publishes execution time and queue measurements. `espCanWatchdogStatus()` returns the
subscription state, feed count, SDK error and blocked stage. `espCanWithholdWatchdogForTest(true)`
deliberately withholds the feed. A board configured to panic can reset when the interval expires.
This hook is separate from the external wired stop line. [Shared firmware runtime](../examples/common/EspCanRuntime.h)

The owner task runs `FirmwareProbe::prepare` before it opens the console.
Compile fixtures keep CAN disabled. A configured board defaults to `INACTIVE`
and requests silence where fitted. In the console image, `startup start` or the
opt-in [boot recipe](#boot-recipe)
can call `FirmwareProbe::start` and run finite drive checks. Neither issues an
enable, move, NMT Start or parameter download.

The smoke image gives input exclusively to its `FirmwareTurnHook`. The hook
starts the controller only after `G` and leaves it running after its final line.
With the normal transceiver level requested, the controller can acknowledge bus
frames until reset.

`firmwareBootStatus()` reports `PLATFORM_FAILED`, `CONFIGURATION_REQUIRED`
(compile fixture), `CONFIGURATION_REJECTED`, `TRANSCEIVER_FAILED`, `INACTIVE`, then
after explicit calls `RUNNING`, `CONTROLLER_FAILED` (start refused, shutdown
confirmed), `CONTROLLER_UNRETIRED` (start refused and its shutdown refused too: an
SDK node may remain, and only the adapter and any requested silence inhibit TX),
`STOPPED` (stop confirmed) or `STOP_FAILED` (silence, invalidation or shutdown
unconfirmed), and `PROGRESSION_FAILED`. The owner task recomputes it after every
turn with the pure `firmwareStatus` projection, in which explicit outcomes win over
startup facts and a refused silent level wins over a failed console, because its
pin level is unknown. `PROGRESSION_FAILED` stays the status after a later stop;
`faultRetired()` keeps whether the failure path itself confirmed retirement, while
`retired()` and `stopConfirmed()` show what the stop achieved. `RUNNING` means
local progression only.

Each turn obtains checked signed-64-bit `esp_timer_get_time()` microseconds, runs
`ProbeApp::service` (and its sole receive owner), then TWAI promotion, then
`DeviceEvidence::service`, then the optional hook, runtime and job. RX and TX completion callbacks and
producer submissions wake the worker. Its idle wait lasts at most one tick. The platform callback's `idle` is null. Unread CAN ingress
defers TX. Time zero/equality and crossing the 32-bit microsecond boundary are
valid. Negative/backward/failed time latches a fatal local fault: owner evidence
is invalidated using its last accepted time and controller retirement is attempted
once. Following a failed initial TWAI install, explicit owner recovery retires the partial driver before a
new install at the recovery epoch. It requests normal transceiver level only after a successful install.
Work cannot reopen a controller after explicit stop or a progression failure. Failed retirement keeps
storage alive and effects uncertain. Actual service gaps and stack high-water
marks require the physical fixture. The [S2 bench example](../examples/s2_bench/README.md)
adds fixed, explicitly requested evidence controls and the shared console over
its existing owner. Its separate
[physical report](reports/2026-11-02_s2_live_connection.md) records the original
stack-budget failure, corrected bounds and observed headroom. The later raw
collector waits for the preceding accepted TX's final report before granting
another field, within the original deadline. It does not retry a refused grant.

Explicit C++ application work uses the existing `FirmwareProbe::app()` public
read functions and `owner()` retained-result/recovery APIs. Establish actual
binding, profile, current epochs and peer/service premises first. Q20 read
effects are unestablished (the DEC-1 accepted list is owner risk acceptance
only); these examples do not manufacture a fresh session
or issue an automatic discovery read. A successful SDO/host recovery still cannot
qualify a drive model, motion completion or an ambiguous reused route.

`FirmwareProbe::evidence()` exposes the same bounded collector with fixed DEVICE
provenance. Startup and service do not admit acquisition. An explicit exact plan
is admitted as an ordinary device plan only when every object is on the DEC-1
accepted list, else `READ_EFFECT_UNQUALIFIED`; the separately reviewed experiment path
permits only finite unqualified typed reads and retains their possible effects.
Once admitted, firmware service collects terminals automatically; callers must
not also advance the app or drain owner diagnostics. A clock fault interrupts
the acquisition at the owner's last accepted time, preserving failed terminals
and uncertainty. [Assembly tests](../test/firmware_probe_test.cpp) exercise this
using synthetic fixtures. The [native evidence procedure](../examples/device_evidence/README.md)
documents the offline demonstration; [bench requirements](hardware_bench.md)
own actual fixture and physical admission facts.

## S2 bench velocity stop interval and standstill acknowledgment (backlog S19)

The S2 bench image's route protocol 21 (`PONG routes=21`) passes two library additions through its
attended routes. The `TV`, `Tv` and `Tn` velocity lines carry a stop interval field that the route
sends as `VelocityOptions::stopPollIntervalUs`, so the run's own stop at or after its due time reads
at that interval while the run keeps its own ([stop interval](velocity.md#stop-interval-after-due-backlog-s19)).
`Tk` takes two fresh full reads and passes them to the two-read `AxisSession::acknowledgeStandstill`,
which retires the possible-motion fences on a released, still drive and writes nothing
([standstill acknowledgment](velocity.md#acknowledging-a-released-standstill-backlog-s19)). The line
fields, checks, records and runner options are in the
[route table](hardware_bench.md#attended-bench-routes) and the
[bench example](../examples/s2_bench/README.md#attended-bench-routes).

The shared console sets no stop interval: its velocity stop keeps the armed `pollIntervalUs` (on the
S2 bench, the `TB` or `Te` arming line's interval), and the library's new quick-stop deadline rule
applies to `velocity ... fast`, whose deadline is its duration plus ten seconds. At a 175 ms response
timeout an armed interval of 4750 ms or more therefore refuses a `fast` run before any write
(`testVelocityQuickStopIntervalBoundary`). `CanRuntimeMotion::acknowledgeStandstill` still calls the
one-read form. On 2026-12-08 the bench `--stop-interval-ms` and `Tk` ran on node 1
([record](bench/20261208-attended/README.md)); the console refusal is host-tested only.

<a id="shared-smoke"></a>

## Shared-image smoke check (test-only)

[The shared entry](../examples/common/EspProbeMain.cpp) prints a reset
reason after the inactive banner. Both runners accept exactly one
complete diagnostic there and retain it as `firmware_reset_line`.
Older images omit it. The name must match `mcuResetReasonName` and
the raw value must be an unsigned 32-bit decimal. Duplicate, malformed
or partial lines refuse the run before any trigger or script command.
An apparent application banner with damaged punctuation also refuses
the run, even if a valid banner follows. After the smoke trigger, a duplicate
`SMOKE done` line or an unterminated tail prevents a passing verdict.

`FirmwareSmoke` is a finite check of the shared image, compiled only when
`CONFIG_MOTORCONTROLCAN_SMOKE_HOOK=y` (the `idf-s2-optak` image). It is not a
console: one byte `G` arms one fixed sequence once per boot, and every other byte
is counted and ignored. Before that byte the image is passive: once per boot, after
the startup line and before it examines any input, it prints `SMOKE ready` with the
image identity (application ELF SHA-256 from `esp_app_get_description`, IDF
version, project), or `SMOKE ready identity=unconfigured` without one. The sequence
prints that identity again, calls `FirmwareProbe::start`, then for each configured node
configures the predefined-connection-set route (`0x600`/`0x580`/`0x700`/`0x080` +
node) as an explicit fixture premise and runs the existing typed identity read
(`ProbeApp::requestIdentity`, measured one-byte `1009`/`100A`). Budgets are 250 ms
queue, 250 ms response and a 5 s overall deadline per node, copied from the bench
identity plan; they are caller policy, not vendor timing. Lines (`idf=` is
`esp_app_desc_t::idf_ver`, which the bench image's pings report as `5.5.5` on this SDK):

```text
MotorControl-CAN: board accepted; CAN inactive until explicit start.
MotorControl-CAN: reset reason=<reason> raw=<number>
SMOKE ready elf=<sha256> idf=5.5.5 project=motorcontrol_can_probe
SMOKE image elf=<sha256> idf=5.5.5 project=motorcontrol_can_probe start=ok running=1 transceiver=normal-requested check=0
SMOKE node=1 identity=ok device=... hw=..../1 sw=..../1 entries=... vendor=... product=... revision=... model=... firmware=... skew=...
SMOKE node=2 identity=failed state=3 outcome=... uncertain=...
SMOKE done; no further requests; ignored=<n>
```

It never writes an object, retries, resets or reads without the trigger, and a
second `G` does nothing. A failed or uncertain read is printed and ends that node.
Host tests drive the real `FirmwareSmoke`, `FirmwareProbe`, owner and SDO stack
against controller, GPIO and console fakes.

The recorded bench procedure used these commands. The current runner checks
the optional reset line within the original readiness deadline.

```text
python scripts/s2_flash.py --dry-run --app probe-idf-optak-smoke --port COM15 --serial 94A990398B40
python scripts/s2_flash.py --flash --app probe-idf-optak-smoke --port COM15 --serial 94A990398B40
python scripts/s2_smoke.py --port COM15 --serial 94A990398B40 --artifact docs/bench/<UTC>-s2-smoke-upload --output NEW_SMOKE_DIRECTORY
```

[`s2_flash.py`](../scripts/s2_flash.py) `--app probe-idf-optak-smoke` builds
`examples/probe_idf` in `.build/s2-smoke-live` with the `idf-s2-optak` gate's own
`-DSDKCONFIG_DEFAULTS` argument, then `reconfigure build`. Before any write it
refuses outputs that are not that image: another project name or path, other
applied defaults (`project_description.json` `config_defaults`), another target or
chip ID, a second ELF in the build directory, an image without its ELF hash, any
layout other than bootloader `0x1000`, partition table `0x8000` and
`motorcontrol_can_probe.bin` at `0x10000` with dio/80m/4MB in both `flash_args` and
`flasher_args.json`, `sdkconfig` drift from the four defaults files or a missing
board or smoke value of the gate, compiler inputs without `FirmwareSmoke.cpp` or
with any `examples/s2_bench` source, another cross compiler, and a project version
(`git describe` at configure time) that does not name `HEAD`. A directory that
another project configured is refused before building. The USB identity, target
MAC, single write, no erase, no eFuse and no-retry rules of the bench upload apply
unchanged. The record, by default `docs/bench/<UTC>-s2-smoke-upload/build.json`,
names the selection, its ELF SHA-256 and every check. Without `--app` the tool
builds and flashes `examples/s2_bench` exactly as before, and `--check-ping`
accepts only bench records.

[`s2_smoke.py`](../scripts/s2_smoke.py) first reads that record: a flashed smoke
record made through the same USB serial, with the ELF SHA-256, project, SDK
version and a retained `sdkconfig` matching its hash and naming the two nodes. It
then requires the recorded ESP-Prog-2 uniquely on the port and opens it with DTR
and RTS deasserted, so opening drives neither EN nor BOOT. It requires the passive
line `MotorControl-CAN: board accepted; CAN inactive until explicit start.`, then
within 2 s, the optional reset line and the `SMOKE ready` line whose `elf=`, `idf=` and
`project=` equal the record, then 0.5 s with no further byte. Only then does it send
one `G`. It captures until `SMOKE done` or another terminal line within `--seconds`
(default 30) and writes `rx.bin`, `rx.txt` and `request.json` to the new directory.
It passes only when the image line after the start names the recorded image again,
the start reports `start=ok running=1 transceiver=normal-requested`, both nodes
report `identity=ok` and the image counted no other byte. Exit status 2 means
nothing was sent, 1 that `G` was sent and a check failed or the capture ended early.
Nothing is sent when the passive line is missed or another first line appears (the
bench image's `S2_BENCH ready`, a fixture or failure banner, or a `SMOKE` line,
including a ready line before the passive line). The same holds for a missing,
malformed or `identity=unconfigured` ready line, a ready line naming another ELF,
IDF version or project, and any byte during the quiet interval. The image prints
these lines once per boot. A ping after an upload captured no boot banner
(2026-11-06), so lines printed after the upload's reset do not reach a port opened
later; such a run records `passive_state_missed`. `--reset-en` resets the board once
after the port is open: RTS asserted pulls EN low for 0.1 s while DTR stays deasserted,
so IO0 stays high and the chip boots its application, the hard reset esptool performs
after an upload. Without it the runner never moves DTR or RTS, and the board must be
reset by hand (EN button or power) while it waits. Offline tests (`s2_flash_test.py`, `s2_smoke_test.py`)
use fakes only; they are not a smoke result.

### Read refusal reports

When the bus owner refuses a prepared read field, the firmware appends
`admission=INVALID step=2` or the corresponding reason and one-based step
to the failed `SMOKE` identity line, local `SOAK_OP`, acquisition `EVIDENCE`
or discovery `DISC_T` record. Earlier answers still count toward completed
transfers. The refused step has no SDO result of its own.

The [smoke parser](../scripts/s2_smoke.py) and [bench parser](../scripts/s2_evidence.py)
accept earlier captures without these fields. Offline replay reports a
consistent local refusal as `failed-evidence` and includes `read_refusal`
in the acquisition summary. The refused step follows the last successful
transfer, or starts at one if there were none. An absent pair gives no
owner refusal reason. See the [application contract](native_application.md#responsibilities-and-explicit-read-flow)
for the distinction between local refusal, a stale binding and deadline expiry.

## Shared-image console on the OPTAK S2 board

`check_firmware.py --target idf-s2-optak-console` builds `examples/probe_idf` with
`sdkconfig.defaults` and `sdkconfig.optak_s2` only. It requires the OPTAK board
values, `# CONFIG_MOTORCONTROLCAN_SMOKE_HOOK is not set`, no line for the smoke node
and width options (they depend on the hook), and the shared inputs without
`FirmwareSmoke.cpp`. The default `EspProbeMain` turn then services the shared
`ProbeConsole` on UART0. It requests silence at boot. The `startup start` command
can open CAN and start drive checks. For an eligible selected axis, the shared
entry can attach settings, commissioning and motion helpers. The target is a
separate bench image outside `--target all`.

The recorded console procedure below uses the same
[reset diagnostic](#shared-smoke).

```text
python scripts/s2_flash.py --flash --app probe-idf-optak-console --port COM15 --serial 94A990398B40
python scripts/s2_console.py --port COM15 --serial 94A990398B40 --artifact docs/bench/<UTC>-s2-console-upload --reset-en --script scripts/console_scripts/local_routes.txt --output NEW_CONSOLE_DIRECTORY
python scripts/s2_console.py --port COM15 --serial 94A990398B40 --reset-en --script scripts/console_scripts/soak.txt --soak 14400 --output NEW_SOAK_DIRECTORY
```

`s2_flash.py --app probe-idf-optak-console` applies the upload rules of the smoke
image to this gate, in `.build/s2-console-live`. Because both images are the same
IDF project, a build directory configured with other defaults is refused before
building: a reused `sdkconfig` would keep the smoke hook.

[`s2_console.py`](../scripts/s2_console.py) runs one bounded session on the recorded
ESP-Prog-2 (USB serial `94A990398B40`) on `COM15` only, opened with DTR and RTS
deasserted. With `--reset-en` it pulses EN once as `s2_smoke.py` does. It sends
nothing unless the inactive banner appears within `--boot-seconds`.
The optional reset diagnostic must follow within 2 s. The last startup
line must be followed by 2 s of silence. Any JSON, `SMOKE` line, partial
output or other banner during that interval refuses the session.
`--no-boot-line` attaches to a running image instead. It requires 0.5 s
of initial silence, then sends only LF `@9` LF, which the bench and smoke
images ignore. It requires exactly one timely `invalid_line` error reply
with ID 9, the expected fields only, and 0.3 s of silence.
Boot output during attachment or an incomplete line prevents script execution.
Script lines are sent as written plus LF;
`!hex:` lines send raw bytes for damaged, overlong, CR or CRLF input; `{op}` names the
latest accepted operation. The runner reproduces `ProbeConsole::feed` framing, so it
knows which lines the image sees and the ID each reply carries. By default it waits
for each line's final record (a reply, or a terminal after an accepted reply);
`--gap-ms` and `--burst` pace without waiting. Every JSON record is checked against
the rules in `scripts/console_jsonl.py`, which `test/console_protocol_test.py` also
applies to the native transcripts. Missing, late, duplicate, malformed, oversize,
out-of-order and unsolicited records and final-record latency are counted. A
startup or failure diagnostic observed during the session stops further writes.
This includes a reset that interrupts a JSON record. Bytes already sent cannot be
withdrawn. If the read ends partway through a possible boot marker, the
runner waits up to 0.3 s before the next write. An unresolved fragment
stops the script without establishing a reset. A complete marker in an
unfinished record can stop a burst even if a later fragment would complete
a valid quoted string. `--account` reads `drv` before
and after the script; a `--burst` run then passes missing replies only when the
image's `consoleDropped` counter accounts for them. `--soak SECONDS` repeats the
script with fresh IDs and appends one summary per minute to `minutes.jsonl`. Every
run writes `rx.bin`, `timeline.jsonl` (each line's first- and last-byte host
times), `tx.jsonl`, `request.json` (revision, script SHA-256, arguments, USB identity,
UTC times) and `summary.json`. Exit status 0 means every check passed, 1 that a check
failed or the run was interrupted after sending, 2 that nothing from the script was
sent. [`local_routes.txt`](../scripts/console_scripts/local_routes.txt) exercises the
prompt 40 local routes, the prompt 41/42 refusals and adversarial framing, with the
outcome expected from the code beside each line;
[`soak.txt`](../scripts/console_scripts/soak.txt) is a read-only inspection mix.
`s2_console_test.py` drives the runner against a fake board; a console session
qualifies no CAN, drive or motion behaviour.

## Arduino S2: blocked by the pinned package

`pio run -e probe_cli_s2_compile` (board `esp32-s2-saola-1`, DIO, USB mode 0)
fails with exactly one error, the S2 platform guard
`S2 UART0 platform requires the SDK console disabled for exclusive ownership`.
The guard is correct for this package and stays:

- The pinned `framework-arduinoespressif32-libs` 5.5.5+sha.b774170ff46 `esp32s2`
  libraries are prebuilt with `CONFIG_ESP_CONSOLE_UART_DEFAULT=y`,
  `CONFIG_ESP_CONSOLE_UART=y`, `CONFIG_ESP_CONSOLE_UART_NUM=0` and
  `# CONFIG_ESP_CONSOLE_NONE is not set` (`esp32s2/sdkconfig` lines 1455-1462;
  the compiled `dio_qspi/include/sdkconfig.h` lines 620-624), with
  `CONFIG_LOG_DEFAULT_LEVEL_ERROR=y` and `CONFIG_ARDUHAL_LOG_DEFAULT_LEVEL_ERROR=y`.
- ESP-IDF 5.5.5 `esp_vfs_console/vfs_console.c` registers that UART as stdout at
  startup (`init_vfs_console`). `esp_driver_uart/src/uart_vfs.c` `uart_tx_char`
  writes UART0's FIFO directly with an unbounded busy wait for space, outside the
  UART driver and its TX mutex. Any precompiled SDK error log therefore writes
  into the same FIFO as the platform's protocol bytes, and can wait without bound.
  Exclusive ownership and the bounded-call argument both fail.
- Arduino `cores/esp32/main.cpp` `loopTask` calls `Serial0.setPins` before
  `setup`; with no driver installed this only stores pins
  (`esp32-hal-uart.c` `uartSetPins`). Arduino itself is not the conflict; the
  prebuilt SDK console is.
- The package's only ways to change that configuration are not usable here.
  `custom_sdkconfig` rebuilds the shared global `framework-arduinoespressif32-libs`
  package in place, and deletes and reinstalls both framework packages from the
  network when the stored configuration differs (platform
  `builder/frameworks/arduino.py`, `check_reinstall_frwrk`, `safe_framework_cleanup`
  and `call_compile_libs`). `framework = arduino, espidf` (Arduino as an IDF
  component) resolves more than fifteen managed components, most with range
  versions, through the component manager (`framework-arduinoespressif32/idf_component.yml`).
  Both change the pinned dependency set; neither was run.

Undefining SDK macros, removing the guard or silencing the console's output would
hide this conflict rather than resolve it. The shared S2 image is therefore built
with ESP-IDF only. `python scripts/check_firmware.py --target arduino-s2` reproduces
the blocker and reports status `blocked`; it is not part of `--target all`.
Arduino S2 needs either a pinned Arduino S2 library build with
`CONFIG_ESP_CONSOLE_NONE`, or a reviewed, pinned Arduino-as-component
configuration with the same UART0 pins.

## Bounded I/O and resources

| Resource | Current bound / evidence |
| --- | --- |
| Owner task | One static pinned task with a 16384-byte internal stack. Board defaults select priority 1 and core 1 on S3 or core 0 on S2. |
| Shared application I/O | 64 input bytes / 512 output bytes; 8 reads / 16 writes per turn |
| USB SDK rings | RX 256 / TX 1024 bytes, plus SDK internal allocations |
| USB callbacks | One zero-tick single-byte read/write attempt; no flush or host wait |
| S2 UART | RX 256 bytes / TX FIFO only; one-byte callbacks, exclusive UART0; no SDK console or event queue |
| Silent input | One application GPIO, two SDK calls per request; requested level only |
| CAN ingress/TX | Application-selected RX depth 1..16. SDO, NMT, SYNC and RPDO share a pool of SDO channel count + 2 copied TX slots (four by default), with one active SDK frame. Four separate raw TX slots share the same controller. |
| SDO channels and sessions | `MOTORCONTROLCAN_SDO_CHANNELS`, default 2: one channel, reservation, urgent slot and `ProbeApp` session per axis route |
| Per `CanBusOwner::service` call | RX 8, TX 2, reports 8, starts 2, recovery poll 1 maximum. A worker pass can also run TX/start-only dispatch calls. |
| Console line and records (prompt 58) | 832-byte input line with its NUL; one 769-byte record line buffer for `record show`, `save` and `restore`; `EspRecordStore` keeps one NVS string per axis and slot in the namespace `mcc_records` (Arduino: Preferences over the same NVS), written or read only on `record save` or `record restore`; nothing restored at boot. Sizes are host estimates |
| Diagnostics | Existing 24 copied owner records; no second authoritative receive path |
| Acquisition history | One retained record: up to 15 full terminals / 64 traffic copies, initial/final owner counters/resources and observed service gaps; loss interrupts acquisition |
| Smoke check | One 240-byte pending line; one read in flight; nine identity fields per node |
| Separate S2 raw history | 20 terminals / 96 traffic copies / 16 post-terminal tail copies; fixed inventory, same owner, never concurrent with typed acquisition |

Full output preserves queued suffixes and increments SDK-byte refusal accounting.
Full input drops newest consumed bytes with `ProbeIoStats::inputDropped`; it
does not parse or execute them. SDK USB RX ring overflow is not publicly counted,
so this counter is not total physical USB loss. The platform retains original
install/uninstall errors. SDK lifecycle allocation/internal locks and its CAN RX
ISR have no established elapsed-time bound. Capacity counts are not timing or
physical qualification guarantees.

### Capacity set

Both firmware builds use the one capacity set of the adapters and examples
([Capacity.h](../adapters/canopennode/Capacity.h), described in the
[owner guide](can_owner.md#capacity-set)). The defaults keep two SDO channels and the
sizes the S2 memory report measured. Set another count for the whole image only:

- ESP-IDF reads the `MotorControl-CAN adapter capacity` menu from the installed bus
  component. For eight channels, set `CONFIG_MOTORCONTROLCAN_SDO_CHANNELS=8` in an
  `sdkconfig.defaults` fragment. The component exports its capacity definitions to
  `main`, where the example applies its own `MOTORCONTROLCAN_CAN_*` board definitions.
- PlatformIO applies environment-wide `build_flags` to the library and application.
  Set `build_flags = ${env.build_flags} -DMOTORCONTROLCAN_SDO_CHANNELS=8` for eight channels.

Each additional channel needs internal RAM for the adapter, owner and any
session the application places. The [fixed S2 fixture recipes](../examples/s2_bench/BenchNodes.h)
use two drives. Typed trials and console motion resolve their wire addresses
through the runtime node table. Compiling more channels does not qualify
additional drives.

The [two-node S2 capture](reports/2026-11-02_s2_live_connection.md) completed
20 raw uploads per node, with 40 RX/40 TX, zero reported CAN errors/drops and
9852 bytes minimum remaining stack. Those are short-run observations of the bench
image and fixture. Both `1009` and `100A` indicated one byte rather than EDS
U16; the raw collector retains `0x0C` and `0x20` without inferring version,
operation mode or standstill. The typed identity read defaults to the EDS U16
widths and fails there; `IdentityWidths::MEASURED_U8` is an explicit option. No PDO write was performed.

## Build and inspect

Use the [Arduino instructions](../examples/probe_cli/README.md) or
[native-IDF instructions](../examples/probe_idf/README.md). The separate
[IDF component consumer](../test/idf_consumer/README.md) copies only the portable
core into an isolated directory; it is a different gate from standalone firmware.

```text
python scripts/check_firmware.py --target arduino --pio "path to pio" --build-dir ".build/Arduino firmware"
python scripts/check_firmware.py --target idf --idf-path "path to esp-idf" --idf-python "path to IDF Python" --build-dir ".build/IDF firmware"
python scripts/check_firmware.py --target idf-s2 --idf-path "path to esp-idf" --idf-python "path to IDF Python" --temporary-root "existing short temporary path" --build-dir ".build/IDF S2 firmware"
python scripts/check_firmware.py --target idf-s2-optak --idf-path "path to esp-idf" --idf-python "path to IDF Python" --temporary-root "existing short temporary path" --build-dir ".build/IDF S2 OPTAK firmware"
python scripts/check_firmware.py --target idf-s2-optak-console --idf-path "path to esp-idf" --idf-python "path to IDF Python" --temporary-root "existing short temporary path" --build-dir ".build/IDF S2 OPTAK console"
python scripts/check_firmware.py --target s2 --idf-path "path to esp-idf" --idf-python "path to IDF Python" --temporary-root "existing short temporary path" --build-dir ".build/S2 firmware"
python scripts/check_firmware.py --target component --idf-path "path to esp-idf" --idf-python "path to IDF Python" --build-dir ".build/IDF consumer"
python scripts/check_firmware.py --target arduino-s2 --pio "path to pio" --build-dir ".build/Arduino S2 blocker"
```

| Selector | Project and configuration | Checked beyond ELF/BIN and shared inputs |
| --- | --- | --- |
| `arduino` | PlatformIO `probe_cli_compile`, S3 fixture | `xtensa-esp32s3-elf-` compiler, Arduino core compiled, exact checkout inputs with `examples/probe_cli/main.cpp`, no bench or smoke source |
| `arduino-s2` | PlatformIO `probe_cli_s2_compile` | Reports `blocked` on the console guard; never a pass today |
| `idf` | `examples/probe_idf`, S3 fixture | Target, compiler, resolved sdkconfig (8 MB flash; `CONFIG_SPIRAM` absent because no PSRAM component is built), exact checkout inputs, no bench or smoke source |
| `idf-s2` | `examples/probe_idf`, S2 fixture (4 MB DIO) | Same, for esp32s2, with `CONFIG_SPIRAM` `is not set` |
| `idf-s2-optak` | `examples/probe_idf` + `sdkconfig.optak_s2` + `sdkconfig.optak_s2_smoke` | Same, every board and smoke value, `FirmwareSmoke.cpp` compiled, no bench source |
| `idf-s2-optak-console` | `examples/probe_idf` + `sdkconfig.optak_s2` (bench image, not in `all`) | Same board values, smoke hook `is not set` and its options absent, no `FirmwareSmoke.cpp` or bench source |
| `s2` | `examples/s2_bench` (special bench image) | Target, compiler, resolved sdkconfig, bench entry and raw collector, exact checkout inputs outside the bench project |
| `component` | Isolated portable core consumer | Target, compiler, exceptions/RTTI off, exactly the staged core and consumer, no checkout file |

Run in the exported pinned IDF environment for SDK builds. `--target all` performs
every gate except `arduino-s2` and the bench-only `idf-s2-optak-console`. The checker records commands, versions, artifacts,
the shared inventory and actual compilation inputs. ELF/BIN outputs and the exact
expected checkout input files are required: a missing one, and any other checkout
file compiled (a second parser, a renamed bench copy), fail the gate; SDK, toolchain
and build-directory files are not checkout inputs. A required disabled option must
appear as `is not set`; only a reviewed absence passes as absent. Missing tools and
failed builds return nonzero.
SDK compilation uses short external temporary roots to avoid the Windows
compiler's dependency-file path limit; `--temporary-root` selects an existing
short parent path explicitly.
Images, maps, SDK logs and compiler databases are retained in the requested
run directory before temporary sources/build caches are released. Failed SDK
builds also retain resolved configuration, SDK logs and available CMake configure
diagnostics without requiring an ELF. An evidence-copy failure cannot replace
the original build failure; if the build otherwise succeeded, the copy failure
fails the gate. Dependencies are provisioned
explicitly, and no build command opens a serial/CAN interface. Retained log paths
and actual measured build sizes belong in the stage report. SDK-free native
quick/full gates remain in [the verification table](verification.md).

Prompt53 adds a separate [storage placement compile fixture](../examples/storage_placement/README.md)
for S2/S3 with and without PSRAM. Only cold archival bytes use the explicit startup
allocator and internal fallback; controller, RX/TX, session/stop and task storage
remain internal. [The storage report](reports/prompt_53_storage.md) records resolved
configuration and sizes. [Concurrent axes](multi_axis.md) use the same owner and
application on both firmware paths. The [timing report](reports/prompt_54.md)
distinguishes host timing from measurements on the fixture.

<a id="boot-recipe"></a>

## Checked startup, application settings and reset history

For the reviewed exclusive two-CL86-C fixture, an explicitly configured board can select
`CONFIG_MOTORCONTROLCAN_STARTUP_CHECKS` in ESP-IDF or `MOTORCONTROLCAN_STARTUP_CHECKS`
in the Arduino board build. For Arduino the macro's presence selects the option,
even when defined as zero. Omit it to keep automatic checks disabled.
A compile-only fixture keeps CAN disabled. The checked application
requests STOP on a fitted line, initializes its own NVS store before CAN opens, loads the
newest valid axis table, and opens the local controller. A 500 ms passive window and a
10 s per-axis acquisition budget are board policy. Every configured axis is probed even
when no boot-up or heartbeat has arrived. A boot-up fact ceases to qualify current NMT
state after the lane's host evidence-age cap, which is separate from the passive window:
500 ms while the lane's producer heartbeat is disabled or not yet read, then the larger of
500 ms and 1.5 times the producer time (1017:00) its check read. CiA 301 only requires a
consumer time longer than the producer time; 1.5 is a common choice. `startup age AXIS
auto|MS` sets one lane's cap explicitly in RAM (`StartupChecks::setAge`).

The table's compiled recipe uses the measured CL86-C product, observed mode/ramp, DI
assignments, heartbeat and all eight raw PDO mappings. This is an expected configuration,
not a claim of current or production-qualified firmware. The reviewed narrow PDO uploads
receive exact one-use read grants. Product mismatch prevents READY; firmware differences
are reported. Each required axis must pass. A missing optional axis is reported and excluded.
No startup download, NMT Start, enable, fault clear or move is issued. Configuration
changes must use explicit reviewed existing commissioning workflows. Startup write opt-ins
remain unsupported in this example.

`config set` edits a pending table, `config load` selects persistent contents and
`config defaults` selects the compiled recipe in RAM. They do not rebind live slots.
Applying a changed route requires a new boot with exclusive route premises. The table
contains independent command/gear/feedback scales and limits. Initial shared selected-axis
attachment uses the supplied units and native command bounds. The typed runtime checks
the configured motor RPM cap and absolute native bounds. The shared motion helper checks converted rates and position endpoints, including relative/replacement requests. Existing measured operation
qualification remains required.

`config save` and `log save` require positive, recent released observations for all axes,
quiet owner work and no active/pending SYNC. The record-save route has the same guard.
An unknown or unreachable axis prevents a flash write. Each refusal names the first
failing condition with `startup end`'s reasons, and a `release_*` reason names its lane
(`StartupChecks::releaseCheck`; evidence that is only older than the 10 s budget is
`release_stale`, with its age; backlog S31, 2026-12-15). Firmware NVS uses `mcc_app`, keys
`axis_a`, `axis_b` and `events`; writes are committed explicitly or through Arduino
Preferences, and errors never trigger partition erase. A/B records have a magic, record
and schema version, monotonically increasing serial and CRC-32. Schema 3 (2026-12-15) adds
the startup expectation policies and ranges in the former reserved tail, so the record size
is unchanged; schema 1 and 2 records load with each enabled comparison as `exact`
([CLI contract](cli_contract.md)). Invalid records are
reported, defaults are used when neither record is usable, and no automatic save occurs.

On a reboot or a lost-and-returning axis, the startup application fences that lane,
requests one stop of the other lane if selected by policy, and repeats the read check
through the same owner. When a boot invalidates the SDO channel the configured reuse
policy controls reopening; the application never replays a drive write. A fresh pass
requires explicit `startup ack AXIS` before motion admission. The stop or continue choice
is frozen at `startup start`. The MCU reset reason is printed and retained with the
newest sixteen events in RAM. The optional event snapshot is an explicit diagnostic
copy that nothing in the examples reads back, so after an MCU reset `log show` lists only
the new boot (backlog S30). A software or watchdog reset does not restore a commanded motor state. The attached `log reset-test` route requires the same released/no-SYNC guard. The task-watchdog form requires an SDK subscription and panic-on-timeout enabled; otherwise it refuses.

The S2 bench exposes the same commands after `c` and `o`; the startup storage is placed
on demand to preserve the legacy fixture's constrained internal RAM. During commissioning a configuration change still invalidates motion and release
evidence immediately. Startup queues the affected node's recheck until commissioning
finishes. Starting a probe between two readbacks would take over the same session.
Checks on other nodes can continue. Once checked
startup is selected, raw bench commands that could bypass its gate are refused, `T`
armings included, until a granted `startup end`; use the shared console. A failed placement reports unavailable startup
storage. Since 2026-12-11 the S2 firmware attaches each startup-table node's console axis
itself once the recipe is idle and no longer holds the node, and again after a reboot
recheck, so the drives are operated without an arming or an MCU reset. Attaching sends
nothing and prints `CONSOLE startup axis node=N lane=L attached; motion_allowed=0|1,
nothing sent`. `mode` and `motor-release` are explicit commands outside the startup
motion gate, so a drive that powers up enabled can be released before `startup ack`;
enabling and motion still need the pass or the acknowledgement, and moves, velocity and
console stops still need an arming's prerequisites. The selected node is placed first; when
the heap holds only one startup axis, selecting the other node (`useaddr N`) detaches an
idle axis that holds no result and attaches the selected one, again sending nothing.

`startup end` (2026-12-14, `ProbeConsole::endStartup`) leaves checked startup once every
controlled lane has released evidence from the recipe's state read no older than the
per-axis budget and no owner work, SYNC, runtime job or retained result remains. It sends
nothing, enables nothing, clears no fault or report and gives each lane its earlier
evidence-age cap back; the motion gate, reboot recheck and stop-other-axis request end
with it, and the flash writes are refused until a new `startup start`. After a release
the path is `startup start continue`, then `startup end`. The S2 then admits the raw bench
letters and `T` routes again and gives back each startup-placed axis that no arming named,
printing `CONSOLE startup ended; node=N detached, nothing sent`. Its `u` then gives the
placed recipe back with the console (backlog S71), unless an unsettled `config` edit keeps
it. An application that places the recipe on demand passes a release callback to
`ProbeConsole::setStartupPlacement`; `releaseStartup` calls it only for a recipe that is
not engaged, not running and holds no unsettled table edit. The
[CLI contract](cli_contract.md) lists its refusals. The
ESP-IDF and Arduino probe
applications attach their selected axis through `SelectedAxis` and are unchanged. See
the [S2 bench README](../examples/s2_bench/README.md#shared-console).

## Runtime inventory and memory

The applications share the fixed-capacity `RuntimeNodeTable` and the `nodes` commands. Inspect capacity with `nodes` and enumerate slots from zero with `nodes slot SLOT`. Use `nodes add 42 monitor-only` for a passive declaration, then `nodes remove 42` when its slot is idle. Both operations are local.

`memory` reports internal and 8-bit-capable heap total, free, minimum free and largest allocatable block. These capability views overlap. It also reports the CanTask stack, the SDK's live task count (`task_total`) and the number of measurable tasks (`task_pages`). Read each `memory task INDEX` from zero through `task_pages - 1` for its SDK name, configured stack bytes and minimum free stack bytes. Each page scans one stack. The firmware recognizes the CAN worker, each idle task, the FreeRTOS timer daemon and, when present, the SDK IPC and high-resolution timer tasks and Arduino loop task. A higher SDK count identifies transient or additional tasks outside that inventory.

`memory node SLOT` reports compiled channel and table costs and the slot's allocated session, motion, axis and record store. `memory node SLOT blocks` breaks out commissioning, the drive-terminal helper and its separate workspace, compact archive and any separately allocated live export, archive descriptor and board dispatch slot. The generic probe's axis allocation contains its session, motion, record store, commissioning and drive-terminal helpers (`axis_composite=true`). The S2 places those supported helpers separately. The detailed `placed_total` counts these board-specific blocks once. Fixed core arrays, shared route/console storage, unassigned reservations and allocator overhead are outside this total.

The S2 defaults to 2,000,000 baud on UART0 between the MCU and the ESP-Prog-2. The two-drive fixture passed at 921600, 2,000,000 and 3,000,000 baud; the default moved from 3,000,000 for the backlog S45 byte-loss comparison. [Rate measurements](bench/20261202-p75-runtime/README.md). The byte loss came from the ESP-Prog-2's factory firmware; the bench probe runs esp-usb-bridge `09a1604` since 2026-12-08, which still drops bytes after a 100 ms host stall ([record](bench/20261208-attended/README.md)).

Set `MOTORCONTROLCAN_CONSOLE_BAUD` for the firmware and pass the same `--baud` to the host. The S3 uses its USB Serial/JTAG interface. The CAN controller bitrate has its own setting.

## Reference repair policy on the CAN worker

The ESP application binds caller-owned `NodeSupervisor`, `SupervisedTransfer` and `SupervisorRecovery` storage to `CanRuntimeMotion::attachRepair`. The shared worker samples health before selecting the next command. UART delivery can be blocked while supervision continues. Open the common console with `o` on the S2 bench image. Inspect `repair bus`, then `repair status 0` and `repair status 1`. Repeats, automatic reconciliation, automatic clearing and scheduled controller restart start disabled. [Configuration and evidence fields](cli_contract.md#reference-repair-policy)
