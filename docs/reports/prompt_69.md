# Prompt 69 application I/O and external watchdog

The shared application implements the SP706 watchdog, MCU inputs and outputs, and explicit
volatile Lichuan drive-input assignment and readback. The physical trials are pending owner
wiring and attendance. No live hardware action was taken for this stage. Work began on
`main` at `b78efd36`, in sync with `origin/main`.

## Source review

| Source | Evidence and application decision |
| --- | --- |
| MotorControl-RS `280021dc389416bfe1fe2f46cda31a4963ad5722`, clean | `examples/common/BoardPins.h::Esp32S3BenchBoard` keeps pins and fixture wiring together. `src/profiles/ess_rs/DriverSettings.cpp::prepareInputFunction` validates terminal and code. Its `Actions.cpp::prepareNormalStop` and `prepareEmergencyStop` distinguish explicit stop intents. CAN uses logical axis mapping and the native quick-stop path. |
| FieldCore-node `b5ab02a9a0246bd258a9c61031bf96f216e3163e`, clean | `src/system/SafeOutputs.h::applySafeOutputDefaults` sets inactive levels on startup. `src/app/App.cpp::sampleMainButton` restarts debounce on raw changes. Adopted both practices. `src/system/WatchdogRuntime.cpp::hardwareBegin` configures the MCU task watchdog, which stays distinct from the external WDI output. |
| CL86-C documents and EDS | Reopened EN86/ZH86 PDF p8, EN86 p17-18, OP86 p6-7, and the 2400, 2101, 2102 and 60FE ledger rows. The three assignment examples use documented input functions and the polarity bitmap. The 2101/2102 words give logical monitor states. Output function addresses, meanings of codes 2 and 3, physical terminal identification and 60FE value/mask qualification remain gated. See the [I/O guide](../io_settings.md). |
| MaxLinear SP706R/S/T, SP708S/T Rev 3.0.2 | PDF p7, 10, 14-15 give the minimum timeout under its stated supply conditions, WDI/RESET clearing and supply recovery. The pulse hazard with WDO tied to MR and no RESET-to-EN is inferred from that clearing rule. No board-level behavior was physically measured. [Manufacturer datasheet](https://www.maxlinear.com/ds/sp706r_sp706s_sp706t_sp708s_sp708t.pdf) |

## Implementation and review

The CAN worker owns GPIO sampling, WDI, timers and outputs in both firmware builds.
It reuses the stop-line latch and group/axis stop paths. Mapped inputs freeze the
logical axis and node generation. Each role records its latest assertion. The
request token correlates controller TX-report time and qualified stop evidence.
The physical trial must record arbitration load and service gaps to interpret
those host timestamps.

The DI workspace is allocated on first use, outside the installed core. Typed
settings preserve unrelated inputs and return the full register readback. A
software or watchdog reset, a restored relay and resumed WDI never enable the
drive. See the [shared firmware guide](../firmware_examples.md),
[console commands](../cli_contract.md) and [physical trial procedure](../hardware_bench.md).

Three parallel engineering tasks covered watchdog behavior, MCU GPIO and the
typed DI console integration. A separate GPT-6.2 Astra high-effort review
challenged the electrical latch, brake evidence, native controlword sequences
and delayed SDK submission. A staged ordinary download checks the board
interlock again on every SDK submission attempt.

## Qualification

The fake SP706 exercises independent WDO clearing paths. Native owner tests
cover debounce, a busy channel, delayed and failed stop delivery, a two-axis
group stop, logical-axis mapping and brake/permit sequencing. The electrical
dip and reset paths, drive reactions to DI functions 5 and 6, mechanical brake
timing, loaded latency and the attended six-rpm host-loss trial require the
owner's wired fixture. D10 and M15 retain those obligations.

## Verification and handoff

The combined native build and focused regressions passed on Windows GCC. ESP-IDF
5.5.5 linked the S2 bench and S3 shared image. The S2/S3 compiler stack check
passed at both optimization levels with no waivers. Doxygen 1.13.2, promptset
integrity and the package contract passed. The Arduino build, compilation database
and source-parity checks passed on rerun after an initial compilation-database
timeout during parallel builds.

The repository mutation test exposed missing GPIO files in the required-file
inventory. The verifier and its independent fixture now cover the new sources,
headers and native regressions. The backpressure test now waits for both output
queues to drain and checks a complete job status record for each request. Grouping
timestamps in `SdoCompletion` keeps the positive TX evidence and brings the host
motion workspace to 7,600 bytes within its existing 7,680-byte budget.
Clang AddressSanitizer exposed a host test stack overflow when one recovery
scenario constructed several simulated buses. The fixture now owns each bus
on the heap and runs the same recovery and asynchronous-traffic assertions.
The refusal checks compare every field of the two independently returned owner
resource snapshots. Only existing retained objects are checked byte for byte,
because a fresh snapshot can have different padding with identical field values.

The finite velocity recipe starts from released and can supply a nonzero target
before it reports enabled. It refuses an axis with a fitted brake. Stationary
enable followed by a fresh report exercises controlled brake release. A pending
controlled stop is distinguished from an unresolved terminal stop so ordinary
velocity and homing do not trip WDI while their native stop is still in progress.
