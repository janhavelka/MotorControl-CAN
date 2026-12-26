# Prompt 13 - Bounded SDO transfer lifecycle

**Reopened by audit W5.** [Packet 5](handoff_19_33/packet_5.md) changed abort and controller-event settlement and added the drain marker. Quarantine statements below describe the earlier contract.

**W5 closed, 2026-11-03.** Packet 5 delivered W5 in `73f029b`, and [packet 10](handoff_19_33/packet_10.md)'s closure audit confirmed it for host scope, with CI green at `5306eaf`. [Packet 11](handoff_19_33/packet_11.md) left remote ordering unproved.
[Prompt 55](prompt_55.md) later permitted reuse under an explicit risk
policy. The default uses a marker. `NONE` retains the Q18 gate. A marker
cannot prove server ordering or settle an earlier write’s effect.

## Scope and current state

Implemented the selected CANopenNode application adapter with bounded transfer
progress, copied admission intent, immutable deadlines, retained evidence and
persistent per-channel quarantine. No controller I/O, hardware exchange,
automatic retry, motion operation or channel reopening is implemented here.
Complete: focused contracts, independent reviews, integrated local verification
and implementation-checkpoint CI pass. The checkpoint is committed and synced;
the final documentation/build-standard closure receives its own exact-commit CI
check before handoff.

Started clean at `1e3df68215d2786252e8edacce45aaa5c039c62f` on the continuing
`promptset/motorcontrol-can` execution branch. Configured upstream is
`origin/promptset/motorcontrol-can`; fresh fetch showed 0 ahead / 0 behind.
The original assignment, COMMON/shared contracts, actual workflow/verifier and
prerequisite 5/6/11 code and reports were inspected before implementation.

## Implemented contract

| Requirement | Delivered behavior and evidence |
| --- | --- |
| One selected engine/storage | [Optional SdoClient](../../adapters/canopennode/SdoClient.h) promotes the existing channel storage; CANopenNode remains the only protocol engine. The old bridge is a compatibility facade over it, without duplicate callbacks, engine or TX queue |
| Channel isolation | Two fixed unique physical routes on one interface; one active/retained transfer per route. Duplicate/crossing IDs reject regardless of logical axis/subaxis/profile/epochs. Unrelated frames remain available to the sole application dispatcher |
| Owned admission | [Portable intent/result](../../include/MotorControlCAN/canopen/SdoTransfer.h) retain channel/binding/configuration epochs, operation/request/step identities and complete payload. Refused admission changes no ID or storage |
| Independent evidence | Local rejection, retirable software staging, possible TX, confirmed TX/ACK, matching SDO success, full abort, timeout, cancellation, transport failure, reboot and bus-off remain separate. Protocol acknowledgement is not motion completion |
| Required forms | Exact 1-32-byte expedited/segmented uploads/downloads using the selected engine; all supplied EDS scalar widths 1-4 covered. Checked unsized expedited prefix normalization, declared size, capacity, toggle, final total and canonical initiation checks; no block transfer |
| Unsupported discovered form | Explicit UNSUPPORTED result for disallowed segmented upload after initiation; selected-engine client abort staged within original queue/overall bounds. Retained result never claims an unsent abort reached the peer |
| Fixed time | Absolute exclusive admission deadline never renews. First queue cutoff remains fixed at admission; later frame staging and actual-handoff response intervals clamp to remaining overall time. Backward time rejects; subtraction before addition handles UINT64_MAX safely |
| Terminal ownership | First terminal remains immutable until explicit release. Bounded cleanup can continue after release without altering the terminal, its original deadline or quarantine |
| No unsafe reuse | Any unsuccessful possibly transmitted transfer quarantines its route, including a non-changing upload with a late-reply risk. Bus-off/reboot and transport failure invalidate applicable channels. Release, tokens, quiet time and client abort do not reopen them |
| Effects | Unqualified uploads can change state. effectPossible remains distinct from effectUncertain and service success; only explicitly reviewed non-changing reads have no changing effect. Full server abort does not roll back earlier workflow writes |

The adapter accepts only explicitly source-backed routes. Every configuration
requires an external fresh-session/local-TX/RX premise. A new C++ object or a
matching probe cannot manufacture that premise. Bounded reviewed non-changing
confirmation must already be supplied or performed under that premise before
changing work is admitted. Current Lichuan read-effect qualification remains
open; host synthetic qualification flags are not device evidence.

The staging port performs no physical I/O. `nextTx` marks possible transmission
before returning bytes because actual controller acceptance may transmit at
once. Callers must not cache/replay handed-off work after cancellation/expiry.
`confirmTx` records only the current frame's controller report. The selected
native timers receive zero elapsed time; owner-supplied microsecond queue,
response and overall cutoffs govern the lifecycle independently of native
per-segment timer resets. Work per call is explicitly bounded in Doxygen.

## Source confirmation and recurring audit

Source-confirmed: original EDS `1200sub1/sub2`, lines 329/338, are RW U32,
PDO=0 with literal defaults `$NODEID+0x600` and `$NODEID+0x580`. These are
metadata, never installed route facts. Independent counting confirms 202 typed
entries: 42 U8, 91 U16, 61 U32, one I16, seven I32, all 1-4 bytes. Original
EDS SHA-256 remains
`dd3c96e7282c012a522dddb5bbdbbf561c1f5c23716b31f12472f45829d4f52c`.
No manufacturer claim, ledger permission, firmware fact or object definition
was changed; generated freshness remains independent and active.

Primary selected-engine source at pin
`9b8beed8367241e96ac03f916cd5a500bcb2cf23` confirms command/segment bit layouts
in `301/CO_SDOserver.h`, upload/abort/timer behavior in `301/CO_SDOclient.c`
and copied callback/FIFO ownership. The adapter adds exact object filtering
before native abort callbacks, scalar width normalization for unsized `42`,
FIFO draining and owner cutoffs. Public-example sleeps supply neither matching
acknowledgement nor transaction identity. No vendor timing is inferred from
native timeout arguments or the manual's approximate enable-step interval.
No device fact was physically measured.

| Checkout | Revision and current dirty state | Actual implementation/caller/test seam and CAN difference |
| --- | --- | --- |
| MotorControl-RS | `bd831c859daa9c8c07b8d27a2dd879bb4e750511`; 17 modified documentation files plus untracked `docs/reports/2026-10-29_ess_software_contracts.md` at audit | `examples/common/RtuBusOwner.cpp` admit/result/release/collect/cancelActive/cancel, RtuRunner cancel, ProbeApp callers, bus_owner/runner tests. Inspected implementation/caller/test files remain clean. Copy intent and avoid pumping unsent work to cancel; RTU quiet recovery is not SDO reuse proof |
| ADS1115 | `235af3e8c722661a89a44766a4ccd903a654f6fe`, clean | `src/ADS1115.cpp` explicit no-effect versus indeterminate callback classification; CAN keeps service/effect facts separate and does not copy sensor retry policy |
| INA228 | `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b`, clean | Reset-owned state marked suspect before CONFIG.RST and raw reset dirty-state regression; no implicit reset/recovery is imported |
| MB85RC | `1bf7c293549b1038b2d8f3b7a8d655fa74201e6e`, clean | WriteCommit, verified-write WAITING_FOR_RECONCILIATION/resume and one-write/one-read tests. CAN copies payload instead of borrowing expected data, and never treats readback as general session retirement |
| RV3032-C7 | `aabd8d9204e75072403fefb60cf8d2679a7f56de`, clean | Attempted/ambiguous calendar-write evidence, later readback and post-commit failure tests. Retain original failure; RTC readback does not authorize replay or drive reconciliation |
| FieldCore-node | `5ad9292dc8481cf08be9a61f662495a6474d1da0`, clean | MotorControl contract, Rs485MotorModule frozen target/deadline/correlation and host motor tests. Framework remains read-only; no RTU address/native RPM or application health assumptions enter common CAN |

No behavior claim relies on the dirty RS documents; the live documentary delta
is explicitly separate from unchanged implementation paths. No sibling suite,
repository mutation or hardware action was performed.

## Review and corrections

One implementer owns production session storage, portable contracts, CMake and
Git. Independent vector construction and compatibility migration ran in
disjoint paths using the inherited available model/effort. A fresh-context
`gpt-6-astra`, high-effort reviewer independently inspected deadlines,
cancellation, effects, cleanup after release and route qualification.

Confirmed issues fixed before exit:

- Stronger review exposed a missing explicit freshness premise for bootstrap
  configuration. It is now required even when non-changing confirmation has
  not yet completed; a successful stale read cannot establish freshness.
- Lead review found first-service queue-cutoff renewal. The initial cutoff now
  remains fixed at admission; an admit-0/service-4/cutoff-5 regression proves
  the queued frame cannot escape at 5.
- Legacy timeout marker differences are translated only in the compatibility
  facade; production local timeout never becomes a valid peer abort.
- Static archive ordering initially left port symbols unresolved. The single
  port object now belongs to the same engine archive, preserving ordinary
  static linking without duplicate symbols or forced consumer flags.
- Optional adapter plus enabled tests initially duplicated a Ninja configure
  dependency. One pinned engine creation path now owns its hash/dependency
  checks; both optional build modes pass without weakening provenance.
- Per-call documentation now includes initiation, a possible abort progression
  and FIFO drain rather than understating the bounded work.
- The promoted C++ port object explicitly compiles as strict C++11 in the
  mixed C/C++ engine archive. Public Doxygen states the external no-duplicate
  premise required for successful-channel reuse; host tokens cannot prove it.

## Verification

Tools: Python 3.12.10, CMake/CTest 4.0.1, Ninja 1.12.1, MinGW GCC/G++ 15.1.0,
Doxygen 1.13.2. Local Clang/Linux sanitizer runtimes and clang-format are
unavailable; the existing CI provides GCC 13/Clang 18 ASan/UBSan. Source style
follows the existing four-space direct-function convention.

| Check | Actual local result / evidence |
| --- | --- |
| `.build/p13` strict C++11 configure/build | PASS; 5 focused contracts: lifecycle, checked adapter, retained owner, retained fit and native consumer |
| Independent production fake server | PASS 6021 checks in `test/sdo_transfer_test.cpp`: sizes/sign-preserving raw bytes, sized/unsized, 32-byte FIFO boundary, toggle/final/size faults, unsupported cleanup, route aliases, copied payload, stable terminal, every cancellation boundary, stalled/delayed TX, immutable cutoffs, UINT64_MAX, reboot, bus-off, two nodes and two channels of the same node |
| Independent selected-stack byte probe | PASS 110 checks; `.build/p13-vectors/vectors.cpp`, actual pinned C engine and independently specified frames |
| Stronger adversarial harness | PASS 66 checks; `.build/p13_deadline_review.cpp`, cleanup after release, bus-off retirement, between-segment cancellation, stale reports and mutation of caller route facts |
| Standalone retained commands | PASS service fit 1/1 in `.build/p13-fit-standalone`; owner/contrast/fit 3/3 in `.build/p13-owner-standalone` |
| Optional application adapter | PASS explicit source-pin build with BUILD_TESTING=OFF in `.build/p13-optional`; optional+tests build and lifecycle contract in `.build/p13-optional-tests` |
| Repository checker and strict Doxygen | PASS; 15 repository failure/registration tests and direct `doxygen Doxyfile` |

`python scripts/verify.py --mode full --compiler gcc --build-dir .build/p13-full`
passed 24/24 non-package CTests, the independent package contract and strict
Doxygen/API extraction (12 installed headers plus the optional adapter API).
Retained run: `20261029T154634751591Z-89236-8j_56aq0`. It builds isolated
source/install/export consumers, C++11/C++17/no-RTTI and independent headers
without the adapter, stack, Python, ledger or references in the core package.

`python scripts/verify.py --mode quick --compiler gcc --build-dir .build/p13-quick`
passed 23/23 CTests, retained as `20261029T154746140084Z-85404-9qwbhjau`.
After the final explicit C++11 setting and public reuse-premise clarification,
the same quick command passed 23/23 again, retained as
`20261029T155824186969Z-69180-5_iqb8xp`; four focused native contracts and
direct strict Doxygen also passed.
Version/object freshness, repository and source integrity passed. An altered
external upstream source intentionally failed optional CMake configuration
with its exact SHA-256 diagnostic; `.build/p13-pin-negative/negative-command.log`
retains the command and failure. Original sources and generated objects remain
unchanged. Staged and committed provenance are checked around delivery.
These are host results, not physical CAN, firmware or manufacturer capability
qualification.

## Documentation and maintainability

The [service guide](../canopen_services.md) owns forms, time precedence,
effects, cleanup, route premises and quarantine. Adapter README owns actual
optional-target commands; source Doxygen covers fields, lifetimes, time,
borrowing/overlap and failure behavior. README, CHANGELOG, package/owner guides,
source map, coverage, backlog, roadmap and PROGRESS reflect the new boundary.
No ledger row is promoted to a typed semantic function or hardware coverage.

Reused/simplified/removed: one selected engine and the old storage/port are
promoted; the duplicate fake port implementation is removed; the legacy bridge
is a facade. New abstractions are only portable owned service values, a fixed
two-channel adapter, per-frame reports and the optional CMake target. No virtual
registry, universal operation state, heap, I/O, hidden clock or retry is added.
Current Windows x86-64 sizes: adapter 1464, intent 112, completion 208, port 88,
native client 176, compatibility facade 1624, outer proof owner 2616 bytes.
Nested sizes overlap; none measures embedded RAM, stack, service gaps or timing.

## Remaining boundaries and handoff

No deferred uncertainty fix belongs to this lifecycle. Channels remain
unresolved when safe reuse is unproved. Prompt 14 owns deeper adversarial
correlation and evidence-backed reconciliation; 15/17 own events/PDO; 23/24
own full application-owner integration/recovery; 27 owns actual SDK/controller
retirement. The current port deliberately rejects unreviewed non-little-endian
targets. Lichuan source/model/firmware/read-effect/write gates remain open.

Implementation checkpoint `48c80b5ad177f428bd73d6d2cad3881e4d37b8aa` is pushed
to `origin/promptset/motorcontrol-can`; a fresh fetch confirmed 0 ahead / 0
behind. Working, staged and committed source-integrity checks passed, as did
`git diff --check`. Its [CI run 40905770119](https://github.com/janhavelka/MotorControl-CAN/actions/runs/40905770119)
passed Windows quick verification and both Linux GCC/Clang full ASan/UBSan,
package and strict Doxygen gates on that exact SHA.

The final closure commit's synchronization and exact-commit CI are checked
before handoff and reported with its resulting SHA. No firmware, physical test
or claimed device support is hidden behind the native results.

## Follow-up review

[Prompt 13](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/v2/13_sdo_lifecycle.md) · 29 October 2026 · Reviewed revision `56da84491c8b7fb0b58a4659a3e0f4383b6cd6d2`

Implementation diff `1e3df68..56da844`.

### Confirmed findings and corrections

1. `SdoClient::receive` required a pending response and empty staging even for
   a server abort. After a segmented initiation or nonfinal reply, the next
   frame is already staged; a valid abort was ignored and `nextTx` could send
   that frame afterward. Both upload and download reproduced
   `consumed=0 terminal=0 sends_after_abort=1`. The pinned
   [CO_SDOclient.c](../../experiments/canopen_service_fit/vendor/CANopenNode/301/CO_SDOclient.c)
   callback accepts aborts in every non-IDLE state, and its
   upload/download processing handles them before normal response states.
   The adapter now accepts a full matching abort after possible transmission,
   checks its object before mutation, retires staged TX and lets the selected
   engine publish server-abort evidence. Wrong-object aborts preserve staging;
   untransmitted requests cannot acquire abort evidence. Quarantine, raw abort
   bits, unrelated channel progress and first-terminal retention survive.
2. `confirmTx` also used the pending-response flag. A valid nonfinal reply
   could therefore invalidate the newest controller handoff report before
   another handoff occurred. A five-byte download reproduced service success
   with a rejected actual TX report and `transmissionConfirmed=false`.
   Confirmation now checks live ownership, current frame, possible TX and
   expiry without requiring a pending response. The next handoff still
   supersedes the token; terminal results remain immutable. Reports never
   renew queue, response or overall cutoffs.

Added regressions first: they failed on the two original guards before the
corresponding fixes. Both directions and two segment stages exercise abort
retirement; another node continues normally. Confirmation vectors cover the
reply-before-report ordering and stale tokens after the next handoff.
Independent reviewers rebuilt the corrected actual target and found no
additional confirmed defect.

### Source evidence

All inspected sibling worktrees are currently clean. Historical dirty-state
facts in the [implementation report](prompt_13.md) remain unchanged there.

| Checkout | Current revision | Implementation and caller/test seam |
| --- | --- | --- |
| MotorControl-RS | `af06eac6846e10f38d0f02fd641f545f2f53f2ad` | `examples/common/RtuBusOwner.cpp` copied admission/result/release/cancelActive; `RtuRunner.cpp` cancellation; ProbeApp callers and bus_owner/runner tests |
| ADS1115 | `235af3e8c722661a89a44766a4ccd903a654f6fe` | `src/ADS1115.cpp` cancellation callback no-effect/indeterminate boundaries and lifecycle tests |
| INA228 | `b28c5ea69bcb4d26b351c52c24d3c6fae9fd282b` | `src/INA228.cpp` `_cancelJob`, reset invalidation and raw reset tests |
| MB85RC | `1bf7c293549b1038b2d8f3b7a8d655fa74201e6e` | `src/MB85RC.cpp` WriteCommit, retained verification/reconciliation and no-replay tests |
| RV3032-C7 | `aabd8d9204e75072403fefb60cf8d2679a7f56de` | `src/RV3032.cpp` attempted/ambiguous writes, later readback and post-commit failure tests |
| FieldCore-node | `5ad9292dc8481cf08be9a61f662495a6474d1da0` | `include/TunnelMonitor/contracts/MotorControl.h`, `src/devices/rs485_motor/Rs485MotorModule.cpp`: binding/deadline/terminal retention and independent effect projection with native host tests |

RS advanced six commits from the earlier `bd831c8` audit: typed velocity/homing
reads and shared application/parser coverage were added, and prior documents
were committed. Direct diff confirms the inspected RtuBusOwner/RtuRunner and
their bus_owner/runner tests are unchanged. Other sibling revisions match the
implementation audit. CAN retains copied service storage and permanent channel
quarantine; neither RTU quiet recovery nor sensor readback becomes SDO reuse
proof. No sibling suite or repository mutation was performed.

Original EDS `1200sub1/sub2` at lines 329/338 still contain RW U32 defaults
`$NODEID+0x600` and `$NODEID+0x580`. Its SHA-256 remains
`dd3c96e7282c012a522dddb5bbdbbf561c1f5c23716b31f12472f45829d4f52c`.
Independent raw counting confirms 202 typed entries: 42 U8, 91 U16, 61 U32,
one I16, seven I32. All 11 engine source/license hashes match the selected
`9b8beed8367241e96ac03f916cd5a500bcb2cf23` manifest. Pinned public-example
sleeps still provide no transaction acknowledgement. No manufacturer claim,
reviewed permission, source artifact or generated catalogue changed.

### Verification

- Focused native build and five lifecycle/adapter/owner/fit/consumer CTests:
  PASS after both fixes; lifecycle executable reports **6,254 checks**.
- Independent state harness: PASS 768 command-byte states, abort-before/after
  staging and delayed-report vectors in both directions. Actual before/after
  output is retained in `.build/p13-audit-state/result-before-fix.log` and
  `result-after-fix.log`.
- Independent vector harness: PASS 3,845 protocol assertions plus 96 report,
  cutoff and byte-for-byte terminal-retention assertions, under
  `.build/p13-audit-vectors`.
- `python scripts/verify.py --mode full --compiler gcc --build-dir .build/p13-audit-full`:
  PASS 24/24 non-package CTests, independent source/export/relocated installed
  consumers, 12 independent public headers, C++11/C++17/no-RTTI, missing-package
  dependency rejection and strict Doxygen/API extraction. Corrected-tree run:
  `20261029T161621046602Z-69872-vuv9zrn3`. This full run covers the quick contract
  set and adds package/documentation checks; no second quick run was needed.
- `python scripts/check_promptset.py` and `git diff --check`: PASS. Original
  134 artifacts, 99 EDS indexes, 202 typed entries and 53 manual items remain
  intact. Staged/HEAD checks are repeated around delivery.

Local tools: Python 3.12.10, CMake/CTest 4.0.1, Ninja 1.12.1, GCC 15.1.0 and
Doxygen 1.13.2. Linux sanitizer/Clang execution is unavailable on this Windows
host; the configured final-commit CI supplies both GCC/Clang ASan/UBSan jobs.

### Scope and implementation

The corrections change two state guards and retire existing staging;
they add no state, allocation, retry, dependency, codec engine or public API.
Source Doxygen, the service guide and CHANGELOG describe the corrected
ordering; portable outcome documentation now says admission rejection rather
than implying that the adapter returns Status. Coverage/PROGRESS link this
audit. Backlog/roadmap ownership and installed support are unchanged.

Core installation/export still contains only portable values/codecs, not the
adapter, native stack or vendor references. The retained proof remains one
facade over the selected engine. Common non-CANopen outcomes do not require
SDO acknowledgement. No hardware traffic, motion, firmware qualification or
channel reopening was added; reconciliation remains prompt 14.
