# MotorControl-CAN

A C++11 library for stepper and servo drives on CAN. Common motion is motor- and
protocol-neutral: an application states exact targets in its own units and runs typed,
caller-timed operations for one or several axes. CANopen/CiA 402 is the first protocol
backend, and the Lichuan C profile, starting with the CL86-C drive, is the first
implemented drive family.

The installed core uses caller-owned contexts and supplied events. It performs no I/O,
allocation, clock reads, sleeps or automatic retries. Applications own the CAN
controller, time, scheduling, retries and retained results. Startup, selection, probing
and recovery never enable, move, save or reconfigure a drive by themselves.

This is a **development candidate**, version **0.1.0**, not a published or physically
qualified release. `library.json` is the version authority.

## Current scope

| Layer | Implemented | How it is checked |
| --- | --- | --- |
| Installed core, `MotorControlCAN::MotorControlCAN` | Exact units and axis/reference conversion; Classical CAN frames; CANopen SDO, NMT, SYNC and PDO values; the common axis interface; Lichuan C typed reads and settings, enable, release, mode select, stops, fault clear, position and angle moves, finite velocity, changes during motion, homing, discovery, persistence, node setting, command RPDO and measured records | Native tests, installed and exported consumers, strict Doxygen |
| Optional MotorControl-CAN-Bus package | Pinned CANopenNode adapter; one CAN owner per interface with SYNC service, self-repair primitives and protocol domains; Lichuan axis binding; ESP32-S2/S3 TWAI adapter | Native fake-controller tests and isolated package consumers |
| Example application | One application and console shared by Arduino and ESP-IDF; native runtime, CAN task, headless jobs, I/O and SP706 watchdog, startup storage, runtime node table, repair policy, S2 bench image and Python runners | Firmware compile gates for S3 Arduino/IDF and S2 IDF; Arduino on the S2 is blocked by the pinned package |
| Hardware | ESP32-S2 bench with two CL86-C specimens of one firmware | Communication, enable, position moves, velocity, stops, fault clear and SYNC runs observed on these specimens only; many recent example changes are host-tested only |

Operations whose drive behavior is not measured stay behind explicit gates that are
closed by default. A bench observation is specimen evidence: it does not qualify another
firmware or the related OL86-C, CL57-C and OL57-C drives. Nanotec N5 and maxon EPOS4 are
test-only design contrasts, and further manufacturer families are planned work.
Proprietary CAN and CAN FD need their own protocol milestones. PDO remapping beyond the
fixed TPDO1, asynchronous controlword RPDO and [isolated RPDO2 target trial](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/sync.md#target-only-experiment),
same-cycle sample provenance, synchronized starts, homing and wired
switch trials, ESP32-S3 and PSRAM boards and related models remain open.

The [audit findings](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/backlog.md)
list confirmed defects, hardware questions and the evidence needed to close each one.
See the [driver progress table](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/prompts/driver/PROGRESS.md)
for execution order, the [roadmap](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/roadmap.md)
for planned work and the [feature gates](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/device_conflicts.md)
for operating prerequisites.

## Install and use the native core

Requirements: CMake 3.19+, Ninja and a C++11 compiler. From the repository or
exported core source root, these commands need no Python, SDK, CANopenNode,
sibling checkout or connected board. They work in PowerShell and POSIX shells.

```text
cmake -S . -B .build/core -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF "-DCMAKE_INSTALL_PREFIX=./.install/core"
cmake --build .build/core
cmake --install .build/core
```

Create `consumer/main.cpp` with this complete offline example. Its scales are
illustrative host data, not measured CL86-C mechanics. It emits no CAN requests.

```cpp
#include <MotorControlCAN/Axis.h>
#include <cstdio>

int main() {
    namespace M = MotorControlCAN;
    M::AxisConfig axis;
    axis.binding.logicalAxisId = 9;
    axis.binding.endpoint.protocol = M::Protocol::CANOPEN;
    axis.binding.endpoint.profile = 1;
    axis.binding.endpoint.address = 1;
    axis.binding.bindingGeneration = axis.binding.configurationGeneration = 1;
    axis.units.commandStepsPerMotorTurn = M::UnitScale(4096, 1, M::ScaleSource::ASSUMED);
    axis.units.motorTurnsPerLoadTurn = M::UnitScale(3, 2, M::ScaleSource::ASSUMED);
    axis.units.millimetresPerLoadTurn = M::UnitScale(20, 1, M::ScaleSource::ASSUMED);
    axis.originKnown = true;
    axis.originSource = M::ScaleSource::ASSUMED;
    M::PositionRequest request;
    request.value = M::Rational(5);
    request.unit = M::PositionUnit::MILLIMETRES;
    request.frame = M::CoordinateFrame::LOAD;
    request.configurationGeneration = 1;
    M::PreparedTarget target;
    const M::Status status = M::preparePosition(request, axis, nullptr, target);
    if (!status) {
        std::fprintf(stderr, "%s: %s\n", M::errToString(status.code), status.msg);
        return 1;
    }
    std::printf("5 load mm -> %lld command increments\n",
                static_cast<long long>(target.effectiveNative));
    return target.effectiveNative == 1536 ? 0 : 2;
}
```

Create `consumer/CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.19)
project(Quickstart LANGUAGES CXX)
find_package(MotorControlCAN CONFIG REQUIRED)
add_executable(quickstart main.cpp)
target_link_libraries(quickstart PRIVATE MotorControlCAN::MotorControlCAN)
set_target_properties(quickstart PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF)
```

From the same source root, build and run it (append `.exe` on Windows):

```text
cmake -S consumer -B .build/consumer -G Ninja "-DCMAKE_PREFIX_PATH=../.install/core"
cmake --build .build/consumer
.build/consumer/quickstart
```

The prefix above is relative to the consumer source directory. For another
directory layout, pass the absolute installation prefix. The
[native package guide](docs/getting_started.md) covers custom and relocated installs,
source consumption and the optional ESP-IDF component.

## Read, move and stop with supplied evidence

For a single reviewed halt option upload, use `DriverGroup::HALT_OPTION`
and checked `getDriver` as in the [offline settings example](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/driver_settings_preview/main.cpp).
The signed code gives no permission to poll, change the option or infer
stopping behavior. The same example reads `DriverGroup::ALARM_RESET` and
`DriverGroup::POSITION_CLEAR` with separate one-use uploads. The raw U16
values of `2301` and `2302` cannot confirm a reset or establish home.
Keep the example supervisor's optional clear policy off for unidentified
or restart-only faults. A conflicting emergency report blocks its reset
even when `603F` reads FF05. Matching codes alone cannot authorize a clear.
Enabling can move the shaft at word 7 before a new target.

From a **full checkout**, after the install above:

```text
cmake -S examples/position_preview -B .build/position -G Ninja "-DCMAKE_PREFIX_PATH=../../.install/core"
cmake --build .build/position
.build/position/position_preview
```

This example uses only the installed core: exact preparation,
`prepareIdentity`/`nextRead`/`advanceRead`,
`prepareMoveAbsolute`/`nextMove`/`advanceMove`, and
`prepareStop`/`nextAction`/`advanceAction`. It checks missing-evidence rejection, then
runs a simulated move and stop using supplied service results. Its
[source](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/position_preview/main.cpp)
labels the invented observations; they authorize no device traffic. Real work goes
through one application owner. Retain the original operation result even when a later
stop succeeds. An acknowledgement is distinct from physical movement or standstill, and
local cancellation is not a motor stop.

When a wrapped target exactly matches the current orientation, `preparePosition`
preserves the reference. If binary32 rounding would change that endpoint,
preparation fails with `AxisError::AMBIGUOUS` even within the rounding tolerance.

The [read guide](docs/reads.md), [axis contract](docs/axis_contract.md),
[position parameters](docs/position_parameters.md), [drive actions](docs/drive_actions.md)
and [stop contract](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/stop_actions.md)
define units, gates, lifetimes and failures. Repository examples are excluded from the
core archive; the README consumer above is self-contained.

## Run a drive through the bus package

From the checkout, export a matched pair of source packages:

```text
python scripts/export_package.py MotorControlCAN-0.1.0.zip
python scripts/export_package.py --component bus MotorControlCANBus-0.1.0.zip
```

Another firmware can build directly from these two archives. Link
`MotorControlCAN::CanBusOwner` for the owner, the Lichuan binding and the common axis
session, and add the TWAI component for ESP32-S2/S3 firmware. The
[bus installation guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/packaging/bus/README.md)
lists the CMake targets, PlatformIO manifest, ESP-IDF dependencies, capacity settings and
licence files.

For a small firmware consumer, start with the [standalone ESP-IDF example](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/minimal_idf/README.md).
It uses just these two packages and ESP-IDF on an ESP32-S3. CAN stays inactive
until configured. The optional single read demonstrates the owner service loop,
a deadline, the checked mode getter and controller shutdown without drive writes.

The [one-axis program](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/minimal_axis/main.cpp)
binds one common axis, reads its mode, enables, moves, halts and releases, checking each
admission and terminal. The
[native application guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/native_application.md)
shows how to build and run it and how to submit work from another task.
[Concurrent axes and group stop](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/multi_axis.md)
use one owner with independent per-axis results.

## Firmware and Python tools

The [forward velocity record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/velocity.md#forward-trial-admission)
remains closed. `checkForwardVelocityTrial` checks the exact request, current
loop, subdivision and polling schedule before preparation. The two later
30 rpm trials lack a shaft witness during enable.

The [December bench records](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261210-attended/README.md)
show node 1 retaining selected settings after power cycling and changing state
after factory restore. The S2 bench can inspect the raw persistence word with
one reviewed upload per node per boot. A value of 2 alone cannot prove that
flash programming finished or that any particular setting survived.

[Node 2 retained its one-second heartbeat and position target](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector)
after a cold restart. Actual position went from 1,000 to zero while the
target stayed at 1,000. Re-establish the position reference before enabling
motion. On node 1 a type-1 RPDO changed the readable target before SYNC.
A common SYNC start for two drives remains unverified. The
[Shutdown trial](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/sync.md#shutdown-trial)
showed node 1 changing status before the next SYNC even with a priming frame.

The full checkout supplies one application and console with thin Arduino and ESP-IDF
entry points. Default compile fixtures leave CAN inactive, and a configured image boots
with the controller stopped until an explicit start. Follow the
[firmware guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/firmware_examples.md)
for the pinned Arduino 3.3.11 / ESP-IDF 5.5.5 builds (pioarduino 55.03.311), board pins,
the I/O and watchdog examples and controller start. Building does not flash or qualify
hardware. The separate S2 bench image has its own evidence controls; the
[bench record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/hardware_bench.md)
holds its procedures and results.

If the bus owner refuses a field after accepting a read command, the
console terminal and `result ID` show the reason in `admission` and the
one-based field number in `step`. Earlier answers remain in the read history.
The [firmware reports](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/firmware_examples.md#read-refusal-reports)
include the same pair on a refused field.

After a node restart, [`record drop SLOT`](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/cli_contract.md#measured-records-prompt-58)
can clear the matching RAM slot without sending traffic, changing a saved
record or qualifying the axis for motion.

Python 3.10+ offline commands, from the full checkout:

```text
python scripts/bench_probe.py --plan-only --scenario identity
python scripts/bench_probe.py --self-test
python scripts/bench_scenarios.py --list
```

Offline use opens no port and needs no serial package. Live use also needs pyserial 3.5,
a configured console, an established node, bitrate and profile, and explicit finite
intent. The [runner guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/runners.md)
gives the full invocation, immutable deadlines and retained failure logs.

## Documentation

- [Documentation index](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/README.md):
  every user guide, example and source map.
- [Native package guide](docs/getting_started.md), [units and status](docs/units_status.md)
  and [CANopen services](docs/canopen_services.md).
- [Commissioning](docs/commissioning.md): discovery, heartbeat, TPDO1, persistence, node
  setting, bitrate and command RPDO. See [node confirmation](docs/commissioning.md#confirming-a-node-setting)
  for the two read-only slots and [cold readback](docs/commissioning.md#comparing-fields-across-restart)
  for the limits of a save acknowledgement.
- [CAN owner](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/can_owner.md)
  and [CLI contract](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/cli_contract.md):
  owner capacity, self-repair, the console grammar and the reference repair policy.
- [Candidate notes](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/releases/0.1.0.md)
  and the [CHANGELOG](CHANGELOG.md): scope and migration.

## Checks and license

`python scripts/verify.py --mode full` runs native contracts, exported and installed
consumers, generated-file checks and strict Doxygen 1.13.2; the
[verification guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/verification.md)
describes each mode. See [contributing](https://github.com/janhavelka/MotorControl-CAN/blob/main/CONTRIBUTING.md)
and [security reporting](https://github.com/janhavelka/MotorControl-CAN/blob/main/SECURITY.md).

The core is [MIT licensed](LICENSE); adapted MotorControl-RS code retains its
attribution. Optional CANopenNode is Apache-2.0 with retained notices; SDKs have separate
licenses. Vendor manuals, EDS files and full extracts, copied reference code, tests,
tools and bench evidence are excluded from the portable core distribution. Repository
links describe current `main` and may be newer than an exported archive; select the
archive's commit when comparing historical behavior.
