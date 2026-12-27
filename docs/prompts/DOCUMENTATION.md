# Documentation contract for every implementation stage

Apply with [COMMON.md](COMMON.md), [MAINTAINABILITY.md](MAINTAINABILITY.md)
and the assigned [CL86-C step](driver/README.md). Check [progress](driver/PROGRESS.md)
for coverage and [the source map](../source_map.md) for the current layout.

## Keep documentation beside the work

Update the affected user guide, public header comments, examples, coverage ledger and changelog in the same stage as their contract changes. Record changes and checks in the assigned report. Keep user instructions in the maintained guides. Preserve original references, historical reports and their provenance in this repository.

Write direct engineering English: what the operation does, what the caller supplies, what it returns, what can fail and what evidence it establishes. Define terms once, use actual identifiers and show a small ordinary use case. Avoid promotional claims, vague adjectives such as “robust” without a measurable contract, invented terminology and restatements of function names. Explain a protocol term when its meaning matters. Prefer a linked authoritative contract over copied paragraphs that will drift.

Keep documented, implemented, host-tested, firmware-built and physically qualified coverage separate. Identify the exact model/interface/firmware/configuration for device claims. A fake-node scenario, compiled board example, successful CAN TX or cached value does not establish physical completion. N5 and EPOS4 design fixtures remain design evidence; surveyed products are not supported drivers.

## File inventory and stage ownership

Each step owns updates to the topics its changes affect. Use the existing
guide where possible. If a topic moves, update [the source map](../source_map.md)
and its inbound links. Every shipped API and workflow needs a usable contract.

| Topic | Required content and later updates |
| --- | --- |
| `README.md` | Present project status, names, scope, unsupported areas, native install/use, minimal offline example, ownership and evidence limits, documentation/verification/license links. Add hardware instructions only with a real example. |
| `docs/README.md`, `docs/source_map.md` | Reading order and a small responsibility map: installed core, profiles, adapters, applications, tests, scripts, generated files, evidence. Distinguish maintained contracts from historical audit material. |
| [Progress](driver/PROGRESS.md) and reports | Link each host result to [its numbered section](driver/README.md#record-the-result). For qualification keep the package ID in `docs/reports/Pn.md` and follow the [report and bench link rules](driver/README.md#running-one-package). Record concrete gaps, evidence, status and exact verification. |
| `docs/backlog.md`, `docs/roadmap.md` and coverage ledgers | Update each when its facts change, following COMMON. Keep unchecked work open. |
| Original-source manifests and object/function ledger | Source URL/identity/hash/page, model/firmware, object type/access/unit/PDO facts, conflicts, resolution and independent implementation/test/qualification columns. Preserve originals. |
| `docs/architecture.md`, `docs/profile_contract.md` | Actual dependency direction, stack choice, caller storage, profile/capability selection, common axis versus endpoint identity, native extensions and explicit protocol differences. Keep `architecture_plan.md` visibly a plan or explain its relationship to the implemented architecture. |
| `CONTRIBUTING.md` | Applicable local workflow, style, exact build/check commands, dependency setup, generated-file updates, tests/docs/changelog expectations, focused changes and evidence reporting. Follow this checkout's branch/publication instructions; do not copy another repository's Git authority. |
| `SECURITY.md` | Real supported-version policy or honest pre-release status, verified reporting route if available, input/length/resource validation scope, externally owned transport and application controls. Do not invent maintainer addresses, private channels, response deadlines, certification or safety guarantees. An unavailable reporting route remains an explicit release gap. |
| `LICENSE`, attribution and distribution exclusions | Correct software license and preserved copied-code notices; distinct licenses for optional stack/SDK code and vendor/standards/reference exclusions. Keep installation/license metadata consistent. |
| `CHANGELOG.md` | `Unreleased` entries describing actual changes, compatibility/migration and meaningful limitations. Group Added/Changed/Fixed/Removed as needed; include only applicable groups. Dates/tags/release claims reflect actual releases. Do not list planned APIs as added. |
| `Doxyfile`, `.clang-format`, verification/CI integration | Tested documentation configuration and formatting style; exact local invocation/tool version; warning failures, logs and clean output location. Formatting policy is described in [MAINTAINABILITY.md](MAINTAINABILITY.md). |
| `docs/getting_started.md`, `docs/verification.md` | Isolated CMake source/install consumer, C++11 requirements, reproducible host commands, dependency versions, check modes/artifacts and limits. Ordinary native use must not require a sibling checkout or framework. |
| `docs/axis_contract.md`, unit guidance and public headers | Coordinate/reference/scale provenance, exact and approximate representations, units/direction, checked quantization/limits/error bounds and invalidation. Examples include a stepper and servo representation without treating their geometry as identical. |
| `docs/canopen_services.md` and frame/codec API comments | Frame format and payload/DLC/RTR distinctions, service matching, chosen stack boundary, capacity, SDO ambiguity/abort/timeout, asynchronous routing, PDO mapping validity and generation. Do not describe CANopen as universal CAN semantics. |
| Typed reads/settings, action, motion and native-profile API guidance | Full declared native coverage, exact inputs/outputs, read side effects, state/mode prerequisites, multi-step effects, stop variants, uncertain writes, terminal evidence and firmware gates. Link the object ledger and actual tests. |
| `docs/can_owner.md`, `docs/fieldcore_handoff.md` | Single receiver, caller-owned queues/time/caches, resource budgets, event dispatch, serialization, deadline/epoch/cancellation/recovery and prospective consumer integration. FieldCore remains read-only; no claimed integration. |
| `docs/commissioning.md` (discovery and commissioning guide) | Explicit probe (a typed upload whose effect stays unknown) and identity limits, known endpoint selection, bounded discovery, write/readback/persistence/restart prerequisites, uncertain outcomes and recovery. No default wiring/node/bitrate guesses. |
| Example `README.md` files and [Arduino/IDF integration guide](../firmware_examples.md) | Real target/toolchain, configuration and pins from established evidence, build/flash/use commands, shared app/owner/platform ownership, capacities and platform differences. Keep shared console examples consistent with the [command contract](../cli_contract.md) on both platforms. Keep the native offline example independent of hardware. |
| `docs/cli_contract.md`, command help and API/CLI mapping | Complete command grammar/aliases, argument units/ranges, mutation classes, result identity, JSONL schema/version, error/terminal/uncertainty semantics, cached versus refreshing behavior and Arduino/IDF parity. |
| `docs/runners.md` (runner guide), `docs/bench_scenarios.md` (scenario catalogue) | Actual runner arguments, parser checks, offline/dry-run versus HIL verdicts, finite campaigns, logs/session identity, missing evidence, repeat/restore limits and no replay of uncertain motor effects. |
| `docs/hardware_bench.md`, qualification summaries | Established board/transceiver/drive/motor/firmware/wiring/node/bitrate and authorization scope, procedures, raw evidence links, observed behavior and unmeasured facts. RS bench facts do not transfer. |
| `docs/releases/<version>.md`, final coverage/migration | Actual shipped API/services/model/firmware scope, limitations, checked artifact/revision, dependencies and separate host/firmware/hardware verdicts. No tag/publishing action is authorized by writing release notes. |

Keep the package name `MotorControl-CAN` and C++ namespace/include/CMake identity `MotorControlCAN` consistent. One real version source feeds manifests, headers and documentation; generated version fields use the same deterministic generator/check mode as other metadata. Avoid wall-clock build dates or dirty-state strings in reproducible published artifacts unless explicitly separated as development diagnostics.

## Doxygen contract in the source

Document installed public declarations where users include them. Use the existing ecosystem's `/** ... */` or `///` form consistently. Include `@file` and a brief responsibility statement per public header; retain applicable SPDX/attribution. Public namespaces/modules need a short scope description. Types, fields, enum values, constants and callback signatures need the meaning a caller cannot infer safely from their C++ type. Do not hide undocumented public members or extract private internals to inflate apparent coverage.

For every public fallible function, document the following where applicable:

1. Purpose and preconditions: supported capability/profile/firmware, binding/reference/configuration freshness and legal operation phase. State whether the call only validates, prepares, yields work, consumes an event, inspects retained results or changes local state.
2. Every parameter with `@param[in]`, `@param[out]` or `@param[in,out]`: exact unit/basis/direction, inclusive range, capacity/count meaning, null/empty behavior, aliasing restrictions and ownership. Distinguish bytes from frames, command increments from encoder counts and ramp time from acceleration.
3. Return meaning with `@return` and useful `@retval` cases: local status versus yielded/terminal operation outcome, error-detail interpretation and preserved raw protocol/controller evidence. Document meaningful precedence when multiple inputs can fail. `OK` must say which success it proves.
4. Publication rules: a rejected or invalid call leaves outputs/context unchanged; identify any explicit count-reset exception. An accepted event reporting a transport fault, deadline or drive failure can validly advance a context to a failed terminal state while the advancement call returns `Ok()`. Distinguish call validity from operation outcome. Explain when partial external effects can already exist despite atomic local publication. Typed read getters check kind/phase/identity and never manufacture a default value on failure.
5. Lifetime: call-only borrowed buffers; admitted work and retained data own their bytes. Context reuse, terminal-result retention/consumption, reference/string lifetime and whether returned views are invalidated by the next advance/reset. Do not borrow an input pointer for later execution by accident.
6. Time and progress: caller-supplied monotonic unit/domain, zero validity, wrap/backward-clock rules, deadline inclusivity, work budget and no-progress behavior, bounded storage and work. Distinguish an observation timestamp from a physical wire timestamp and a work budget from an elapsed-time guarantee. Pure functions say they acquire no time and perform no I/O.
7. Concurrency: independent contexts may be used independently when true; the owner serializes mutation of a shared context and its observers. No implied lock, ISR safety or callback reentrancy. Describe callback calling context and pointer/recursion restrictions where a real callback exists.
8. Side effects and evidence: which native writes can occur through yielded work, what cancellation/recovery invalidates, and what remains uncertain after submission without confirmation. TX completion, SDO acceptance, observed drive state, trajectory completion and physical standstill are different observations. Link the contract for the concrete operation and device-source pages instead of repeating a universal disclaimer on every arithmetic helper.

For value types, document default validity, initialization, units, ranges, sentinel values, counters/overflow and whether a field represents requested, effective, observed or estimated data. Document raw bit values separately from interpreted states. Use a shared type/module contract for repeated invariants, with a local link and explicit exceptions; avoid repeating an eight-point template on trivial declarations. Private comments explain a non-obvious invariant, arithmetic boundary, source contradiction or protocol ordering, not what the next line already says.

### Example from the public API

[checkNativeInteger](../../include/MotorControlCAN/Native.h) documents
the supported widths, signedness, exact input range and distinct errors
for width and range. The [contrast tests](../../test/multidrive_contract_test.cpp)
exercise the signed boundaries and show why the target field width matters.
Keep declarations and their examples aligned with the actual tests.

## Documentation build and verification

Both full native [CI jobs](../../.github/workflows/verify.yml) run the
[verifier](../../scripts/verify.py) with Doxygen 1.13.2. Quick mode lists the
omitted documentation and package checks. Use the [verification guide](../verification.md)
for local commands. Routine wording edits need local validation.

Keep these effective settings in the [Doxyfile](../../Doxyfile).

```text
PROJECT_NAME          = "MotorControl-CAN"
EXTRACT_ALL           = NO
EXTRACT_PRIVATE       = NO
WARN_IF_UNDOCUMENTED  = YES
WARN_IF_DOC_ERROR     = YES
WARN_NO_PARAMDOC      = YES
WARN_IF_UNDOC_ENUM_VAL = YES
WARN_IF_INCOMPLETE_DOC = YES
WARN_AS_ERROR         = FAIL_ON_WARNINGS
MARKDOWN_SUPPORT      = YES
GENERATE_LATEX        = NO
HAVE_DOT              = NO
```

Pin the tool version and verify its source or binary hash when upgrading.
Run the [documentation tests](../../test/documentation_test.py) to confirm
that missing documentation and broken references fail. Preserve the exit
status through log capture.

Use explicit `INPUT` paths for public headers and maintained user pages, `RECURSIVE = YES` for the actual include tree, and `USE_MDFILE_AS_MAINPAGE = ./README.md` to disambiguate the docs index. Exclude generated documentation, vendor/standards originals, extracts, copied baseline, audit/reports and build trees. Scope exclusion patterns to those paths; a bare `*/test/*` can accidentally exclude an entire checkout under a directory named `test`. Never fix warnings by setting `EXTRACT_ALL = YES`, suppressing broad public namespaces/macros or narrowing input until an API disappears. Generated public declarations need generated documentation or a precise justified treatment of internal overrides while typed public names remain covered.

Keep generated HTML, XML and warning logs in ignored build output.
Disable timestamps, use the repository version and avoid network access
during rendering. The [verifier](../../scripts/verify.py) checks the XML
against the installed header inventory. Keep its missing-header, member
and free-function checks intact. Review API semantics separately.

The normal local command is `doxygen Doxyfile`. Record its exact prerequisite/version and verifier integration in `docs/verification.md`. Run missing-parameter/undocumented-member fixtures in a temporary tree to establish that the gate fails; run those checks again when the docs tooling changes. Do not inject intentional warnings into production headers. No Doxygen installation is required merely to review a prompt-only change.

Run `python scripts/check_promptset.py` for maintained Markdown links
and provenance hashes. Run `python scripts/check_repository.py` for repository
structure and test registration. Check generated files, versions and API
coverage with the commands in [verification](../verification.md).
Compile public examples through source and isolated installed consumers.
Derive CLI examples from the tested command inventory and parser.

Every stage report adds a brief documentation record:

```text
Affected docs/API comments/examples/CHANGELOG: paths and reason
N/A decisions: item and concrete reason (for example, no public change)
Checks: exact command, version, result and retained log where useful
Open docs/evidence gaps: missing fact, affected claim and owning stage
```

At handoff, check this inventory against the shipped files and user workflows. Explain unaffected items and unavailable checks. Complete independent local checks.

## Source evidence for this contract

Live documentation-source inspection on 2026-10-23; no sibling edits, CI dispatch or hardware tests. Recheck revisions/dirty state under COMMON for execution. All paths below are relative to `Projects/`.

| Repository / local HEAD | Inspected documentation and source seams | Observed convention and deliberate CAN choice |
| --- | --- | --- |
| MotorControl-RS / `540e640c4bb7bff989082d765778fcaebfdf0d7e` | `AGENTS.md`, `README.md`, `CHANGELOG.md`, `include/MotorControlRS/{Units,MoveOperation}.h`, `src/Units.cpp`, `examples/probe_cli/ProbeApp.cpp`, `scripts/{verify,check_repository,bench_probe}.py`, `.github/workflows/verify.yml`, `test/units_test.cpp` | Exact units, unchanged outputs, caller-owned operations, concise README/source-install usage, retained coverage limits and offline maintained-link checks. No root Doxyfile/CONTRIBUTING/SECURITY/.clang-format was present: strict docs/style files here are deliberate additions from I2C practice. |
| ADS1115 / `235af3e8c722661a89a44766a4ccd903a654f6fe` | `AGENTS.md`, `README.md`, `CONTRIBUTING.md`, `SECURITY.md`, `Doxyfile`, `.clang-format`, `.github/workflows/ci.yml`, `include/ADS1115/Config.h`, `src/ADS1115.cpp`, `test/test_basic.cpp`, `tools/run_i2c_hil.py`, `examples/02_owner_safe_poll/main.cpp` | Explicit callback lifetime/uncertain effect, parameter comments, strict separate docs job, explicit Doxygen inputs and scoped exclusions. Reuse clarity/ownership, not automatic sensor recovery/profile replay, fixed version/contact details or another checkout's Git workflow. |
| INA228 / `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | `AGENTS.md`, `CONTRIBUTING.md`, `CHANGELOG.md`, `Doxyfile`, `.github/workflows/ci.yml`, `include/INA228/INA228.h`, `src/INA228.cpp`, `test/test_basic.cpp`, `tools/test_run_i2c_hil_parser.py` | Units/validity/cached diagnostic side effects in public types, warning-as-error docs with retained logs. CAN retains its own prompt/reference/evidence records despite INA228's narrower document retention policy. |
| SHT3x-main / `f65f15573e3c9b1ef04cce72ad08f307d021e563` | `AGENTS.md`, `Doxyfile`, `tools/sht3x_cli_contract.py` | Explicit simplicity/reuse rules, incomplete-doc warning gate and shared CLI execution classification. No imported sensor lifecycle or health/retry defaults. |
| MB85RC / `1bf7c293549b1038b2d8f3b7a8d655fa74201e6e` | `AGENTS.md`, `Doxyfile`, `include/MB85RC/MB85RC.h` transfer comments | Enum/parameter warnings and precise staged buffer/partial-effect/result contracts. CAN codec buffers remain call-only borrowed and admitted work owns data; do not copy MB85RC's retained application buffers. |
| MCP45HVX1 / `c6c7feefd79b9fc16ddc7b7786ad187e5185fde6` | `AGENTS.md`, `Doxyfile.api`, `.github/workflows/ci.yml` docs steps | Separate public-API extraction, explicit warnings and Doxygen 1.15.0 binary/hash pin. Reuse a small checked gate; a second Doxyfile is optional when one config suffices. |
| PCA9555 / `498178e4d9e4acb6fab7d8b816ad5021efe8806a` | `AGENTS.md`, `Doxyfile`, `include/PCA9555/Config.h` | One-attempt effect/count evidence and callback restrictions. Its `WARN_NO_PARAMDOC = NO` is not adopted: CAN requires parameter documentation. |
| FieldCore-node / `da94ed5280ed42ee3a55e0d977f9cb6565c56b51` | `AGENTS.md`, `src/devices/rs485_motor/Rs485MotorModule.cpp` | Actual prepare/next ownership, binding generations and write-effect projection. CAN documentation describes an independent prospective integration; no FieldCore CAN implementation or universal native field is inferred. |

All inspected sibling worktrees were clean except MotorControl-RS, which contained untracked TL57 reference material: `docs/pdf-extracted-md/Lichuan_TL-R_Serial_Examples_CN.md`, `Lichuan_TL57-R_Operation_Manual_CN.md`, `Lichuan_TL57-R_User_Manual_CN.md`, `docs/reference/lichuan_tl57_rs485_{models,registers,sources}.json` and `docs/vendor/lichuan_tl57_rs485/`. That material was unrelated to the inspected documentation seam. Historical audit HEADs for ADS1115/MCP45HVX1 differ; the live revisions above are the evidence for this contract, not assertions of upstream synchronization or successful sibling checks.
