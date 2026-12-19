# Prompt 28: Arduino and ESP-IDF integration

## Scope, status and execution

**Bench continuation packet 3, 2026-11-06.** [Packet 3](bench_closure_18_33/packet_3.md) added the shared S2 standalone IDF builds (`idf-s2`, `idf-s2-optak`), target-specific pin policy, application-owned silent control and exact-input build checks. Configured images now boot `INACTIVE`. The Arduino S2 build is blocked by the pinned package's UART0 console (`arduino-s2` reports `blocked`), so no Arduino S2 parity is claimed. The S2 smoke check of the shared image passed on 2026-11-07 (identity, passive start, explicit start, one typed read per node), recorded in the packet report. Prompt 28 stays Partial.

Owned firmware/platform software is implemented. Stage status is **Partial only
on inherited 27/24/26/19 Q20 non-consuming-probe evidence**. The already verified
application, owner and TWAI adapter are consumed independently. No source claim,
drive permission or remote-session qualification changed. No flashing, monitor,
serial/CAN port opening or physical activity was performed.

Execution continues on `promptset/motorcontrol-can`, upstream
`origin/promptset/motorcontrol-can`, entry commit
`00718cc46d6295859c5cb37f91db1de628310c7f`. Entry tree/index were clean; fresh fetch
showed 0 ahead / 0 behind. Promptset version 2/base `7878f7c` remains unchanged.
The established remote is `https://github.com/janhavelka/MotorControl-CAN.git`.

## Current source audit

All relevant checkouts remained clean and unchanged from prompt 27:

| Source | Revision | Relevant implementation/caller evidence and intentional differences |
| --- | --- | --- |
| MotorControl-RS | `f608587fd477157257b06ca4cc4751dc61104cf1` | Arduino/IDF startup, ProbeApp/ProbePlatform, Esp32UsbConsole, board pins, PlatformIO pins and component consumers show one pinned owner task and bounded USB output. UART/DE pins, RS port defaults, N16R8 and PSRAM assumptions do not transfer. |
| ADS1115 | `235af3e8c722661a89a44766a4ccd903a654f6fe` | Owner/IDF example setup, supplied-time progression and native consumer/CI boundaries retain application-owned SDK/I/O. No sensor retry/timing policy imported. |
| INA228 | `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | Owner/IDF example setup and failed teardown retention support stationary context lifetime; sensor configuration/state semantics remain separate. |
| FieldCore-node | `5ad9292dc8481cf08be9a61f662495a6474d1da0` | Bus/backend ownership, cancel/fault and dormant motor integration read-only. No FieldCore type or alternative receiver imported. |

No sibling files or suites were changed/run. `gpt-6.1-sol/high` owned SDK platform
fakes and Arduino build checks, `gpt-6.1-sol/medium` owned the isolated component
consumer and firmware/build-checker tests, and `gpt-6-astra/high` independently
reviewed startup, time, ownership and failure behavior. The lead owns shared
contracts, CMake/verifier/workflow, integration and Git on the same branch.

SDK facts are pinned to ESP-IDF 5.5.5
`b774170ff46c393eeb5e495ea37936038d3f4f4f`, ESP32-S3. Arduino uses pioarduino
55.03.311 / Arduino 3.3.11 / IDF libraries `5.5.5+sha.b774170ff46` under `C:/p55s`.
The [TWAI source hashes](../adapters/twai_sources.json) and
[additional original USB/time/task hashes](../adapters/esp_platform_sources.json)
match installed SDK bytes; all six additional files were independently fetched
from the exact original commit and byte-compared. Original vendor references,
CANopenNode snapshots and attributes are unchanged. SDK material remains separately
licensed; no SDK source copy was added to the core distribution.

Source-confirmed SDK behavior: single-byte zero-tick reads/writes do not wait for
USB host progress; accepted writes copy their byte; USB ISR RX-ring overflow has
no public loss counter; static task stack size uses bytes; ESP timer is signed
64-bit microseconds. No 32-bit wrap extender is needed. Elapsed service/ISR timing,
stack high-water marks and physical behavior remain unmeasured.

## Implemented result and review corrections

- [Shared firmware assembly](../../examples/common/FirmwareProbe.h) composes the
  existing application/owner/TWAI around the same borrowed service store. Both
  thin entries call the same static owner task and finite
  [source inventory](../../examples/common/firmware_sources.json). No parser,
  second receiver/node table or SDK-specific motor execution path exists.
- [Board configuration](../../examples/common/FirmwareBoard.h) requires explicit
  pins/bitrate/RX capacity for deployable builds. The compile fixture leaves CAN
  disabled. GPIO19/20 remain USB pins; the SDK checks remaining pin capabilities.
  No drive binding, node, model, firmware, session or drive request is created.
- [SDK platform](../../examples/common/EspProbePlatform.h) supplies checked time,
  one-byte zero-tick USB operations, retained errors/refusal counts and one-tick
  idle after owner and transport service. Internal stationary task/SDK storage,
  bounded queues/budgets and loss limits are documented in the
  [firmware guide](../firmware_examples.md). Console pressure cannot take RX.
- A failed/backward clock inhibits work, invalidates owner evidence and attempts
  retirement once. Independent review reproduced invalidation at an obsolete
  firmware timestamp after a public owner call advanced time. The fix uses the
  owner's authoritative cached `lastTimeUs()`; a regression advances to 200 us
  and proves invalidation. Failed retirement preserves uncertainty/storage.
- SDK platform initialization failure now yields instead of entering a busy loop.
  Arduino's `DISABLED` macro required shared headers before Arduino.h; the actual
  Arduino build exposed and verified that include-order correction.
- [Build checker](../../scripts/check_firmware.py) reuses retained verifier logs,
  structured subprocesses, bounded timeouts and nonzero failures. It validates
  original SDK bytes and actual compiler inputs, requiring ELF/BIN outputs.
  Arduino, standalone IDF and isolated core-component consumption are independent
  real gates. The component stage contains only root CMake/metadata/include/src;
  it cannot use checkout-relative owner/stack/reference sources.
- A final combined run reproduced a Windows SDK dependency-file path limit
  under the deep timestamped component build directory. SDK compilation now uses
  short external temporary roots; linked images/maps/compiler databases and SDK
  logs are copied into the retained run directory. No compiler limit or check is
  disabled, and the original failed invocation remains retained.
- Native quick/full remain SDK-free; explicit firmware gates are registered in
  [CI](../../.github/workflows/verify.yml) with exact SDK/framework pins and no
  changed automatic triggers. Firmware checks never flash or monitor.
- SocketCAN is deliberately omitted; the existing owner and fake fixtures cover
  the current boundary without another adapter. Console/schema parity stays 42.

README, CHANGELOG, contributor/build/verification guides, documentation index,
source map, architecture, coverage/backlog/roadmap and PROGRESS describe this
working boundary. Doxygen covers new application/platform interfaces. Core
package allowlists exclude firmware, SDKs, source evidence, tests and fakes.

## Verification

Local environment: Windows, Python 3.12.10, CMake/CTest 4.0.1, Ninja 1.12.1,
GCC 15.1.0 and Doxygen 1.13.2. SDK builds use constrained IDF Python 3.12.10,
Xtensa GCC 14.2.0 `esp-14.2.0_20260121`, SDK CMake 4.0.3/Ninja 1.13.1.
Dependency constraint checks remain enabled. SDK installation has no Git metadata,
so idf.py reports a benign Git-description fallback; source hashes/version match.

Commands from the checkout, with explicit local environment paths:

```powershell
$env:PLATFORMIO_CORE_DIR = 'C:/p55s'
python scripts/check_firmware.py --target arduino --pio C:/p55s/penv/Scripts/pio.exe --build-dir .build/p28-arduino
$env:IDF_PATH = 'C:/pio/packages/framework-espidf'
$env:IDF_TOOLS_PATH = (Resolve-Path ../MotorControl-RS/build/p25/idf-tools).Path
$env:ESP_ROM_ELF_DIR = 'C:/pio/packages/tool-esp-rom-elfs'
$env:Path = 'C:/pio/packages/toolchain-xtensa-esp-elf/bin;C:/pio/packages/tool-cmake/bin;C:/pio/packages/tool-ninja;' + $env:Path
python scripts/check_firmware.py --target idf --idf-python ../MotorControl-RS/build/p25/idf-python/Scripts/python.exe --build-dir .build/p28-idf
python scripts/check_firmware.py --target component --idf-python ../MotorControl-RS/build/p25/idf-python/Scripts/python.exe --build-dir .build/p28-component
```

Actual initial build results: Arduino firmware ELF/BIN linked, all 18 shared
sources and nine portable sources compiled, 50,696 static RAM bytes and 342,861
application flash bytes. Native-IDF standalone and separate isolated component
ELF/BIN builds passed. SDK runtime allocations and physical stack/service gaps
were not measured. The deployable Arduino environment without explicit macros
fails before linking, as required. Direct cross-platform commands and expected
local banners are in each example README; no flash instruction was executed.

Independent build review also found that resolving a Linux virtualenv's Python
symlink selected the base interpreter. The checker now preserves its lexical venv
path and rejects every pinned SDK spelling of disabled dependency constraints.
Synthetic SDK tests prove these paths without requiring an SDK.

Exact source paths read include RS `examples/probe_cli/ArduinoPlatform.cpp`,
`Esp32UsbConsole.cpp`, `ProbePlatform.h`, `main.cpp`, `ProbeApp.cpp`,
`examples/common/BoardPins.h`, `examples/probe_idf/main/IdfPlatform.cpp`, `main.cpp`
and component CMake, plus `test/idf_config_test.py`, the component consumer,
PlatformIO/verifier/workflow. ADS1115 `examples/02_owner_safe_poll/main.cpp`,
`examples/esp_idf/basic/main/Ads1115IdfI2cTransport.cpp` and caller/tests were
checked; INA228's corresponding `Ina228IdfI2cTransport.cpp`, caller/tests and
workflow were checked. FieldCore `docs/guidelines/runtime_connections.md`,
`src/rs485/ArduinoRs485Backend.cpp` and dormant
`src/devices/rs485_motor/Rs485MotorModule.cpp` were read without edits.

Host tests: `firmware_probe` passes 419 checks, including startup/selection no-TX,
clock zero/equality/U32 boundary/failure, bounded pressure, interleaved passive
observations, real typed read, retained result and explicit recovery.
`esp_probe_platform` passes 3121 checks against the actual platform implementation
with SDK fakes. `firmware_build_contract` passes 19 independent negative/positive
inventory/compiler-input tests. Strict Doxygen passed with all new interfaces.
Integrated local full verification passed 50 registered tests plus the separately
retained package contract. The package gate proved independent headers,
C++11/C++17/no-RTTI, relocated install, exported source, isolated native
applications and missing-dependency rejection. Strict Doxygen and the current
version/object freshness checks passed. Quick verification also passed all 49 registered non-full tests. Remote CI follows.

Retained logs are under `.build/p28-*`; each checker summary records exact
commands, tool versions, status, artifact locations and compiler-input counts.
Initial failed build attempts remain retained alongside passing invocations.

## Remaining evidence and next work

Q20 still prevents a documented non-consuming probe/session confirmation. This
stage does not bypass it or close the Partial predecessors. There is no established
board/transceiver/pin/bitrate/node/drive/motor/firmware fixture, no USB/CAN physical
qualification, no measured stack/service gaps and no motor authorization from
RS defaults. No owned software task is moved to a later catch-all stage.
Prompt 29 is next for the offline evidence harness and explicit fixture record;
physical acquisition remains conditional. Command/schema parity remains 40-42.

## Integration and synchronization

Local full and quick verification, separate Arduino/IDF/component gates,
strict Doxygen, original-reference HEAD provenance and whitespace checks passed.
Final SDK reruns use short temporary build roots and retained output; no required
local gate is unavailable. The full suite's package consumer remains SDK-free.
Logs: `.build/p28-full/summary.json`, `.build/p28-quick/summary.json`,
`.build/p28-arduino/summary.json`, `.build/p28-sdk-final-idf/summary.json` and
`.build/p28-sdk-final-component/summary.json`. The failed long-path combined run
remains `.build/p28-firmware-final/summary.json`; its Arduino/standalone steps
passed and component failed before the short-path correction, not after it.

Implementation and portability checkpoints were committed and synchronized on
the recorded branch. Remote results below were checked against their exact SHAs;
no remote run was inferred from workflow YAML.

### First remote checkpoint and portability correction

Implementation `b76e129e5ec0e13990db01f522de2999d1db6cb8` was committed and
pushed; fresh fetch showed 0/0. [CI run 41295844931](https://github.com/janhavelka/MotorControl-CAN/actions/runs/41295844931)
passed the real Arduino and IDF/isolated-component jobs. Windows compiled all
native tests and passed firmware/owner tests, but the new checker test failed:
temporary files were on C: while checkout was on D:, and Windows normalized a
short SDK path alias. The test now controls/restores its cwd and independently
requires canonical SDK paths while preserving lexical virtualenv paths. All 19
checks pass locally; no production behavior/check was weakened. Original
failure/artifact retained under `.build/p28-ci/windows-first/`.

### Verified integrated checkpoint

`195788d986161c9187e2d59f08c486050bfbc4ba` is synchronized, with a fresh 0/0
comparison. [CI run 41296131807](https://github.com/janhavelka/MotorControl-CAN/actions/runs/41296131807)
completed successfully on that exact commit:

| Required job | Result |
| --- | --- |
| Windows GCC quick, including corrected path/alias regressions | Passed |
| Linux GCC full with ASan/UBSan, package and strict Doxygen | Passed |
| Linux Clang full with ASan/UBSan, package and strict Doxygen | Passed |
| Arduino 3.3.11 compile/link and actual shared-source inputs | Passed |
| ESP-IDF 5.5.5 standalone firmware plus isolated core component | Passed |

Machine-readable job evidence is retained in
`.build/p28-ci/verified-195788d.json`; workflow artifacts retain command/version
logs, summaries, compiler databases and firmware products. Initial failed Windows
CI remains linked above. No failed check was skipped or weakened.

This documentation checkpoint records the verified implementation. Its final
automatically triggered CI and fresh upstream comparison are checked separately
for handoff. Owned software/build scope is closed; the stage remains Partial only
on inherited Q20. No task-owned changes or unperformed local build remain, and
physical/console obligations retain their named later owners.

## Follow-up review

Prompts 27–28 · 1 November 2026 · Reviewed revision `00a251334637d13a3d7bb6787f7af1536336f381`

At this review both stages were **Partial only on inherited
24/26/19 Q20 read-effect evidence**. No probe permission, firmware identity,
controller qualification or physical drive fact was invented. No ports, flash,
live CAN, motor activity, sibling edits or sibling test suites were used.

### Independent reviews and current source delta

| Source | Current revision / state | Inspected seam and result |
| --- | --- | --- |
| MotorControl-RS | `f608587fd477157257b06ca4cc4751dc61104cf1`, initially clean; final unrelated test edits below | `examples/common/Esp32S3Uart.cpp::validPin`, `examples/probe_cli/{ArduinoPlatform,Esp32UsbConsole,ProbeApp}.cpp`, IDF startup/platform/component, PlatformIO/verifier/workflow and native consumers. Upper GPIO bounds precede SDK shifts; one pinned owner and retained failed cleanup are reusable. UART47/48/DE21, COM13 and PSRAM/board assumptions do not transfer. |
| ADS1115 | `235af3e8c722661a89a44766a4ccd903a654f6fe`, clean | `examples/02_owner_safe_poll/main.cpp`, IDF transport/setup caller, `test/test_basic.cpp` and CI. Supplied-time/budget/token ownership remains applicable; sensor recovery policy does not become CAN retry. |
| INA228 | `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b`, clean | `examples/esp_idf/basic/main/Ina228IdfI2cTransport.cpp`, setup caller, basic tests and CI. Failed teardown retains borrowed resources; no sensor initialization policy imported. |
| FieldCore-node | `5ad9292dc8481cf08be9a61f662495a6474d1da0`, clean | `docs/guidelines/runtime_connections.md`, `src/rs485/ArduinoRs485Backend.cpp` and dormant motor binding/effect/cancel sections. Read-only ownership/generation reference; no new receiver or framework dependency. |

All revisions are unchanged from prompt 28. The final refresh observed concurrent
RS-only edits in `test/home_app_test.cpp`, `test/home_console_parity_test.py` and
`test/position_interrupt_app_test.cpp`. Their diff concerns homing/position
application tests, outside the inspected adapter/startup implementation seams;
those implementation files remain unchanged. These dirty tests were not used as
new CAN behavior evidence, modified or committed here. Other siblings stay clean.
Installed SDK remains ESP-IDF 5.5.5,
commit `b774170ff46c393eeb5e495ea37936038d3f4f4f`, initially ESP32-S3.
Resolved `C:/p55s` packages still match pioarduino 55.03.311, Arduino 3.3.11 and
IDF libraries `5.5.5+sha.b774170ff46`. No dependency version changed.

### Confirmed findings and corrections

#### 1. Captured boot-up could precede SDK admission after the final guard

`IdfTwaiDriver::submit` released its mux after the RX/fault check and metadata
publication, before `twai_node_transmit`. An actual boot-up RX callback injected
at that exit produced zero prior SDK transmissions, then submission proceeded:

```text
Injected boot-up RX callback at driver guard exit; SDK transmissions=0
After submit: accepted=1, transmissions=1, unreadRX=1
```

Scratch reproduction is retained under `.build/audit2728-transport/`; the new
`guardedHandoffPrecedesNewRxCallbacks` regression independently failed before the
fix. The final guard, SDK handoff and failed-submit pending reset now share one
critical section. Previously copied ingress still prevents any SDK call.

The [reviewed SDK evidence](../adapters/twai_sdk.md#final-handoff-and-gpio-validation)
checks the actual nonblocking path: one outstanding frame, same pinned task/core,
nested event-group lock, atomic idle mount and HAL submission. SDK callbacks run
only from ISR; previous `hw_busy` clears after completion callback but before the
owner task resumes. Physical arrivals while masked remain unknown. This does not
manufacture wire freshness, remote acceptance or motion completion.

The host fake now models nested masking and defers immediate completion until
outer exit. It injects the real boot-up callback at the former race boundary;
new handoff ordering and existing before-guard rejection both pass. No second
receive path or node storage was added.

#### 2. Positive out-of-range GPIO values reached undefined SDK shifts

The exact SDK GPIO macros check nonnegative pins and then shift `1ULL` by the
pin. Without an upper bound, pin 64 reached undefined behavior; the scratch host
reproduction admitted it and made four SDK initialization calls. This was a host
manifestation of undefined behavior, not evidence of physical pin selection.

Both pins are now bounded below `GPIO_NUM_MAX` before those macros. Regression
vectors include negative values, absent S3 pins 22-25, 49, 64, 128 and `INT_MAX`,
requiring no SDK call. Valid boundary pins include GPIO46. The fake now mirrors
the actual S3 mask instead of incorrectly accepting 22-25 and rejecting 46.
GPIO validity does not establish board wiring or transceiver suitability.

Six additional original SDK files were fetched at the exact pinned commit,
byte-compared with the installed SDK and added to the existing provenance
manifest: GPIO declarations/enumeration and FreeRTOS event-group/task/critical
implementation. The TWAI manifest now verifies 24 files; the separate platform
manifest verifies six. Original vendor/retained snapshots and attributes are
unchanged; SDK licensing remains separate.

#### 3. The prompt-27 SDK gate lost Linux virtualenv identity

`check_twai_sdk.py` still resolved the selected venv Python symlink, unlike the
firmware gate. A CLI reproduction showed base Python and a base
`IDF_PYTHON_ENV_PATH`. It also accepted `0`, `n`, `N`, `NO`, `No`, `nO` as dependency
check settings, even though pinned `tools/idf_tools.py:3474` disables checks for
lowercased `0/n/no`.

The TWAI checker now reuses `check_firmware.sdk_environment` with its TWAI-only
manifest scope. The helper retains lexical Python identity, canonicalizes the
SDK root, rejects every disabled spelling and records original source counts.
Duplicated setup/version code was removed. CLI regressions exercise the actual
helper through `check_twai_sdk.main`, with only tool invocation mocked. Both
original failures were reproduced before correction; altered SDK bytes also fail.

#### 4. Failed IDF builds discarded SDK-local diagnostic evidence

The outer Runner preserved output, but build/link failure skipped `retain_idf`;
short temporary cleanup deleted resolved `sdkconfig`, SDK logs and configure
diagnostics. Retention now runs on success and failure, tolerates absent images
and records a separate evidence location. Failed builds additionally preserve
available CMake cache/configure diagnostics. SDK objects/caches are not core
package dependencies.

An evidence-copy error cannot replace the original build exception; it is
recorded separately. If compilation otherwise succeeded, a copy failure still
fails the gate. Regressions verify partial evidence after temporary deletion,
missing BIN output, original failure identity and successful-build retention
failure. Existing exact compiler-input validation remains active.

#### 5. Adapter clock failure used a stale invalidation timestamp

After servicing at 101 us, a public owner call advanced its accepted time to
200 us. Adapter service at 99 us then inhibited transport but reported RECOVERING
at the old adapter time 101; the owner rejected it. The reproduced state remained
AVAILABLE, node generation unchanged and the active download nonterminal, despite
transport inhibition. Scratch evidence is
`.build/audit2728-transport/clock_repro.cpp`.

The fault path now uses `owner.lastTimeUs()`, the existing authority already used
by `FirmwareProbe`. The active-write regression requires owner inhibition,
dependent generation invalidation and a retained uncertain terminal at 200 us.
The SDK frame remains active until positive retirement; no stop, replay or remote
settlement is inferred. No new clock or state table was introduced.

### Requirements and simplicity review

| Original scope | Actual evidence / disposition |
| --- | --- |
| 27 explicit configuration, frame formats and SDK limits | Existing typed configuration and source-backed fake frame vectors preserved; upper GPIO validation corrected; FD stays explicitly unsupported. |
| 27 enqueue/TX uncertainty, stop/recovery and bounded RX | Actual callback/retirement sources, fake failures and owner integration rechecked; no replay, re-enable or invented remote settlement. Final handoff race corrected. |
| 27 compile, SDK evidence and capacities | Actual pinned static-archive gate rerun; source hashes extended for the correction; existing capacities and ISR timing limitations unchanged. |
| 28 shared Arduino/IDF startup and explicit board fixture | Both thin entries still call the same application/owner/task inventory. Default fixture CAN-disabled; no constructor/selection/startup device request. |
| 28 bounded I/O, time and internal storage | Actual USB/time/task implementations and host failure/boundary tests inspected; no firmware runtime defect found. |
| 28 pinned builds and separate component | Real Arduino/standalone-IDF/isolated-component gates and compiler-input proof rerun. Core package remains SDK-free. |
| 28 native examples and omission of SocketCAN | Existing offline/fake examples remain registered and buildable; deliberate SocketCAN omission remains documented. |

No universal HAL, alternate stack, receiver, registry, command parser or motion
API was introduced. SDK setup is shared by two real callers; transport mutation
remains in one existing implementation. New fakes model only the relevant
interleaving and SDK mask, rather than a general scheduler. No tests or gates
were weakened. Coverage/source/physical status stays separate.

Affected documentation: adapter README and SDK table, firmware and verification
guides, CHANGELOG, stage reports, coverage and PROGRESS. Backlog/roadmap stage
owners and remaining Q20/physical work did not change, so their assignments were
not rewritten. No installed header or generated object/version output changed.

### Integrated verification

Focused pre/post-fix reproductions and independent test reviews are recorded
above. Current focused tests pass: `twai_driver` 1331 checks, `twai_adapter` 518 checks including the clock-fault regression,
`firmware_probe` 419; platform/application suites also passed independently.
`python test/firmware_build_test.py` passes all 26 tests.

Commands used with the unchanged pinned local environment:

```powershell
$env:IDF_PATH = 'C:/pio/packages/framework-espidf'
$env:IDF_TOOLS_PATH = (Resolve-Path ../MotorControl-RS/build/p25/idf-tools).Path
$env:ESP_ROM_ELF_DIR = 'C:/pio/packages/tool-esp-rom-elfs'
$env:Path = 'C:/pio/packages/toolchain-xtensa-esp-elf/bin;C:/pio/packages/tool-cmake/bin;C:/pio/packages/tool-ninja;' + $env:Path
python scripts/check_twai_sdk.py --idf-python ../MotorControl-RS/build/p25/idf-python/Scripts/python.exe --build-dir .build/a27-sdk-final
$env:PLATFORMIO_CORE_DIR = 'C:/p55s'
python scripts/check_firmware.py --target all --pio C:/p55s/penv/Scripts/pio.exe --idf-python ../MotorControl-RS/build/p25/idf-python/Scripts/python.exe --build-dir .build/audit2728-final-firmware
```

Both real SDK commands passed. The latter built Arduino ELF/BIN, standalone-IDF
ELF/BIN and a separate isolated portable component ELF/BIN, checking actual shared
inputs. Retained summaries/logs are `.build/a27-sdk-final/` and
`.build/audit2728-final-firmware/`. No command flashed or ran firmware.

Native/tool versions: host GCC 15.1, Python 3.12.10, CMake/CTest 4.0.1,
Ninja 1.12.1, Doxygen 1.13.2; SDK Xtensa GCC 14.2.0
`esp-14.2.0_20260121`, CMake 4.0.3, Ninja 1.13.1. Local sanitizer runtime/Clang
remain unavailable; native Linux GCC/Clang sanitizer results require remote CI.
Final integrated native verification passed:

```text
python scripts/verify.py --mode full --compiler gcc --build-dir .build/audit2728-final-full
python test/firmware_build_test.py
python scripts/check_promptset.py --check-git-ref HEAD
doxygen Doxyfile
git diff --check
```

Full verification passed 50 registered tests plus the separately retained package
contract. The package gate covers source/export/relocated-install consumers,
independent public headers, C++11/C++17/no-RTTI and SDK-free isolated native
applications. The preceding quick run passed 49 registered non-full contracts;
final full verification covers that set after the last clock correction. Version
and object freshness, strict Doxygen, repository/test registration and original
137-artifact HEAD provenance passed. Final firmware compile databases contain
87 Arduino entries, 511 standalone-IDF entries and 488 isolated-component entries;
all required shared/core inputs were checked. No local required build is unavailable.

Native summary/logs are under `.build/audit2728-final-full/`; fresh focused
review/reproduction output is under `.build/audit2728-firmware/` and
`.build/audit2728-transport/`. These results are from the integrated dirty files
listed by the verifier before commit, rather than an unqualified entry HEAD hash. The CI receipt path was `.build/audit2728-ci/final.json`.

The fixes left model applicability, read effects and physical qualification open.
