# 29 Implement and rehearse the attended campaign runner

Use the [queue](README.md) and [progress](PROGRESS.md). Work offline,
including the entire rehearsal. No device discovery, port, reset, flash,
live traffic, operator instructions to move machinery or hardware access.

## Evidence

Check the [timing](17_timing.md), [drive](27_drive_host.md) and
[bus](28_bus_host.md) results on this revision. Read [30](30_hil.md),
the [case index](README.md#package-sources), every case's Work and Exit,
the [manifest](SEQUENCE.json) and [current bench rules](../COMMON.md#current-bench-rules).
Compare the existing bounded scenarios, admission, session, S2 console,
capture, paired-motion, SYNC and evidence tools against every trial.
Retain existing safety refusals. A prior attended session grants no access.

## Work

1. Extend [hil.py](../../../scripts/hil.py) with one explicit attended
   entry point covering all seven cases. Keep plan and preflight passive.
   Reuse the production owner, bench_session, bench_scenarios, s2_bench,
   s2_evidence, paired_motion and sync_watch where applicable. Finish all
   missing software, image support, fixture adapters, manual hold points,
   decoders, verdicts and recovery handling here. Document the exact CLI,
   dependency versions and connections. Register tests with verification.
2. Expand each trial into finite observations, refusal tests or justified
   retained results with precise acceptance rules and source references.
   Bind the plan to revision, image identities, drives, independent witnesses,
   prior state, budgets and restoration targets. Verify host completion,
   review, frozen inputs and fresh attendance before any live action.
   Keep image installation behind the existing controlled approval path.
   Enforce exclusive ownership, independent cutoff and case-specific
   approvals, including any wiring change, save or power cycle. Never
   treat an approved earlier action as permission for the next one.
3. Sequence dependencies at procedure level. Establish stop evidence before
   motion. Schedule P3 restart evidence before any dependent P1 result,
   restore routes before paired use and defer P8 until its chosen subset
   has evidence. Block unresolved cycles. Validate each starting state and
   final state. Inhibit affected trials after lost replies, stale evidence,
   interruption or failed restoration. Preserve uncertainty. No automatic
   retries, continuation from an old session or recovery writes.
4. Save a separate run record and per-trial raw frames, timestamps,
   independent observations, exclusions, verdicts and cleanup evidence.
   Produce a reviewable summary mapped to the original package reports.
   Never overwrite an earlier run. Isolate synthetic outputs from live
   evidence and disallow promoting them. A report cannot qualify itself.
5. Exercise the entire command through fakes and replay. Cover every
   trial, successful and blocked operation, absent or changed instruments,
   wrong candidate, absent authorization, disconnection, ambiguous effects,
   lost or truncated capture, interruption at each manual hold and failed
   cleanup. Assert no traffic before admission, no forbidden frames, no
   continuation after unsafe outcomes and no false passes.

## Exit

Record the complete offline rehearsal and negative checks under `## 29`
in [the audit](../../reports/residual_software_audit.md). Include the
tested CLI, trial-to-test map, plan and image inputs, evidence schema,
command transcript, restoration decisions, remaining physical observations
and handoff to [18](18_review.md). Run the queue checks, full verification
and all affected SDK and package gates. Update progress. A missing
implementation, test or executable trial path keeps this stage open.
A supported manual measurement must have a rehearsed hold and recording
path. Plan output alone cannot satisfy this exit.
