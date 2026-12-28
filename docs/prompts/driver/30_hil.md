# 30 Qualify the frozen CL86-C candidate

This is the only physical assignment. Apply the [queue](README.md),
[progress](PROGRESS.md) and [current bench rules](../COMMON.md#current-bench-rules).
Use one attended campaign with operator holds. Unattended sessions stop
after offline planning and record the missing admission. Never infer
attendance from a runner selection, prior capture or previous grant.

## Evidence

Run `python scripts/hil.py --plan` and `python scripts/hil.py --preflight`.
Both are offline. Require all host exits, [29](29_campaign_host.md)
rehearsal, independent [review](18_review.md) and [19](19_candidate.md)
candidate handoff. Verify the approved plan, exact revision, images,
procedures, fixture, witnesses and restoration targets against the handoff.
Use the attended command delivered and rehearsed by 29 only. Stop if it
is absent, changed or inadmissible. No build, coding, debugging changes
or improvised commands during qualification.

## Work

1. Use the reviewed procedure order and prerequisites across the following
   specifications. Reuse matching evidence. Take only the remaining admitted
   observations. The case numbers preserve history and do not imply execution
   order. Hold any dependent trial until its prerequisite has evidence.

   - [20 · P1](20_enable_stop.md) — enable, release and stops, including
     the outstanding physical work after the archived host handoff.
   - [21 · P2](21_motion.md) — direction, travel, speed and changes.
   - [22 · P3](22_configuration.md) — isolated routes and persistence.
   - [23 · P5](23_faults.md) — faults, reference and communication loss.
   - [24 · P4](24_sync.md) — mappings, SYNC and paired stopping.
   - [25 · P6](25_homing_io.md) — inputs, homing, limits and outputs.
   - [26 · P8](26_handoff.md) — installed consumer on both drives and
     interruption with independent evidence for the selected subset.
2. At every hold check attendance, allowed action, starting conditions,
   instrument readiness and cutoff. Capture the required independent and
   bus observations. Confirm restoration before leaving each fixture or
   changing state. Keep missing or ambiguous observations open. Stop on
   loss of control, failed cleanup or uncertain safety and follow the
   approved safe-stop procedure. Never replay an uncertain command.
3. Record defects and affected trial IDs. End live work before routing
   software gaps through [rework](README.md#rework), a fresh rehearsal,
   review and freeze. Require fresh admission for any later session.
   Do not create another implementation queue at the bench.

## Exit

Retain the campaign summary and raw evidence. Apply every original case
Exit and [evidence rule](README.md#running-one-package). Link each verdict,
restoration, exclusion and remaining measurement to its P report and
progress row. Review captures without repeating actions. A scoped P8
handoff leaves excluded cases open. Keep exact pushed-commit CI with the
lead under the [temporary policy](../START_HERE.md#agentcore-in-vs-code).
The campaign stays Partial or Blocked until all seven exits including
P8 and its CI requirement have evidence.
