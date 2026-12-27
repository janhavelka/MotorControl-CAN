# Common execution contract

Use [AGENTS.md](../../AGENTS.md) and this contract for each [driver package](driver/README.md).
The [execution order](driver/SEQUENCE.json) lists the unfinished packages.
Use the [P7 inventory](../reports/P7.md) for ownership and the [archive](archive/v2/README.md)
for historical decisions and verdicts. Optional platforms and application
policy stay separate.

Follow the [Git workflow](../../AGENTS.md#git-workflow) on `main` through version0.

## Read and prepare

When assigned a [software stage](software_completion/README.md), follow
its [manifest](software_completion/SEQUENCE.json) and host exit. Apply
the shared contracts and the relevant parent package's evidence rules.
The host report can record an outstanding physical test without claiming
the parent package is complete. A host failure stays open. Do not start
a driver prompt or a bench procedure from a software stage.

1. Read the applicable parent and root instructions, the package, its current evidence and the progress row. Inspect the branch, upstream, worktree and incoming changes. Maintenance of these prompts does not start implementation.
2. Read the relevant sections of [CONVENTIONS.md](CONVENTIONS.md), [DOCUMENTATION.md](DOCUMENTATION.md), [MAINTAINABILITY.md](MAINTAINABILITY.md), [DELEGATION.md](DELEGATION.md) and the [MULTIDRIVE.md](MULTIDRIVE.md) rows for the source prompts listed in the driver index. Read relevant requirement/architecture/API-map sections and changed contracts, not every historical report. These contracts remain binding; a short reading route does not waive them. In a fresh session, reload the relevant contracts rather than relying on remembered identifiers.
3. For every prompt, refresh MotorControl-RS HEAD and dirty state and read the RS code for this seam; RS is authoritative. Check HEAD and dirty state only for siblings this prompt names, and inspect only the seam it states. Inspect current FieldCore-node read-only for ownership or integration changes. If HEAD, dirty state and seam match the last recorded row, write "unchanged since prompt N" and do not reread. A sibling row must name a behavior adopted or rejected, with path and symbol. This does not relax vendor evidence, safety, uncertainty or verification rules. Record the delta. A symbol search locates evidence; read enough implementation to establish meaning. Unchanged unrelated modules and suites need not be reread or rerun. If a source is unavailable, identify the limit and use the pinned evidence only for its covered seam.
4. For device facts, verify the applicable original PDF/EDS/hash and exact pages. CL86-C is a finished drive, not an identified IC. Keep conflicting firmware/model facts explicit. Check predecessor outputs actually exist and passed; do not assume a report means unfinished code is usable.
5. The [prompts 34-50 repair audit](../audit/PROMPTSET_AUDIT.md) closed W1 to W8 in [packet 10](../reports/handoff_19_33/packet_10.md). It stays the historical source of its decisions (DEC-1 to DEC-8) and of its W10 and W11 order. The [15 November disposition](../audit/2026-11-15_auditor_disposition.md) checks each finding against later code and identifies corrections to historical summaries; follow current service contracts for complete correlation premises. Closure qualifies no release command, moving stop, relative wire base or physical scale, so a lifecycle that consumes such a fact keeps its evidence gate.

## Current bench rules

Keep one lead on the active CAN interface. Record the initial state, restore volatile
changes and verify readback. Record unresolved cleanup before handing off.
Historical waivers apply only to their stated periods and experiments.

**S2 reset guard (rule 4).** The [S2 flash tool](../../scripts/s2_flash.py)
requires both axes to be released and still before a reset or flash.
Its build record retains the rule number from the
[historical bench instructions](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/v2/absence.md).
The tool documents the required evidence and attended procedure.

**Attendance for tests (17 December 2026).** The owner wants no confirmation
codes. Accept one plain-language attendance confirmation for the agreed
test sequence on the same fixture. While the attendant remains present
with the independent cutoff and visible shaft marks, pass `--attended`
to each applicable `scripts/s2_bench.py` invocation. Handle trial numbers
in the runner and campaign log. Do not ask the owner to copy them or to
repeat a confirmation for each node, stop or routine test. Record missing
observations as unknown. Request physical actions or information only
when the test depends on them. Attendance does not carry over to an
unattended run.

**Standing bench authorization.** On 2 November 2026 the user stated, for this whole promptset: physical tests are generally allowed; the bench is ready, with two drives in series, free shafts and motors fixed to the table; run everything the work needs; and run as many subagents as needed. So do not stop to ask before a physical test or motion a prompt or packet needs. Check the fixture by what software can see, such as port identity and fresh readback, and report what ran. Ask only for something only the operator can supply: a physical action, an observation software cannot make, or a changed fixture. This does not change the evidence rules: an observed result stays scoped to its specimen and firmware, and one lead alone controls the port and active CAN requests.

## Check facts and correct errors

Use the focused evidence sections named by the prompt. They are research seeds, not approved constants. Reopen the original manufacturer PDF page and EDS section for every affected address, subindex, type, limit, unit, bit, trigger, default and timing; inspect the rendered table when extraction is ambiguous. For public code, record exact repository/commit/path and distinguish protocol implementation from a claim about this drive. Prefer applicable official Lichuan evidence; neither a generic CiA402 library nor a similar model resolves a Lichuan contradiction.

Record each claim as documented, inferred, contradicted, unknown or measured, with model/firmware applicability. Separate factory metadata, live readback and values intentionally chosen by an application. No invented registers, masks, delays, retry intervals, boot/save times or watchdog behavior. A missing documented timing becomes an explicit caller policy or qualification question where appropriate, never a fabricated device guarantee. Do not write EDS defaults during initialization or write a monitoring object because a translated procedure says to "set" it.

When reality disagrees, correct the reviewed ledger first with the old claim, cited evidence and reason; regenerate and fix affected implementation, tests, Doxygen, guides and instructions in the same checked change. Preserve original downloaded bytes and the contradictory source claim. Do not tune tests or timeouts merely to hide a failure. Hardware measurements require the prompt-29 fixture/authorization rules and retained raw traffic; a local observation does not prove all firmware variants. Keep only dependent capability blocked and finish independent work. Include the factual corrections and remaining uncertainty in the prompt report.

## Implement the bounded result

Use the active prompt's objective and owned ledger rows as its scope. Keep code, meaningful tests, Doxygen, affected guides/examples and CHANGELOG together. Follow the concrete RS names and selected CAN conventions. Prefer direct C++11 functions, fixed values and caller-owned contexts; no framework/core I/O, hidden time, heap, retry or speculative generic engine.

Keep one application receive owner and one selected CANopen service backend. Preserve unsolicited events, exact units, raw native errors, terminal-result retention and uncertainty. Preparation/validation publish atomically. A local token cannot correlate an indistinguishable late SDO reply. Queue admission/CAN TX, protocol acknowledgement and motion completion remain different facts. No startup/probe/recovery action silently enables, moves, clears faults, changes settings or replays uncertain work.

Common motion supports stepper and servo intent without forcing CANopen addressing/state, full-step geometry or fixed RPM widths into every profile. N5/EPOS4 and proprietary-frame contrasts remain small test fixtures, not advertised drivers. Preserve original sources/licenses and exclude reference material from core distribution.

Subagents are authorized under DELEGATION. Give disjoint files or read-only reviews and a complete bounded brief; choose only available models/efforts appropriate to complexity. Keep shared contracts and Git under the lead. Strong independent review is useful for arithmetic, state, deadlines, uncertainty and stop behavior. Solo execution remains valid when delegation is unavailable; the lead still reviews the whole result.

## Verify, finish and sync

Run the active prompt's focused acceptance checks and affected existing build/docs/CI gates. Test observable behavior, including errors and unchanged output where required. Do not postpone necessary tests to a later integration prompt. Later audits strengthen already-correct components. Hardware and fake/compile results are separate evidence.

Before marking **COMPLETE**, close every owned deliverable and required check. No TODO, success stub, unimplemented confirmed ledger row, failed required check or silently deferred acceptance item remains in that prompt. Later prompts own only their explicitly named later work. A newly discovered task too large for the current scope requires an explicit revised assignment and traceability; do not quietly move it to a catch-all final audit.

Missing firmware facts, tools, authorization or hardware can block particular work. Record **Blocked** or **Partial**, exact unfulfilled criteria and the next evidence needed; commit and sync verified chunks before moving on. Within the assigned range, continue the next ready independent package in plan order, then return to earlier blocked work when its evidence arrives. A prerequisite is usable when the specific artifact consumed exists and its checks passed, regardless of that prompt's state. Start when the consumed artifacts are usable and name them in the report. If an artifact is missing, the dependent feature is Blocked. Complete means the prompt's owned scope and checks closed. Record inherited gates in the package report; they do not change the state. Never mark unfinished owned work Complete to unlock another prompt; a usable artifact does not make its producer Complete, and an inherited gate still blocks its dependent feature. No guessed values, success stubs or silent scope reductions qualify.

Use the [version 2 dependencies](archive/v2/history.json) to trace existing work.
Keep missing evidence local to the function that consumes it. An isolated
measurement can precede a finished API. Never make the evidence harness
depend on the feature it is intended to qualify.

For a software stage, update [host progress](software_completion/PROGRESS.md)
and [its report section](software_completion/README.md#record-the-result).
For a driver package, update [driver progress](driver/PROGRESS.md). When closing
a package, write `docs/reports/Pn.md` with its exact ID, scope, sources, tests,
firmware, fixture, exclusions and verification. Link both report and bench
evidence in the progress row. Keep the existing coverage and backlog current.

The [scheduled P1 run](START_HERE.md#scheduled-codex-agentloop) used a private
handoff and commit request. Its host pass leaves the documented bench work open.

In AgentCore, follow the [runner instructions](START_HERE.md#agentcore-in-vs-code)
and [review results](START_HERE.md#review-results). Leave commits, pushes
and queue advancement to AgentCore. Never assume attendance or run live
bench procedures in an unattended queue.

In direct sessions, commit and sync each tested, coherent change and finish
the assigned work with a fresh upstream check. Follow the [root workflow](../../AGENTS.md#git-workflow)
for staging, concurrent changes and blocked synchronization.

When assigned one prompt, finish its handoff and stop. Continue through later prompts without routine confirmation only when the user assigned the whole sequence or a range.
