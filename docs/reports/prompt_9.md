# Prompt 9 status and exact units

Date: 2026-10-29. Complete: local and exact-commit CI gates passed.
Branch `promptset/motorcontrol-can`, upstream `origin/promptset/motorcontrol-can`.
Started clean from `99355ad60d11a8d8876ae0a42ad0e0af0b4cbb1c`; fresh fetch showed
0 ahead / 0 behind. Prerequisites 6 and 8 are complete. No hardware or sibling
changes; axis/reference policy remains prompt 10.

## Implemented scope and decisions

The production [units/status guide](../units_status.md) owns the public contract.
Existing production Status already has the selected RS constructors, free Ok,
isOk, explicit bool, static labels and unknown-enum behavior. The core/proof tests
retain every label, C++11 constexpr validity and raw high-bit U32 abort evidence.
No redundant status implementation or RTU/sensor aliases were introduced.

`Units.h/.cpp` now own exact rational parsing/reduction, closest directed
binary64 conversion, independent spatial/time scales, exact displacement/rate/
acceleration conversion, all selected integer rounding policies and nearest-even
binary32 quantization with exact tolerance comparison. Approximate overloads
require an explicit positive error budget for radians/engineering output. All
outputs publish atomically, with no I/O, allocation, logging, clock or policy.
Reduced exact storage is I64 numerator/U64 denominator, with explicit overflow.

Factored scales cancel before checked multiplication. Private fixed 256-bit
unsigned storage exists only for quantization/error proofs (at most 215-bit
cross-products), avoiding compiler-specific int128 and heap arithmetic. It has
no public arbitrary-precision interface. Native integer requests never pass
through binary floating point. Native float midpoints are compared exactly;
INT64_MAX-to-binary32 error remains one instead of a false zero.

The proof imports production numeric types and calls reduction, conversion and
integer quantization; its old million-unit/10^18 helper path is deleted.
Proof-only origin/frame, EXACT-only admission and I32 bounds remain explicit.
Checked origin addition follows numeric conversion. Unit failures retain Err/msg
and use `MoveError::UNIT_ERROR_BASE + UnitError`. Test-only N5/EPOS4 contrasts
still exercise the ordinary production path without adding vendor drivers.
The guide records renamed proof fields and intentional RS differences.

CMake/IDF source lists, installs, umbrella header, package allowlists and independent
checker/package expectations include Units and its guide. C++11 and C++17/no-RTTI
isolated source/install/export consumers call new functions and compile each
header independently. Generated version ownership is unchanged; metadata remains
development version 0.1.0, not a release claim.

## Fresh source audit

All below are clean, unchanged revisions; no uncommitted sibling behavior was used.

| Checkout | Revision | Actual sources, callers and tests inspected |
| --- | --- | --- |
| MotorControl-RS | `bd831c859daa9c8c07b8d27a2dd879bb4e750511` | `include/MotorControlRS/Status.h`, `Units.h`, `Axis.h`; `src/Units.cpp`, `UnitFactors.h`, reusable `Axis.cpp` parser/directed/quantization helpers; `test/units_test.cpp`, `axis_test.cpp`; `examples/units_preview/main.cpp` and `examples/probe_cli/ProbeConsole.cpp` allowance parsing |
| ADS1115 | `235af3e8c722661a89a44766a4ccd903a654f6fe` | Status header; `src/ADS1115.cpp:1650` staged readLatestRaw publication, getter sentinel in `test/test_basic.cpp:5618` |
| INA228 | `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | Status header; finite/range-checked assignment in `src/INA228.cpp:112-132`, failed-read sentinel in `test/test_basic.cpp:2387` |
| MB85RC | `1bf7c293549b1038b2d8f3b7a8d655fa74201e6e` | `src/MB85RC.cpp:1950` subtract-first range check, huge-size tests at `test/test_basic.cpp:3039`, `examples/common/TypedMemory.h` local-byte integer reads; output-reset counterexample at verify():950 |
| FieldCore-node | `5ad9292dc8481cf08be9a61f662495a6474d1da0` | `include/TunnelMonitor/contracts/MotorControl.h` exact target/scale identity, `src/devices/rs485_motor/Rs485MotorModule.cpp:164` direct Rational target construction; native owner fake test:3154 exact-result sentinel |

I2C status factories/names are not copied. INA's combined host/device overflow
category is not a CAN status rule. MB85RC's saturating signed detail conversion
must not narrow raw CANopen aborts; its verify-result reset and unspecified failed
raw buffers are explicit counterexamples to a universal output policy.
No unchanged sibling suite was rerun. RS compatible vectors were compiled into
a separate executable using only live RS Units/Axis sources; see checks below.

Original EN86 cover and file pages 11, 13 and 17 were reopened/rendered alongside
EDS sections 6081/6083/6084/6099/609A/60FF. Source-confirmed command speeds are RPM;
6083/6084/609A are millisecond ramp times. 60FF I32 in EDS and EN86 p17 conflicts
with U32/nonnegative 0..3000 RPM in EN86 p13. No firmware winner, default scale or
negative Lichuan velocity support is inferred. The existing motion facts/ledger
already preserve these claims. Pure common signed quantities grant no native
capability. Disposable rendered pages remain in `.build/p9-source-audit`.

## Independent review and verification

Three bounded agents used the inherited available model/effort: source evidence,
independent test vectors and arithmetic/overflow/quantization review. Lead owns
public types, implementation, integration, docs and Git. Independent review found
an adapted RS directed-conversion defect: rounded operands can start below the
closest toward-zero value. Both-neighbor exact adjustment fixes it; the signed
counterexample is now a permanent native regression. No sibling was changed.
Final migration review also found native-frame validation bypassing malformed
optional facts, and motor-frame gearing overwritten before validation. The proof
now validates original scale facts before frame adjustment. Regressions cover
both bypasses, extreme origin overflow/cancellation, preserved contexts and exact
numeric detail propagation. Missing optional scales remain legal.
The proof velocity request also retains its original turns/second default
explicitly, independent of the general Units constructor's command-increment
default; its migration regression checks that interpretation.

| Check | Result / retained evidence |
| --- | --- |
| Focused strict C++11 native core/units/proof/contrast tests | PASS: 4/4 via `.build/p9` |
| `python scripts/verify.py --mode quick --build-dir .build/p9-quick` | PASS: 13 quick CTests, real registration and version freshness |
| `python scripts/verify.py --mode full --compiler gcc --build-dir .build/p9-final-full` | PASS: 14 CTests plus retained package/source/install/export gates; strict XML extraction covers 6 headers, 88 members and 14 distinct free-function names |
| Independent exact oracle | PASS: 191,451 Fraction comparisons over 21,042 values, covering every rounding policy, float/double midpoint/extreme/tolerance/error-bound and unchanged outputs; `.build/numeric-review/fraction_oracle.py` with strict C++11 probe |
| Independent dimensional oracles | PASS: 90,000 exact and 90,000 approximate displacement/rate/acceleration cases, with high-precision independent tau and supplied scale extremes; `.build/numeric-review/` |
| Separate live RS executable | PASS: 8 parse, 11 atomic malformed parse, 3 directed-double and 6 dimensional compatible vectors; `.build/p9-numeric-review/rs_reference.cpp/.exe` |
| `doxygen Doxyfile` | PASS: Doxygen 1.13.2, zero warnings; installed API extraction checked by full verifier |
| Planning/reference integrity and whitespace | Checked before commit; original protected artifacts remain unchanged |

Local tools are Windows GCC 15.1, Python 3.12.10, CMake 4.0.1, Ninja 1.12.1 and
Doxygen 1.13.2. Local Clang/sanitizer runtimes and clang-format remain unavailable;
no passing local result is claimed for them. Existing Linux GCC/Clang ASan/UBSan
CI verified this implementation commit. Automatic push triggers and pins are
unchanged. Exact delivery evidence follows.

## Remote delivery evidence

Commit `9880a815a8088c5cb0a792f926027d171590dfa0` passed
[CI run 40860026735](https://github.com/janhavelka/MotorControl-CAN/actions/runs/40860026735):

| Required job | Result |
| --- | --- |
| Quick GCC on Windows | PASS: all 13 quick contracts |
| Full GCC with ASan and UBSan | PASS: 14 contracts, isolated source/install/export consumers, strict docs/API extraction |
| Full Clang with ASan and UBSan | PASS: same full scope and sanitizers |

Jobs retained actual commands, tool versions, logs and package/docs artifacts.
The closing checkpoint includes the focused, checked preservation of the proof's
original velocity default described above. Its exact final commit/CI run and
fresh upstream comparison are checked before the final handoff; this older green
run is not substituted for verification of that new commit.

## Documentation, simplicity and remaining boundary

Header contracts and the single units/status guide document units, signed ranges,
exact storage, rounding/ties, approximation, static strings and atomic failure.
README, package guide, architecture/axis/proof guides, source map, CHANGELOG,
coverage/backlog/roadmap and progress accompany the new API. No generated header
was manually edited, second engine/profile or generic dimensional framework added.
Only fixed values, factored conversion and private fixed-width error arithmetic
are new. Source/install consumers and maintained tests reuse ordinary public calls.

No prompt-9 semantic feature is deferred. Common axis/reference mutation is
prompt 10; native widths, scaling qualification and device motion remain their
existing later owners. There is no CAN hardware result, installed vendor profile
or drive-specific write in this prompt. Prompt 10 is next.

## Follow-up review

Prompts 7–9 · 29 October 2026 · Reviewed revision `33791450c595c329cfbcb1172d43c1a838e9ea6d`

### Findings and corrections

| Scope | Confirmed finding | Smallest correction and verification |
| --- | --- | --- |
| 7 package documentation | Guide still described five headers/two sources and omitted the newly exported units guide; code/manifest actually contain six headers/three sources. Its full CTest command also needs Doxygen. | Describe actual portable source/header inventory without fragile counts, list both exported guides and the real full-test prerequisite. Remove obsolete proof-CMake comment denying an installed core. Existing independent package inventory/consumers pass. |
| 8 quick evidence | Quick success had no explicit documentation/package omission record, contrary to DOCUMENTATION's summary requirement. | Add `omitted_gates` with package/docs in quick and an empty list in full; test both retained summaries. No new gate framework. |
| 8 tool failure | Empty/whitespace successful `--version` output raised IndexError and left retained status `running`. | Reject empty version text with `VerificationFailure`, log location, nonzero exit and final failed summary; regression calls the real main path with isolated subprocess results. |
| 8 command table | Direct repository-checker row claimed link checking although the independent planning checker owns links. | Name maintained links under the command that actually checks them. Both still run in quick/full. |
| 9 numeric documentation | Approximate API promised unchanged floating environment; ordinary FP arithmetic can raise exception flags. | Promise unchanged rounding mode and document ordinary exception flags. No new fenv preservation behavior or arithmetic refactor. |

No functional arithmetic, Status, source/install/export or version-generation
defect was found. All selected names, C++11 constexpr rules, static strings,
raw U32 abort separation, exact integer paths, signed extremes, independent
scales, rounding/ties, explicit approximation and atomic failure contracts were
checked against actual declarations, implementations and callers/tests.

### Requirements and scope review

| Original prompt | Current evidence checked |
| --- | --- |
| 7 | CMake identity/imported target, private warnings, C++11 core, C++17/no-RTTI consumers, version single source/check mode, exact export/install inventories, relocation, independent headers, missing dependency failure and optional SDK-free component registration. Package includes software/license and excludes research, fixtures, stack and sibling dependencies. |
| 8 | Actual quick/full commands, registered CTest executable/interpreter inventory, stale/missing/invalid negative fixtures, nonzero failures/timeouts, retained command/tool/status artifacts, strict pinned Doxygen including an independent completely undocumented function failure, current/planned table and honest unavailable tools. Workflow pins/triggers and sanitizer requirements remain intact. |
| 9 | Strict parser capacity/grammar/reduction, native integers around 2^53 and signed extremes, cross-cancellation/overflow, every integer policy/negative tie, independent command/feedback/load scales, binary32 midpoint/tolerance/error bounds, explicit radians approximation and proof migration. Axis/reference policy and native-drive semantics retain their original later owners. |

### Source evidence

All refreshed checkouts were clean and unchanged at these revisions. Actual
files/callers/tests were read; no unchanged sibling suite was run.

| Checkout | Revision | Seam rechecked |
| --- | --- | --- |
| MotorControl-RS | `bd831c859daa9c8c07b8d27a2dd879bb4e750511` | Root CMake, packaging/consumers, version tooling, verifier/checker/workflow; Status/Units/Axis and UnitFactors, tests, units_preview and console callers |
| ADS1115 | `235af3e8c722661a89a44766a4ccd903a654f6fe` | CMake/manifest/status/checker and staged typed publication patterns |
| INA228 | `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | C++17 package boundary, Status, finite/range-checked numeric assignment and callers/tests |
| BME280 | `d538f2e203ee26d6ddbc86f86d2b0cf4c73a6e98` | Checker failure contracts, package checks and Doxygen/workflow practice |
| MCP45HVX1 | `c6c7feefd79b9fc16ddc7b7786ad187e5185fde6` | Contract-tool failure tests, Doxyfile.api and CI |
| MB85RC | `1bf7c293549b1038b2d8f3b7a8d655fa74201e6e` | Subtract-first range checks, huge-size tests and typed staged reads; reset/unspecified-output counterexamples retained |
| FieldCore-node | `5ad9292dc8481cf08be9a61f662495a6474d1da0` | Native registration/dependency configuration, exact target/scale identity and read-only RS module consumer |

CAN deliberately retains RS call-result names and exact common intent; I2C
factories, device overflow categories and lifecycle policies are not copied.
No Lichuan object constant, permission, firmware claim or reference byte changed.
Its I32/U32 velocity contradiction and millisecond-ramp distinction remain
visible in the existing reviewed evidence. No hardware activity occurred.

### Verification record

The integrated delivery is checked with the ordinary quick/full verifier, strict
Doxygen, original-byte integrity and whitespace gates. Local tools: Windows
GCC 15.1, Python 3.12.10, CMake 4.0.1, Ninja 1.12.1, Doxygen 1.13.2. The Windows host lacked Clang and sanitizer runtimes.

| Focused independent check | Result / retained evidence |
| --- | --- |
| Integrated quick verification | PASS: 13 registered CTests; `.build/audit-7-9-quick/summary.json` explicitly records package/docs omissions |
| Integrated full verification | PASS: 14 CTests plus independent retained package consumers and strict Doxygen; `.build/audit-7-9-full/summary.json`, 6 headers / 88 members / 14 distinct free-function names |
| Original-byte integrity and whitespace | PASS: working/index/committed original artifacts are verified with the planning checker; 134 unchanged hashes and `git diff --check` |
| Version contracts | PASS: 6 methods |
| Isolated source/install/export package | PASS, including all headers, C++11/C++17/no RTTI, relocated install, missing Status.h failure and component mock; `.build/audit7/package/summary.json` |
| Repository failure contracts | PASS: 15 methods |
| Verifier failure contracts after fixes | PASS: 11 methods, including omission fields and empty/whitespace tool versions |
| Documentation failure contracts | PASS: 7 methods plus independent completely undocumented free-function failure |
| Independent exact numeric oracle | PASS: 40,042 directed doubles, 40,042 binary32/error bounds, 75,210 integer policies, 15,042 exact float tolerances and 10,000 dimensional conversions (180,336 checks); `.build/audit9` |
| Separate live RS comparison | PASS: 5 parser, 6 atomic malformed-parser and 4 compatible dimensional vectors, strict C++11 executable; `.build/audit9` |

Only verifier reporting, error handling and regression tests changed. The runtime API and package dependencies stayed the same.
