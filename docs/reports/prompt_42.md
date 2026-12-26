# Prompt42 motion console and platform parity

See the [2026-11-15 independent re-audit](prompt_42.md#follow-up-review) for the current
source/stop review, console boundary corrections and repeated platform gates.

Scope: finite motion/action parsing and application integration, retaining the
existing installed operations and sole owner. Entry revision was `7bd63d15` on
`promptset/motorcontrol-can`, synchronized with its upstream; `main` was its
ancestor at `7878f7c`. The user explicitly requests merging this milestone into
`main` and no new branches until version0 is finished. No hardware, ports, flashing,
release tags or publication belongs to this delivery. Existing unrelated untracked
`.vscode` files are preserved.

## Evidence and prerequisites

[The source audit](../audit/PROMPT_42_SOURCES.md) records current RS/FieldCore
revisions, dirty state and actual symbols, and reopened original EN86/ZH86/EDS
facts. Native RPM destinations, ms ramp units, method numbers and zero-only2302
remain distinct. The public hidden2300 save during zeroing is a negative oracle,
not an adopted sequence. No parser chooses a dialect, proves a motor scale,
enables a drive before another action or upgrades fake qualification.
Prompts34-36's conditional operations and the existing W6 `AxisSession` stop path
are the consumed artifacts; their firmware/wiring/physical gates remain inherited.

## Delivered behavior

- One canonical inventory now dispatches simple/detailed absolute, relative and
  wrapped-angle moves, finite velocity, native home, enable/alarm-clear/position-clear
  and normal/fast stop. `velocity read` and `home read` use the existing ordinary
  typed driver read gate. Methods inspection is documentary only. Working grammar,
  effects, results, exact units and examples are in [the CLI contract](../cli_contract.md#finite-motion-and-actions-prompt-42).
- `MotionIntent` is reusable pure application intent. Explicit speed/ramp/scale
  facts replace boot defaults. Simple moves share RS's motor/load/native frame and
  nearest-even half-increment policy; `moveto` applies a supplied host origin.
  Detailed moves retain explicit frame/path/tie/rounding. INTEGER motor-turn/minute
  destination checks reject the in-range wrong267 value before any work; exact
  requests survive preview and final native quantization.
- `ProbeMotion` borrows one actual registered axis/session/live config/reference
  and actual typed prerequisite contexts. Native requests/stepping stay in existing
  `AxisSession` operations. The helper snapshots after the app turn, never receives
  CAN, advances another owner or creates grants. Separate frozen ordinary and
  normal/fast stop projections retain concrete native component evidence.
- Console storage reserves two ordinary correlations plus normal-stop, fast-stop
  and recovery correlations. Each stop owns one complete output slot independently
  of ordinary/control replies. Invalid/refused stop input cannot consume a stop
  reserve. Full output delays complete records and preserves owner progression.
- Normal-to-fast escalation, settlement before stop, one unqualified best-effort
 000B, held-never-sent recovery and UNKNOWN/no-replay reuse the native contract.
  Native stop-chain identity is stable across fallback/recovery and checked against
  hostile external replacement; it is local bookkeeping, never wire correlation.
  Stop, motion failure, cleanup and recovery results cannot overwrite each other.
- Checked idle host configuration and owned home/counter-clear epoch changes follow
  the same owner/session/selection. Historical reads remain stale; reference times
  are not renewed. Current controlword evidence is withdrawn on host edits without
  reopening a session or clearing an uncertainty fence.
- Shared source inventories, independent checker fixtures, exact transcript commands
  and relocated package consumers include all new application files. Installed
  C++11 core and optional SDK boundaries remain unchanged.

[Prompt 57](prompt_57.md) later connected `motor-release AXIS_ID` to
`prepareRelease`. [P1](P1.md) records its admission limits and trial evidence. `motion stored` is caps-only gated:
native `REUSE_STORED` verifies and updates differences, while stored-only semantics
do not exist. Qualification install/revoke command shapes remain caps-only native
evidence obligations under35/36; an application supplies exact measured records,
never a console all-true switch. Broader Q20, reverse/start/stop, mode6/input/
reference, PDO, communication and persistence source gates remain with their owners.

## Independent review and regressions

Parallel agents independently checked primary sources, native expectations,
stop/uncertainty/correlation and actual SDK inputs. Confirmed defects found during
integration were fixed: malformed stops taking reserved output; cancellation of a
replaced native context; stop projection absorbing a different native chain;
host/native configuration follow; relative displacement versus endpoint formatting;
simple absolute-origin/motor-angle framing; and an unnecessary retained-operation
temporary exceeding the measured chain budget. Tests exercise these observable
failures rather than mirroring implementation helpers. A central registration
failure correctly caught the new third transcript producer argument; both the
checker and its independent failure fixture were updated, without relaxing the gate.

Native fakes cover every working route family, unsupported/invalid/stale cases,
exact numerics, quantization, actual payloads, lost replies, no replay/save/hidden
enable, cancellation settlement, normal/fast congestion, held recovery, late replies,
result lookup/release and hostile replacement. Python parses actual JSONL with
duplicate-key/nonfinite/line-bound rejection, exact string fractions and matching
asynchronous identities. Existing owner/TWAI/S2 platform fakes continue checking
the single receive path, clock wrap, queue pressure and recovery.

## Verification

The retained summaries below contain actual commands, tools, status and logs.
Local full verification passed; exact-commit remote CI is checked at synchronization; a passing
YAML/source-presence check is never represented as execution.

| Gate | Result / evidence |
| --- | --- |
| Native focused motion/read/settings/owner/JSONL | Passed integrated suites. Final motion console:22,933 checks including invalid-input counters; five affected suites passed again after the final diagnostic assertion. New intent and velocity/home suites use the real shared application/session/owner |
| Central full and strict documentation | Passed126/126 native/Python contracts, registration, fresh version/object output and strict Doxygen1.13.2. `.build/p42-full/20261111T161657484020Z-25644-xyxjwonh`, indexed by `.build/p42-full/summary.json`. Windows quick and Linux sanitizer gates also run remotely on the final commit |
| Package/export and isolated consumers | Passed separate full package gate: independent public/application headers, C++11, C++17/no-RTTI, relocated installed/exported/offline consumers and missing-dependency negatives. Same receipt, `16_package.log` |
| Arduino3.3.11 and ESP-IDF5.5.5 | Compile/link plus actual shared-input checks passed for Arduino S3, standalone IDF S3/S2/OPTAK, S2 bench and separate core component. Receipt `.build/p42-firmware/20261111T161657488021Z-54640-1c59w2v_`, indexed by `.build/p42-firmware/summary.json`; no hardware commands |
| S2/S3 `-Os` / `-Og` stack | Strict frame2048 / known-chain6144 gate passed without exemptions; `.build/p42-stack/report.json`: largest frame2016 bytes, largest known chain5888; sizes and incomplete edges retained |
| Repository/generated/planning/diff | Passed actual version/object freshness, test registration, package manifest, promptset working/INDEX integrity and diff checks; original140 artifacts unchanged |

The default SDK entries compile the shared inventory/dispatch and remain passive,
with CAN inactive until explicit local setup. They instantiate no qualified motion
attachment or device grant. A configured application attaches its actual borrowed
session/prerequisites through the same public bridge as a native caller. The shared
IDF S2 image uses UART0/core0; S3 USB/core1 does not substitute for it. Arduino S2
remains blocked by the pinned SDK console conflict. P4's broader adapter/image
work remains the existing backlog. Physical delivery, stopping, service-gap,
high-water, electrical and firmware qualification are unperformed here.

Storage bounds: input256/24 tokens, records512 including NUL, console input budget32
bytes/turn, two ordinary/two control/one-per-stop output slots and five correlations.
The owner retains its previous capacities/work budgets. Native batch stays
4096 input bytes/65536 captured output bytes/2000000 turns. New helper storage is
optional stationary application memory, not automatic core or mandatory SDK storage.
Measured S2/S3 ABI sizes: `ProbeConsole`6744, optional `ProbeMotion`3528, `SimpleMoveIntent`88 and `AxisSession`35752 bytes. The12,288-byte task stack is unchanged. Graph bounds are in the stack receipt; unknown/indirect/
SDK/libc edges remain lower bounds, never runtime stack guarantees.

## Handoff

Commit/push the checked complete milestone on the existing execution branch, verify
automatic required CI on that exact commit, then merge into `main` as explicitly
authorized and verify synchronization/final CI. GitHub main is unprotected with no rulesets (inspected read-only); a safe fast-forward preserves the exact tested SHA. The final handoff identifies actual
SHA/run status; no earlier green commit substitutes. Continue on `main` until version0
is finished, without new branches. [Prompt 43](prompt_43.md) subsequently added the
independent Python console and evidence client. Existing hardware/source obligations
remain visible in coverage/backlog rather than being called solved by this parser.

## Follow-up review

Prompts 41–42 · 15 November 2026 · Reviewed revision `635cb95e7816fb57073212bd584e944799b0f009`

The [source record](../audit/PROMPTS_41_42_REAUDIT_SOURCES.md) identifies the sibling revisions and primary evidence.

### Confirmed findings and corrections

| Finding at the entry revision | Correction and regression |
| --- | --- |
| A foreign `DeviceEvidence` collector could route `capture-read` into a different app/owner. | One graph check includes app, owner, service storage and optional collector. Both attachment paths and capture-plan admission reject mismatches. The regression tests foreign app/owner combinations and a successful same-graph nine-field capture. |
| Active discovery changed the public host selection to the last scanned target, including an initially unselected app. | `requestDiscoveryRead` passes its explicit target through the existing read preparation/reservation path. Progress uses the retained read target; selected-target getters retain their original checks. Tests preserve an absent or different selection every turn, through completion/cancellation/release, and reject non-discovery read kinds before work. |
| Discovery terminal/lookup records omitted cancellation, interface-change and deadline flags. | Freeze those independent summary flags alongside the existing collection outcome. A passive scan can normally exhaust its deadline; finding outcomes remain separate. Tests compare terminal and retained lookup for all three endings with no traffic. |
| Settings/PDO summaries replaced native failure causes/details with masks; communication/persistence records also omitted the original status detail. | Preserve additive `native_outcome_code` and `status_detail` fields, retaining existing summary/mask fields and full unsigned aborts. Tests cover timeout, cancellation, success and frozen lookup after native storage release. |
| Canonical result/release/cancel metadata described only the earlier read/recovery subset. Console driver/control success branches lacked direct route tests. | Correct inventory descriptions; test actual parser-to-typed-API payload units, readback/getters, retained correlation and whole-candidate refusal before traffic or operation consumption. |

The independent stronger motion review found no new defect in dimension checks,
exact coordinates, zero-without-save, no enabling, lost trigger/late reply,
stop settlement/recovery/escalation or retained motion/stop correlation. Existing
`probe_motion_actions` tests already cover qualified forward/reverse velocity and
homing; these were verified rather than reported as missing from another file.
Newer RS features outside the original assignments were not imported. Existing
Q20, model/firmware, DO, native velocity, homing and release gates remain explicit.

### Verification

The final fresh full run passes with GCC15.1, CMake4.0.1, Python3.12.10 and
Doxygen1.13.2:

```text
python scripts/verify.py --mode full --compiler gcc --build-dir .build/audit4142-full-final
142/142 registered CTest contracts passed; separate package gate passed;
strict documentation and public XML contracts passed.
```

This includes the real native console, JSONL/client/campaign regressions,
independent headers, source/export and relocated installed consumers,
C++11/C++17/no-RTTI, isolated native applications and negative dependency tests.
Focused integrated checks also pass, including actual settings/commissioning
success, cancellation and lost-reply vectors. Version/catalogue freshness,
repository/registration, planning integrity and diff checks pass. Full logs and
command/tool/status metadata are retained in
`.build/audit4142-full-final/20261114T231504506415Z-47280-9apggk2n/`.

The initial foreign-graph regression failed against the original code. One early
full run also mixed pre-correction objects with the final direct-attachment test;
an incremental rebuild confirmed stale objects, and the unchanged repository
contract separately exceeded its90-second limit during concurrent firmware work.
It passed in isolation (19 tests,12.214s). The final full run used frozen code and
passed all contracts in130.49s without changing tests, timeouts or gates. Failed
attempts remain under `.build/audit4142-full/`.

| Current-tree compile gate | Result and evidence |
| --- | --- |
| Arduino S3 | PASS,113 actual compiler entries, PlatformIO6.1.19/Arduino3.3.11 |
| Standalone IDF S3 | PASS,537 entries, ESP-IDF5.5.5, all43 original SDK hashes |
| Shared console IDF S2 | PASS,515 entries, same application/owner/console inventory |
| Isolated IDF component | PASS,501 entries, separate staging and real link |
| Strict target stack gate | PASS, S2/S3 at `-Os`/`-Og`, no flag drift or baseline allowances |

Firmware gates verified target/configuration, linked ELF/BIN and exact compiler
inputs. All31 shared inputs match and all107 production source/header hashes
remained unchanged. Summaries are below `.build/audit4142-firmware-*`, aggregated
in `.build/audit4142-firmware-results.json`. IDF commands use the existing
hash-exact `C:/pio/packages/framework-espidf` and isolated `C:/esp/v5.5.5` tools;
the earlier `C:/esp` SDK checkout was rejected for CRLF source bytes. It was not
modified and that rejection was not converted into a pass. The stack report is
`.build/audit4142-stack/report.json`: maximum frame2016/2048 bytes, maximum
measured chain6064/6144 bytes. Chains remain lower bounds, not runtime watermarks.

Linux GCC and Clang sanitizer checks required CI. The Windows checks excluded those runtimes.

No flashing or physical test occurred. The host checks and firmware builds leave motion, wiring and watchdog behavior unqualified.
