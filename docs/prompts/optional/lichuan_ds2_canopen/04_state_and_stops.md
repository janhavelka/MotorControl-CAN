# 04 — Mode select, enable, release and stops

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Runs after 03. DS-D17, DS-D21 and DS-D29 belong here; DS-D04 gates every state interpretation.
MULTIDRIVE rows 30, 31, 32 and 57 apply. Use strong independent review for the state, stop and uncertainty logic.

## Work

1. Source-state table (canopen_shared 02 "Operation admission", state transitions), delivered before any other item
   exposes a route. Rows are keyed by dialect, the fresh report (bits 0..2 pattern, the dialect's alarm bit, `6061`
   mode, freshness) and the requested intent (mode select, enable, each release action, `QUICK_STOP`, and the
   embedded enable of 06 and 06b in modes 3 and 4, reachable only from those operations and never a standalone route,
   item 3); each row gives the first permitted word, an already-satisfied result with no TX, or a refusal. Only the
   documented projections 000, 001, 011 and 111 (DS2C p12, IBL60 p13) can admit anything; any other pattern, a set
   alarm bit, an unknown mode and a stale or missing report refuse, except the every-state stop below. No CiA 402
   state is named or decoded. The table also defines the `released` and
   `enabled` predicates; 05, 06, 06b, 07 and 08 consume them and test no low bits of their own. Stop rows are also
   keyed by halt class (canopen_shared 02 "Operation admission", state transitions). `6040` cannot be read (item 10),
   so the class comes from the words actually sent (same bullet); that DS2's words otherwise never set bit 8 is not
   evidence. The history records every possibly sent `6040:00` word of the binding in the reservation, item 7's S3
   attempt included, apart from item 10's trigger predecessor. Clear: an acknowledged whole-word `6040:00` download
   with bit 8 clear under one continuous reservation and the current generations, and no later possibly sent word
   with bit 8 set; a later bit-8-clear word, uncertain or not, keeps it. Any possibly sent bit-8-set word (an
   unknown-class 0x010B or the S3 attempt, acknowledged or not) ends it, as do boot-up, NMT reset, an admitted NMT
   command, rebind, bus-off, owner invalidation and the end of the reservation; an acknowledged 0x010B never
   establishes it. Unknown: every other case (attachment without history, an already-enabled drive, first contact,
   after a bit-8-set word). The history rests on canopen_shared 02's ownership premise ("Operation admission"): while
   the application declares an exception for the interface naming an actor that may write `6040` or `6060`, the
   class is unknown and item 10's predecessor absent; declaring it ends both at once, and withdrawing it requalifies
   no word sent before the withdrawal. No observed foreign frame is needed, and silence proves no exclusivity. A
   clear row sends its reviewed word; an unknown row sends the same word with bit 8 set
   (0x010B for `QUICK_STOP`) and the result records the unknown halt state, because setting the CiA 402 halt bit
   cannot start motion. A stop is never refused merely because the halt state is unknown. Every-state stop (same
   bullet): once `DS-DEC-3` (item 7) is accepted, its reviewed word 0x010B is the `QUICK_STOP` row for a resolved
   route whose report is stale, missing, alarmed, an undocumented pattern or an unknown mode, or fresh and documented
   but with a predecessor key that item 6 refuses, sent without relying on the report and recording the drive and
   halt states as unknown; until then those cases refuse `QUICK_STOP` and only the application's declared
   independent stop remains (06 item 5). DS2 evidence gives bit 8 no other meaning: the controlword
   tables describe only bits 4 to 6 and the 0/6/7/15 example (DS2C p11-13; the same tables in MINI p13/p15, IBL60
   p12/p14 and ISL60 p15/p16), and `605D` "halt control" names only the drive's reaction to the controlword halt
   command, 0 normal stop or 1 quick stop (DS2C p27, MINI p29, IBL60 p28, IBL80 p28, ISL60 p31, ISL80 p30; DS2EDS
   default 1, DS-D17).
2. Mode select. `prepareModeSelect` writes `6060:00` (I8 in the manual, U8 in DS2EDS; identical bytes for 1, 3, 4, 6;
   DS-D08) and completes only on a fresh `6061` equal to the request, read once; a mismatch ends with its evidence.
   Accept 1, 3, 4 and 6 (DS2C p10, p27); refuse 0, negative and undocumented values before TX. Refuse unless the
   table classifies the fresh report as released: a mode change with retained targets may start motion (DS2C
   p12-13), and DS2 documents no mode-change timing (CP-D24 shows vendors differ).
3. Enable. `prepareEnable` writes whole words 0x0006, 0x0007, 0x000F, each after the previous SDO confirmation, with a
   caller-supplied host spacing; the manual's "about 10 ms" (DS2C p11-13) is an example, not a minimum. The table row
   chooses the first word; a fresh 111 in mode 1 or 6 returns already enabled with no TX, never a shutdown first.
   That result carries no trigger predecessor (item 10).
   Each word's documented bits 0..2 (001, 011, 111; DS2C p12, IBL60 p13) are checked on one fresh state read and
   recorded; the next word is admitted only after the previous word's acknowledgement and a report showing that
   word's projection with the alarm bit clear and `6061` unchanged. An acknowledged word whose report is missing,
   stale, alarmed or another pattern, and an uncertain word, end the operation with their evidence and no further
   word, never a repeat. Admission: fresh `6061` is 1 or 6. In modes 3 and 4 enabling starts motion, so it belongs to
   06 and 06b and is refused here. Their embedded-enable rows (item 1) use the same first-word choice and per-word
   rule, the final 0x000F being the start, so an unexpected intermediate report never yields it.
   Bit 4 stays 0 in all three words, so no position or homing trigger is issued. Whether the factory `P02-00`
   default (1 in DS2C p15 and MINI p17, 9 in IBL60 p16; DS-D29) accepts bus control is unknown: an enable that does
   not reach 111 ends with its evidence, without retry, and 12a asks the question.
4. Release. Name two explicit native actions from the documented example (DS2C p12): shutdown 0x0006 (bits 001) and
   disable voltage 0x0000 (bits 000). Choose the default by a recorded `DS-DEC-4` with its reason. Neither is a stop.
   Torque removal, coast and brake timing are not documented (DS-D26; `P02-09`/`P02-10` delays are drive-internal,
   DS2C p16), so release requires a fresh stationary report or an explicit caller acceptance, and its result never
   claims standstill or brake engagement. Follow [prompt 57](../../archive/v2/57_regular_drive_operations.md)'s release-table shape
   with DS2's own rows; do not copy Lichuan C words or reports.
5. Stops. A profile-local `StopKind` with one supported value: `QUICK_STOP` = 0x000B, documented as "emergency stop"
   15 to 11 in the position-mode table (DS2C p11). Its reaction is undocumented: `605A` is absent, `6085` exists (U32,
   pul/s², default 10000; DS2C p28) without a stated link, and the state after the stop is unknown. Use in modes 3, 4
   and 6 is a project decision (`DS-DEC-2`) with its reason, scoped to DS2. Halt (controlword bit 8 with `605D` 0
   normal or 1 quick stop; DS2C p27, DS2EDS default 1; DS-D17) stays UNSUPPORTED as an operation: the controlword
   tables do not describe bit 8; item 1's unknown-halt stop word sets it only under the shared rule, which is not a
   halt operation. A zero velocity target is not a stop (06).
6. Stop predecessors and completion. The only documented arrow starts at 15 in position mode (DS2C p11; the same table
   in MINI p13, IBL60 p12 and ISL60 p15). `DS-DEC-2` disposes of every predecessor key of item 10's history in modes
   1, 3, 4 and 6: an acknowledged 15, 31, 95 or 0x001F; an acknowledged 0x0006 or 0x0007 after which an enable or
   embedded enable ended (item 3); each uncertain word; and no trustworthy history (attachment, first contact, after
   boot-up, an NMT command or rebind, item 1's declared external writer) with a fresh documented report. Each key
   gets either a row for word 0x000B with its basis (DS2C p11 for 15 in mode 1, project decision otherwise) and the
   reaction as undocumented, or an explicit refusal with its reason. Each row gives its word for both halt classes of
   item 1 (0x000B when clear, 0x010B when unknown; a key without trustworthy history is always unknown). A refused key
   is covered only by item 1's every-state stop once `DS-DEC-3` is accepted, otherwise only by the application's
   declared independent stop. 06, 06b and 07 refuse a run whose mode lacks a row or one of those covers for a key the
   run may leave (canopen_shared 02 "Operation admission", timed runs). DEC-8 does not transfer. A stop
   ends `ACKNOWLEDGED` or `UNKNOWN`; `OBSERVED` needs a fresh post-stop report the stage names per dialect (DS2C bit
   10 "speed zero"; the IBL60 dialect has no zero-speed bit, so fresh zero `606C` samples are a fixture hypothesis).
   Never enable to prepare a stop. Urgent admission uses `admitUrgent`; an in-flight request settles first.
7. Seam S3 opt-in, claimed in the canopen_shared table before the shared edit. Its default deny landed with S2 (02b),
   so until this item every DS2 binding gets `INVALID` from `admitBestEffortStop`. The best-effort stop on an
   unresolved route is opt-in per binding with a reviewed exact shape (object, size, data, ledger review ID;
   canopen_shared 02). DS2 opts in a `6040:00` quick-stop shape (15 to 11, DS2C p11) only when `DS-DEC-3` records the
   review the S3 bullet requires: the word's reaction from every state a DS2 drive may be in after an uncertain write
   (modes 1, 3, 4 and 6 after any word of item 10's history, an uncertain mode select included) and how it treats bit
   8. The review decides the shape by item 1's rule: `admitBestEffortStop` checks the shape, binding and channel
   generation, not the history, so the attempt cannot know the halt class and the shape is the unknown-class word
   `6040:00=010B` (bit 8 set, which cannot start motion), its result recording the unknown halt state. No DS2 source
   documents the word's reactions, so the review rests on the principles pack's reading that a Quick stop command
   names no enabling transition (CP-D10) and says so; unless the lead or owner accepts it, DS2 keeps the default deny
   and item 1's every-state stop stays unavailable.
   A fake server accepting the word is no evidence. Once opted in, the attempt is eligible only on an unresolved route
   of the exact current binding and channel generation and follows S3's unchanged rules (at most one transmission,
   never success, never a qualified reply, `needsStop` kept); Lichuan C keeps DEC-2. No shape, another family's shape
   and a stale binding or channel generation still return `INVALID` with no TX and no fallback word. If another
   family's stop stage extended S3 first, add DS2's row and tests.
8. Fault clear and position set. `prepareClearAlarm` returns UNSUPPORTED with a CAPABILITY detail before TX: no
   controlword fault reset is documented; `P0D-01` and DI FunIN.2 (edge-triggered; some faults need servo-on off
   first) are unreachable or physical (DS2C p9, p23; DS-D21). `prepareSetDevicePosition` is UNSUPPORTED: DS2 has no
   object, and the "clear position" section is a broken reference (DS2C p3; DS-D20). Homing method 35 is 07's.
9. Seam S8. Compare DS2 and Lichuan C enable and bits-0..2 code. Extract a shared CiA 402 helper only for identical
   evidenced semantics (whole-word constants, the bits 0..2 projection); everything else stays profile-local.
10. Controlword history and the trigger predecessor. `6040` is never read: it is WO in DS2EDS l.1199, IBLEDS l.1073
   and ISLEDS l.1073 (RW in DS2C p27; DS-D08), and a 111 report does not show bit 4. The bit-4 rising edge (DS2C p11,
   p13; IBL60 p12, p14) therefore starts from host history, as in Lichuan C (`profiles/lichuan_c/Position.h`
   `control`, `Actions.h` file comment): the caller supplies the actual latest acknowledged `6040:00` download under
   one continuous owner reservation and the current binding, node, session and configuration generations, followed
   by a fresh report that the `enabled` predicate accepts in the trigger's mode. 05 and 07 admit a trigger only when
   that word is exactly 0x000F with no later `6040` or `6060` write. Only three transitions establish it: this
   stage's enable sequence ending in an acknowledged 0x000F, 05's `DS-DEC-5` rearm inside its move and 07's explicit
   homing interrupt. A trigger, a stop (`QUICK_STOP` or a best-effort word), an uncertain or aborted `6040` write, an
   admitted NMT command, boot-up, rebind, bus-off, owner invalidation and item 1's declared external writer leave
   none, and "already enabled" creates
   none: attaching to an enabled drive needs an explicit release and enable first. A move or homing never writes
   0x000F to make one; without one it refuses before TX and says why.

## Deliver

`Actions.h`/`Actions.cpp` with `ActionContext`, the source-state table and its `released`/`enabled` predicates, the
controlword history and trigger-predecessor check, mode select, enable, the two release actions, `QUICK_STOP`, the
best-effort stop row and explicit UNSUPPORTED preparations; `test/lichuan_ds2_actions_test.cpp`,
`test/lichuan_ds2_stop_test.cpp`; owner-backed console routes `ds2 mode`, `ds2 enable`, `ds2 release`, `ds2 stop`;
`DS-DEC-2`, `DS-DEC-3` and `DS-DEC-4` records in the ledger; `docs/stop_actions.md` and `docs/drive_actions.md`
DS2 sections; coverage, operation map, Doxygen, CHANGELOG and the seam table.

## Acceptance

Tests assert the first emitted frame, or none, for every row of the source-state table and both dialects, including an
already enabled drive (no TX), undocumented patterns, a set alarm bit and a stale report, and the embedded-enable rows
of modes 3 and 4 through a test caller (no standalone route): after each acknowledged intermediate word a missing,
stale, alarmed or unexpected report and an uncertain word give no further word. They also cover mode select
refused unless released, mode mismatch in `6061`, enable refused in modes 3 and 4, each enable word lost or aborted,
an enable that never shows 111, release refused without stationary evidence, stop while queued, in flight and waiting,
a stop on an unresolved route that never succeeds, both dialects' completion evidence, a completion bit already high,
UNSUPPORTED fault clear and halt with no TX, and no replay after a lost reply. The trigger predecessor exists after an
acknowledged enable and is absent, with exact owner traffic, after an already-enabled attachment, a trigger, a stop,
an uncertain or aborted word, an NMT command, boot-up and rebind. Halt-class cases through the real owner:
`QUICK_STOP` sends 0x000B after an acknowledged bit-8-clear word of the current reservation, also after a later
uncertain bit-8-clear word, and, where item 6 admits a row or after `DS-DEC-3`'s acceptance, 0x010B with the unknown
halt state recorded on an attachment without trustworthy history (an already-enabled drive, first contact, after
boot-up, an NMT command and rebind); two successive stops from such an attachment both send 0x010B, and after a prior
clear word a possibly sent S3 0x010B or an acknowledged or uncertain 0x010B makes the next stop send 0x010B; no stop
is refused for an unknown halt state. A stale, missing or alarmed report refuses `QUICK_STOP` with no TX before
`DS-DEC-3`'s acceptance and sends 0x010B with the state recorded unknown after it. Item 6's keys, before and after
that acceptance: after an acknowledged 0x0006 and after an acknowledged 0x0007 whose next report failed (modes 3 and 4
through the test caller), and on a fresh documented report without trustworthy history, `QUICK_STOP` emits exactly
the recorded disposition's word, and a refused key sends nothing before the acceptance and 0x010B with the states
recorded unknown after it. A declared external writer of `6040` or `6060`, with no foreign frame on the bus: declared
after an acknowledged bit-8-clear 0x000F, the next stop sends 0x010B with the unknown halt state and the trigger
predecessor is absent (no TX from 05 or 07); after its withdrawal, words sent before it restore neither, and only
words acknowledged after it count (the predecessor again only through item 10's transitions). The
best-effort stop returns `INVALID` with no TX before `DS-DEC-3`'s opt-in and sends one 0x010B word after it; a fake
server accepting either word clears no gate. Lichuan C stop shapes and tests are unchanged. Quick and full verification and required CI on the exact final pushed commit pass.
Hardware NOT TESTED. Commit, push and hand off before any motion stage exposes a route.
