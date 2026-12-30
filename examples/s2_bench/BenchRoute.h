/** @file BenchRoute.h
 * @brief Named finite bench routes for attended trials, through the sole owner and AxisSession.
 * SPDX-License-Identifier: MIT
 *
 * Application only: no SDK headers, heap, clock, retry or recovery. One cooperative caller services
 * the firmware first, then this object, on the owner task. Every frame goes through an AxisSession
 * opened with ProbeApp::openAxis on the ordinary owner: typed reads with their own read effect,
 * one-use experiment grants for every unqualified upload, and the session's own enable and stop.
 * There is no raw sender, no object selector and no command language: each route is a fixed table.
 *
 * Routes, one at a time, each with a new trial identity that rises for the life of this object:
 * - READ_ACTIONS, packet 15 P1. STATE(1001, 603F, 2100..2102, 6041, 6061, 6064, 606C),
 *   MOTION_PARAMETERS(6081, 6083, 6084), granted single uploads 1017, 607A, 60FF, then the
 *   accepted image (2100..2102, 6041, 6061, 6064, 606C) again. No writes.
 * - READ_IO, packet 13 P1. Image, IO_INPUT_CONFIGURATION(2400:00..08), IO_OUTPUT_CONFIGURATION
 *   (2400:0C..0F), IO_INPUT_FILTERS(2401..2407), IO_OUTPUT_COMMAND(60FE:00..02), image. 2400:0B is
 *   never read. No writes. 60FE:00 is read in two bytes (CountWidths::MEASURED_U16), as both
 *   specimens answered it; every other group keeps its declared widths.
 * - READ_TUNING, packet 14 T0. Image, the four tuning groups 2502..2520, image. No writes.
 * - READ_HISTORY, packet 4 and packet 22 step 2. STATE(1001, 603F, 2100..2102, 6041, 6061, 6064, 606C),
 *   STATE(ERROR_HISTORY) alone: 1003:00, then only the entries its count names, at most four, then
 *   STATE(ERRORS) again, so 1001 and 603F are on record before and after the first 1003 read. Every
 *   1003 upload is unqualified and takes its own one-use grant. No writes; the values are kept raw
 *   and never interpreted. Last in RouteKind, so earlier route numbers and records are unchanged.
 * - MODE_ONE, packet 15 P2. The READ_ACTIONS reads, a second fresh full read, a prerequisite check, then
 *   AxisSession::requestModeSelect for mode 1 (prepareModeSelect, prompt 57) on that second read: one
 *   6060:00=1 and the library's MONITORS, STATUS and FEEDBACK cycles every interval until 6061 reads 1, at
 *   most the stated number of cycles (the route then withdraws it locally) within modeSelectSpanMs: the
 *   write and one cycle at the full route budgets, then the stated intervals. The route ends at the select's
 *   terminal, TRIAL_MODE holding it; any end but its observed 6061 is failure ACTION, why=mode. Never
 *   enables. Two starts, chosen by the first read's mode. Mode 0, the power-up baseline: the check as packet
 *   15 P2 states it, on both reads; the library then admits only its measured power-up report (6041 8037,
 *   2100 0001). Mode 3, the released standstill a stop left with the drive kept powered (2026-11-10): both
 *   reads must report 2100 bit 4 released, alarm clear, 6041 bits 0..6 the release pattern 0x50, mode 3,
 *   606C 0, 1001 and 603F 0 and the same 6064, with 2100 running admitted latched. No per-boot history is
 *   required since prompt 57: the library's fresh not-enabled check replaces the earlier rule that refused
 *   this route after any controlword or write of this boot. The latest controlword recorded at admission
 *   must still be the latest at the request, as for RELEASED_QUICK. No 6040 in either. The line is
 *   unchanged.
 * - ENABLE, packet 15 P3. The identity read (prompt 57: product fields that differ refuse, firmware fields
 *   only flag), a fresh ERRORS/MONITORS/STATUS/FEEDBACK read, then AxisSession::requestEnable.
 *   Start 1 is the regular measured power-up enable (EnableGate::MEASURED, EnableStart::POWER_UP, fix round
 *   c of prompt 57) on the fresh measured power-up report alone: the line's trial, shaft, start record and
 *   reviewed 6041, 607A and 60FF are recorded but not consulted, so no typed shaft observation is needed; the
 *   route's own policy still refuses it after a motion write of this boot by the session.
 *   Start 2 is the regular measured enable (EnableGate::MEASURED, EnableStart::RELEASED, prompt 57) on the
 *   fresh released report alone: no recorded stop, trial log or per-boot history, and the line's trial,
 *   shaft 1 (FREE, read from the released start report at the user's instruction of 2026-11-10, never
 *   felt) and reviewed values are recorded but not consulted; 607A and 60FF are read and kept. The released
 *   report may be 6041 bits 0..6 0x50 or 0x31 (8031/0011, as word 6 leaves it). The library admits the running latch a moving quick stop
 *   leaves, which must clear by word 7, holds word 15 until word 7's report reads still, and fails on a
 *   6064 or 606C change after word 15. When a start 2 enable fails by itself once its word 15 may have
 *   reached the drive (TRIAL_ENABLE_STEP word=15 history=1 possible=1), the route asks the session for
 *   one QUICK_STOP at once: deadline and best-effort deadline 1500 ms, cycles every 500 ms (record
 *   2108's planned stop budget), cut to the cutoff; TRIAL_STOP and TRIAL_BEST_EFFORT show it. After an
 *   acknowledged 000F it passes the enable's last cycle, so the session sequences 000B on a report with
 *   low bits 111, takes the DEC-2 000B on a running one and refuses on an idle one outside the stop's
 *   states; without that acknowledgement it passes no report, and the session takes the DEC-2 000B.
 *   Every start 2 plan reserves that stop's terminals and time. The stop is a reaction, not a planned
 *   trial, so it adds no motion weight. A failure before word 15 (the latch still reported at word 7)
 *   sends nothing more: the drive is then switched on.
 * - STOP, packet 15 P4 and packet 16. A fresh MONITORS/STATUS read, then AxisSession::requestStop
 *   with the host's kind and policy. The path taken and every context it wrote are reported.
 * - POSITION, packet 19. An application-local isolated experiment, not a move engine: a fresh read,
 *   a prerequisite check against the host's reviewed start position and the session's acknowledged
 *   000F, the earlier 6081/6083/6084/607A for the record, then 607A, 6081, 6083, 6084 and one
 *   6040=001F trigger as host-reviewed native values, each after the previous acknowledgement, then
 *   fresh cycles and an optional named stop. MotionPreview stays an offline review artifact.
 * - REARM, packet 19. The post-terminal 000F as its own visible step, project policy until the mode 1
 *   falling-edge behavior is measured. The host names the predecessor it expects, and the route is
 *   admitted only while the session's latest controlword is exactly that acknowledged word on that
 *   node: 1 the 001F trigger of a finished POSITION record, 2 the 010F of that record's planned HALT
 *   (does clearing a halt resume the halted target?), 3 the 005F trigger of a finished RELATIVE
 *   record. A fresh full read and a check, then exactly one 6040=000F through the session, each like
 *   POSITION's own writes, then the stated number of fresh cycles, recorded and never judged as the
 *   success of anything physical.
 * - MOVE, packet 20 and packet 22 step 4. A fresh identity read and full read, a check like
 *   POSITION's against the host's reviewed start position, then AxisSession::requestMove with
 *   MoveEvidence (record, acceptance and completion signals, rule and firmware identity) taken from
 *   the host's line, never defaulted here. The session runs the move to its own terminal, its rearm
 *   included; an optional named stop after a stated number of move cycles goes through STOP's path
 *   with the move's last complete cycle. With a relative base on the line (1 ACTUAL, 2 COMMANDED,
 *   the host's packet 21 measurement) the target is a displacement: a second fresh full read must
 *   pass the same check, and AxisSession::requestMoveRelative gets that basis and an idle,
 *   stationary witness from the second read (ACTUAL: its 6064; COMMANDED: the host's reviewed base).
 * - RELEASED_QUICK, packet 16 step 3. Two fresh full reads that must both show 2100 bit 4 released,
 *   alarm clear, 6041 low bits 000, mode 1, 606C 0, 1001 and 603F 0, and the same 6064 whenever either
 *   shows 2100 bit 2, which can stay latched after a 000B in motion. Then one 6040=000B through
 *   AxisSession::admitPrepared under its own grant, then the stated number of fresh cycles, recorded
 *   and never judged. An application-local experiment, not a stop: requestStop refuses a released
 *   drive by design. The session's latest controlword is recorded, not required.
 * - WORD67, packet 15. RELEASED_QUICK's reads and check, then one 6040=0006 and 1..4 fresh cycles;
 *   only when the last of them shows mode 1 and 6041 low bits 001 one 6040=0007, then 1..16 fresh
 *   cycles. No other word: the drive is left switched on, with 0007 as the latest word.
 * - RELATIVE, packet 21. POSITION with the signed nonzero displacement in 607A and the 005F trigger,
 *   measuring what the drive adds the displacement to. TRIAL_BASE shows the 607A read before the
 *   writes and this object's own record of the last acknowledged 607A on that node.
 * - MOVE with an observer node, packet 22 step 6. The other node must first read stationary (running
 *   and alarm clear, 606C 0, released or not as found); while the move or its planned stop runs, its
 *   image is read at the move's interval through its own route, session and read context, never node
 *   A's, and it gets no write. Its cycles are recorded, never judged; an EMCY from it ends only the
 *   observing. Terminals carry their node, and TX traffic its channel.
 * - SETTINGS_2202 and IO_DI3, packets 12 T1/T2 and 13 P2/P3. The prior group read, a clean STATUS and
 *   MONITORS read, then one candidate through prepareSoftLimitSettings or prepareIoSettings on the
 *   session's reservation, its write through admitPrepared and the library's readback. IO_DI3 changes
 *   exactly one thing, DI3's function between 0 and 7 or its polarity bit, from the prior state its case
 *   names, and then reads 2101 and 60FD once. The write's pre-transmit notice advances the configuration
 *   epoch; the owner's reservation follows before the readback, and the session, which has no epoch
 *   change of its own for this, is closed and opened again on the new binding. Settings routes are not
 *   motion: they are attended, counted per route and node, and capped only by RouteCaps::settingsPerCase.
 *   SETTINGS_2202 reads 607D:00 in two bytes (CountWidths::MEASURED_U16) in its prior read and its
 *   readback, as both specimens answered it.
 * - COUNTER_ZERO and CLEAR_ALARM. A fresh read of what AxisSession::requestCounterZero or
 *   requestClearAlarm judges, CLEAR_ALARM refused unless it reports the alarm, then the session's
 *   request; the session admits every write and read itself. Motion class. CLEAR_ALARM's read also
 *   takes FEEDBACK, so that the library can admit mode 3's latched release (2100 running beside
 *   released, 606C zero); the route itself checks only the alarm and leaves mode and running to it.
 *   From protocol 10 the CLEAR_ALARM line names its method, 2301 or 6040 bit 7, which the session
 *   passes to prepareClearAlarm; the reads, the check and the library's admission are the same for both.
 * - MODE_THREE, prompt 35's released mode change. Two fresh full reads that must both report the
 *   drive released and stationary (2100 bit 4 set, alarm clear, running clear or only the latch a moving
 *   000B leaves, 6041 low bits 000 or 001,
 *   mode 0 or 1, 606C 0, 1001 and 603F 0, the same 6064), then AxisSession::requestModeSelect for mode 3 on
 *   the second read: one 6060:00=3 and the library's cycles until 6061 reads 3, bounded and ended as for
 *   MODE_ONE. A drive that reports enabled is refused, by the check and by the library: no source documents
 *   changing 6060 while enabled (Q11). The session's latest word recorded at admission must be unchanged at
 *   the request, as for RELEASED_QUICK. Never enables. Motion class.
 * - VELOCITY, prompt 35. A fresh identity read and full read, a check that the drive reports released
 *   and stationary in mode 3, then AxisSession::requestVelocity under VelocityGate::ATTENDED_EXPERIMENT:
 *   the run measures its mode 3 start and stop and claims neither, so startQualified and stopQualified
 *   stay false and no line field can set them. The rest of VelocityEvidence comes only from the host's
 *   line (record, status layout, stop kind, raw identity), never defaulted here. The line's own rpm is
 *   the forward maximum, at most VELOCITY_EXPERIMENT_MAXIMUM_RPM, and the duration at most
 *   VELOCITY_EXPERIMENT_MAXIMUM_DURATION_US, both checked by the library; a reverse qualification and a
 *   mode change are never claimed, so the drive must already read mode 3 (MODE_THREE). The field after
 *   the identity is the prompt 59 range probe: with 1 the route sets VelocityEvidence::rangeProbe, the rate may reach
 *   VELOCITY_RANGE_PROBE_MAXIMUM_RPM (6000, twice the documented 3000; project policy, not a drive
 *   limit) and both ramps must be at least VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS, which routePlanValid
 *   checks as the library does; with 0 the rate stays 1..3000 on the line and the library's 60 rpm
 *   experiment cap applies. A probe run claims and qualifies nothing either, and every running cycle
 *   carries the library's over-speed stop (VELOCITY_OVERSPEED_MARGIN_RPM). From protocol 12 a reverse
 *   field follows: with 1 the route sets VelocityEvidence::reverseProbe (prompt 59 item 4), requests the
 *   negated rpm, which the library writes as its two's complement I32, and states the line's rpm as the
 *   reverse range too (maximumReverseRpm); the library's cap applies to the magnitude, and from the enable
 *   report on a 606C against the command by more than VELOCITY_REVERSE_PROBE_SIGN_MARGIN_RPM ends the run
 *   with its stop requested. reverseQualified stays false: no record measured a negative 60FF (Q03 open),
 *   and a reverse probe qualifies nothing. The session writes 60FF, 6083,
 *   6084, then 6, 7, 15, runs its cycles and asks for its own stop at the preparation-anchored due time.
 *   From protocol 21 the line's last field is that stop's interval (backlog S19), stopIntervalMs: the
 *   route sets VelocityOptions::stopPollIntervalUs from it, so the stop at or after due reads every
 *   stopIntervalMs while the run reads every intervalMs; 0 keeps the run's interval, and an earlier stop
 *   (the run failed before due) always keeps it. A nonzero value is 10..10000 ms. A QUICK_STOP's time
 *   after due must exceed the stop interval, and the library refuses a deadline whose time after due cannot
 *   hold its stop word, two seven-field cycles at the full service budgets and the interval between them.
 *   Every run sets the library's final-enable report window (backlog S17) to the experiment's chosen
 *   budget, ROUTE_VELOCITY_WINDOW_MS with cycles ROUTE_VELOCITY_SPACING_MS apart: while word 7's report
 *   still shows after word 15, another seven-field cycle follows, up to ROUTE_VELOCITY_WINDOW_CYCLES
 *   more, and the record keeps the first and last such cycle and the one that reported the enable
 *   (TRIAL_VELOCITY_WINDOW, TRIAL_VELOCITY_SAMPLE which=2..4) beside every cycle's RESULT lines. The
 *   window's cycles count in the plan's terminal bound, and the library adds the window to the setup
 *   time the duration must cover, so with the route budgets the duration must be at least 11470 ms.
 *   When the run ends still needing a stop with none of its own sent (velocityNeedsStop() with stop
 *   execution NOT_TRANSMITTED, as when no stop can be composed after word 15's reply was lost; backlog
 *   S16), the route sends one fallback QUICK_STOP through requestStop, best-effort 000B allowed, within
 *   the plan's stop span after the duration and the cutoff, before the record ends; a run withdrawn for
 *   a drive fault gets none. The session's VelocityContext keeps the experiment gate: a successful run
 *   qualifies nothing. Motion class; its own stop counts against STOP as well, and the fallback, which
 *   replaces a stop that never left, counts nothing more.
 * - HOME, prompt 36. A fresh identity read, IO_INPUT_CONFIGURATION (2400:00..08), a full read (2101
 *   with it) and DRIVER (2200, 2201), each as AxisSession::requestHome consumes it, then requestHome
 *   with a CLOSED HomeEvidence: no homing record exists for this fixture, so no line field can open the
 *   gate. The request is refused before any write, which is the route's whole result. Attended, with
 *   the settings routes' caps and no motion weight, because nothing can be written.
 * - POSITION_CHANGE, prompt 52. POSITION's checked forward absolute start and initial writes, then
 *   one explicitly selected experiment after a named complete running cycle. The current raw 606C must
 *   be positive; a running monitor latch alone is insufficient. Every change offer and TX preflight
 *   checks the same current binding and a complete seven-field image younger than seven service
 *   budgets. Bare speed/ramp/target writes, the 000F falling edge, same-endpoint speed with 003F,
 *   immediate absolute retarget with 003F and buffered absolute retarget with 001F are separate cases.
 *   Cases 9 and 10 (gate Q22 case 2) follow case 5's sequence with 6083 or 6084 in place of 6081: the
 *   000F falling edge and its cycle, the changed ramp time, the move's own 607A again and 003F. They ask
 *   whether the drive's new set-point plans the running move with the changed ramp, which a bare 6083 or
 *   6084 write (cases 2 and 3) did not change on the bench. No case writes the original 6081, 6083 or
 *   6084 back (POSITION does not either); the next route's MOTION_PARAMETERS read shows what the drive holds.
 *   The falling edge has its own observation cycle before any new set-point. At most one replacement
 *   is outstanding, never relative or a reversal. Native command/feedback comparisons are restricted
 *   to this explicitly reviewed fixture experiment; they establish no general scale relation.
 *   The stop due time starts at route admission, including setup, and never moves. A failure or the
 *   finite sample cap can request the stop earlier. Every transfer budget must fit before stop due.
 *   All cases reserve a nonzero explicit quick-stop fallback. Bare parameter writes use the session's
 *   explicit experiment ticket: an exact ACK preserves its prior 001F evidence, so a fresh checked
 *   stop remains available. Unknown/aborted work preserves no controlword and takes the fallback. A
 *   planned HALT that cannot be composed takes that same bounded QUICK_STOP fallback, preserving the
 *   first failure and uncertainty. No stop extends its original admission-anchored end deadline.
 * - VELOCITY_CHANGE, prompt 52. VELOCITY's native finite run with one explicit positive replacement
 *   rate, both rates at most 60 rpm, and a change time measured from native preparation. One request
 *   at a clean complete RUNNING-cycle boundary calls AxisSession::requestVelocityChange with explicit
 *   ATTENDED_EXPERIMENT evidence. The original stop and final deadline are unchanged. Admission reserves
 *   the change's one transfer and one immediate observation cycle; failed work is never replayed.
 * - MODE_PROBE, prompt 52. Two fresh full reads must both show released, non-enabled standstill,
 *   no fault and the same position/mode. Source mode 0, 1, 2, 3, 4, 7, 8, 9 or 10 is allowed; a running
 *   monitor latch is admitted only beside those stationary reads. The line names exactly one candidate
 *   2, 4, 7, 8, 9 or 10, or 1/3 for explicit restoration. One 6060 U8 write uses the ordinary session
 *   and one-use grant, then the named observation cycles retain raw 6061/status/monitor/position/velocity.
 *   An ignored value is evidence, not failure. Any motion, enabling or loss of release ends observations.
 *   No controlword, retry, implicit restoration or motion capability qualification. Attended, with the
 *   settings cap separately per candidate and node; no motion weight.
 * - VELOCITY_TARGET, ledger gate Q03: how the drive takes a 60FF value (EDS and EN86/ZH86 p17 I32
 *   against p13's U32 0..3000 rpm). Two fresh full reads that must both report the released mode 3
 *   standstill a velocity run starts from: 2100 bit 4 set, alarm clear, 6041 low bits 000, mode 3, 606C
 *   0, 1001 and 603F 0, the same 6064, with 2100 running admitted latched as the velocity admission
 *   admits it. Then one 60FF download of the line's signed value through AxisSession::admitPrepared
 *   under its own grant, `23 FF 60 00` and its four bytes in two's complement. Only once it is
 *   acknowledged, one granted 60FF upload kept raw, then one more fresh full read that must report the
 *   same standstill at the same 6064. An abort or a lost reply ends the route at that terminal with its
 *   abort code kept, and nothing more is sent. Never 6040, 6060 or another object, never an enable, no
 *   retry. The write is this session's own, so the enable refuses after it in this boot, and a session
 *   that may still have work running (velocity, home or move fence, fault block) refuses it first.
 *   Attended, with the settings routes' caps and no motion weight: the drive is released throughout.
 * - SUBDIVISION, prompt 59 Part 3: one volatile 2201 write through prepareSubdivisionSettings, built and
 *   driven like SETTINGS_2202. A fresh DRIVER read (2200, 2201) as the prior, a clean STATUS and MONITORS
 *   read, the library's candidate on the session's reservation, its one 2201 download and its DRIVER
 *   readback, then one more fresh DRIVER read at the configuration epoch the write's notice reached. The
 *   library refuses unless 2100 reports the drive released, a value outside SUBDIVISION_MINIMUM..
 *   SUBDIVISION_MAXIMUM (400..51200) or an unclean state; 2200 is read back and never written. The value
 *   on the line equal to the prior 2201 succeeds unchanged with nothing sent. No 6040, no enable, no save:
 *   a power cycle may restore the stored value, and when the drive applies it is unmeasured (Q04). The
 *   epoch advance makes targets and positions prepared at the old scale stale, and the session is closed
 *   and opened again on the new binding as for SETTINGS_2202. Settings class: attended, the settings
 *   routes' caps, no motion weight.
 * - LOOP, protocol 13 (backlog S21): one volatile 2500 loop selector write through prepareControlSettings,
 *   built and driven like SUBDIVISION. A fresh CONTROL read (2500, 2501) as the prior, a clean STATUS and
 *   MONITORS read, the library's candidate on the session's reservation (model CL86_C), its one 2500
 *   download and its CONTROL readback (2500 and the unchanged 2501), then one more fresh CONTROL read at the
 *   configuration epoch the write's notice reached. The library admits 0 (noneffective), 1 (open loop) and
 *   2 (closed loop, refused while 2501 reads 0) and refuses running, an alarm, an undocumented 2100 bit or
 *   an unclean state; 2501 is read back and never written. The route adds one bench rule the library does
 *   not have (it leaves 2100 bit 4 undecided): 2100 must report released, so the write never lands on a
 *   drive that may hold torque; otherwise it ends PREREQUISITE "released" before the library is called. The
 *   value equal to the prior 2500 succeeds unchanged with nothing sent. No 6040, no enable, no save: a power
 *   cycle may restore the stored selector, and an acknowledged or read-back selector is register acceptance
 *   only, not a measured loop change. Settings class: attended, the settings routes' caps, no motion weight.
 * - RELEASE, prompt 57: the release trials. A fresh CONTROL read (2500, 2501) for the table's row 2, a
 *   fresh full read, then AxisSession::requestRelease: prepareRelease's measured table chooses the one 6040
 *   word (0x0006, 0x0000 or 0x0080), or nothing for an already released report, and refuses every other
 *   report before TX with its reason. The line's experiment flag and word (0x0000 or 0x0006) set
 *   ReleaseExperiment, which the library admits only for an unmeasured report or another word than the
 *   row's, never over an alarm, running or a released report; the result is then marked EXPERIMENT. Then
 *   the library's own cycles, at most the stated number, until the row's released report. Never a stop,
 *   never a standstill claim, never resent. Attended, the settings caps, no motion weight.
 * - SAVE, prompt 57: one explicit save parameters, prepareSave and its one 2300=2 download. A fresh identity
 *   read (1009/100A one byte), a STATUS and MONITORS read and a MOTION_PARAMETERS read (6081, 6083, 6084) as
 *   the save's prerequisites, kept in SaveWork, then a 2300 read (DriverGroup::PERSISTENCE, its own one-use
 *   grant; prompt 61), then the library's save on the session's reservation with no review guard set (the
 *   result's guardsOff names all four). The library refuses a running, alarmed or undocumented 2100 report.
 *   The download's notice advances the configuration epoch; after an acknowledgement the owner and the session
 *   follow, as after a settings write, and 2300 is read once more at the new epoch. 2300=0 is never written: no
 *   source documents a rearm. Its acknowledgement is protocol success only; a refused or lost reply stays
 *   uncertain, ends the route without the second read, and nothing is repeated. Persistent: COMMON forbids persistent changes while
 *   the owner is away, so nobody runs it then, and the host runner has no command for it. Verification is the
 *   owner's power cycle and a later read (verifyPersistence), outside this route. Attended, no motion weight;
 *   capped per node by RouteCaps::persistencePerNode (prompt 61), not by settingsPerCase.
 * - RESTORE, prompt 61: one explicit restore factory settings, prepareFactoryRestore and its one 2300=1
 *   download, with the backup guard set. First the backup record (decision 3): DRIVER, SOFT_LIMITS,
 *   IO_INPUT_CONFIGURATION, CONTROL and MOTION_PARAMETERS, each recorded by recordBackupGroup into this node's
 *   PersistenceBackup (BenchRoute::backup) with the route's trial as its identity; it lists every other group
 *   and the unknown scope and is never complete. Then the identity and state reads and the MOTION_PARAMETERS
 *   read the restore's prerequisites take, 2300 before, the restore, and 2300 after an acknowledgement, as
 *   SAVE. The restore names the backup only when every supported group was recorded; the library refuses it
 *   before TX otherwise. 2300=0 is never written and nothing is repeated. Fix round f2: the restore is refused
 *   (PREREQUISITE "released") unless the route's own MONITORS read reports 2100 released (evidence report S5),
 *   and it holds before prepareFactoryRestore until the application has printed the backup's typed fields
 *   (backupPrintPending, formatBackupLine, noteBackupPrinted); a hold past ROUTE_BACKUP_PRINT_US ends the
 *   route (DEADLINE "backup-print") before TX. Nothing is re-applied: the record stays in BenchRoute for
 *   BACKUP_COMPARE after SaveWork is given back. Once a restore of a node may have taken effect
 *   (PersistenceContext::effectsPossible), its backup is replaced only by a RESTORE whose line sets
 *   RoutePlan::replaceBackup; begin refuses any other ("backup") before a read. A reused trial number is
 *   refused by begin ("trial") before any read or TX, since trials must rise; after a firmware restart the
 *   counter and every backup are gone. Persistent and destructive: never run while the owner is away.
 *   Attended, no motion weight, counted and capped with SAVE by RouteCaps::persistencePerNode.
 * - BACKUP_COMPARE, fix round f2: read-only. DRIVER, SOFT_LIMITS, IO_INPUT_CONFIGURATION, CONTROL and
 *   MOTION_PARAMETERS again, recorded with the route's trial as the re-read's identity, then compareBackup
 *   against the node's backup and prepareBackupReapply; the record prints every backup field with its
 *   re-read value and BackupChange and the typed re-apply candidates. Nothing is written: a re-apply stays
 *   the operator's explicit typed settings writes. Refused (REFUSED "compare") when the node has no backup
 *   or compareBackup refuses; the re-read stays printed. Not attended, no caps.
 * - ARM_MOVE and ARM_VELOCITY, the shared console's arming (BenchConsole.h). MOVE's identity read, full
 *   read (two for a relative base) and check against the host's reviewed start position, or VELOCITY's
 *   identity read, full read and released mode 3 check, exactly as those routes acquire them, then the
 *   end: no write and no request. A successful record leaves its reads in place for armed(), with the
 *   line's evidence, until the next route begins or closeSessions closes a session. The line carries the
 *   evidence MOVE or VELOCITY carries, without the request (target, rate, ramps of a move, duration),
 *   which the console supplies, and the stop budgets of the console's later stop requests. Attended,
 *   reads only, no motion weight: each console motion it enables is counted when the console admits it
 *   (consoleMotionAllowed, countConsoleMotion).
 * - ARM_MOVE_PAIR and ARM_VELOCITY_PAIR (2026-11-16), the console's paired arming of both nodes in one record,
 *   so that no arming line has to pass the bench while the console retains the first axis's move. begin()
 *   checks the other node as it checks the plan's (session, eligibility, a move's acknowledged 000F and
 *   fence) before anything is read. The steps are ARM_MOVE's or ARM_VELOCITY's on the plan's node, then
 *   STEP_PAIR_NEXT, which keeps that node's reads and check (TRIAL_PAIR_CHECK) and moves the route to the
 *   other node, then the same steps there against the other node's reviewed 6064 (pairStartPosition). A
 *   move pair is absolute only. A nonzero EMCY from either node ends the route. armedPair() hands both
 *   nodes' reads to the console, each as its single arming's; armed() refuses a pair.
 * - ARM_WITNESS, the console's host coordinate witness. Two fresh full reads that must both show the host's
 *   reviewed 6064, and either both pass MOVE's idle check (enabled, mode 1, low bits 111, running, alarm
 *   and released clear, 606C 0, 1001 and 603F 0) or both pass RELEASED_QUICK's released check, then the
 *   end. No 000F is required, so a host scale or origin can be set before the enable: a configuration
 *   change drops the session's latest controlword, and an enabled session cannot be enabled again.
 * - CONTROLWORD, protocol 11, an attended single-word experiment: which non-enabling controlword moves a drive
 *   that reports 6041 low bits 000 (node 1 read 6041=8010, 2100=0001 after the 2301 clear of trial 5323,
 *   2026-11-13) to the released report. One fresh full read (ERRORS, MONITORS, STATUS, FEEDBACK) must show
 *   6041 bits 0..2 clear (bit 3 either way), 2100 running clear, 606C 0 and mode 0, 1, 3 or 6, and the
 *   session's latest word recorded at admission must still be the latest. Word 0000 alone is also admitted
 *   from low bits 001 or 011 (never 111) under the same other conditions: node 2 stayed switched on at 8033
 *   with 2100=0001 after the velocity enable refused at word 7 in open loop (trial 5976, backlog S21), with no
 *   alarm to clear and no stop admitted. 0000 is the CiA402 disable-voltage command; what this drive does
 *   with it there is the experiment. Then exactly one 6040 download of
 *   the line's word through AxisSession::admitPrepared under its own grant, `2B 40 60 00 <lo> <hi> 00 00`,
 *   only from the reviewed set controlwordReviewed admits (0000, 0006, 000B, 0080; never a word with bits 0,
 *   1 and 2 all set, which the CiA402 switch-on and enable commands need). Then the stated number of fresh
 *   STATUS, MONITORS and FEEDBACK cycles, each kept for a TRIAL_CONTROLWORD_CYCLE line, then one more full
 *   read. A read after the write that reports 6041 bit 1 or 2 (switched on or enabled) or 606C nonzero ends
 *   the route there with OBSERVATION and marks the record, so the host can tell the attendant to use the
 *   cutoff; nothing more is sent. No second word, no retry, no enable, no 6060, 60FF or 2301 write. Motion
 *   class, as every 6040 write is (RELEASED_QUICK, WORD67, REARM, CLEAR_ALARM's bit 7).
 * - ACKNOWLEDGE_STANDSTILL, protocol 21 (backlog S19), the operator's retirement of the session's
 *   possible-motion fences on a drive that its own reports show at rest, for instance after a velocity
 *   run's own quick stop ended DEADLINE with velocityNeedsStop() set. Two fresh full reads must both show
 *   2100 bit 4 (released), 6041 bits 1 and 2 clear (not switched on, not enabled) and 606C 0, with the same
 *   6064 (checkStandstill; PREREQUISITE with the first failed condition otherwise). 2100 running may be set:
 *   the latch a moving quick stop leaves for minutes. Alarm, 1001 and 603F are printed and not judged. Then
 *   the session's two-read AxisSession::acknowledgeStandstill with the first read kept in pairRead_, an age
 *   cap of nineteen service budgets (two nine-field reads and one for the check's turn) and the route's
 *   admission as the earliest acquisition; a refusal ends the route REFUSED "acknowledge". TRIAL_STANDSTILL
 *   prints the fences before and after (bit 3 faultBlocked) and the line's acknowledgeFault. Nothing is
 *   written: no enable, no stop, no fault clear, no motion, and without acknowledgeFault faultBlocked()
 *   stays. With RoutePlan::acknowledgeFault (`Tk<node>,<trial>,1,1`, 2026-12-10) both reads must also report
 *   1001 0, 603F 0, the 2100 alarm bit clear and 6041 bits 3 and 7 clear (PREREQUISITE error, alarm or
 *   fault), and AxisSession::acknowledgeFaultCleared runs first on the same pair and lifts faultBlocked();
 *   its refusal, as while clearBlocked() stands or for reads from before the routed fault, ends the route
 *   REFUSED "acknowledge-fault" with every fence unchanged. That replaces the MCU restart a routed drive
 *   fault needed before. Attended, with no motion weight and no per-route cap; the attendant takes the
 *   responsibility a checked stop would carry, and for the fault fence the responsibility for resuming on a
 *   drive whose reads show no fault (a drive-internal state such as backlog S21's is not in them).
 *
 * No route exchange starts once less than its queue and response budget remains before its operation
 * deadline or the route cutoff: the route then ends there with failure DEADLINE and nothing in flight.
 * A 000B is exempt, as a stop word.
 *
 * Every motion route (MODE_ONE, ENABLE, STOP, POSITION, REARM, MOVE, RELEASED_QUICK, WORD67, RELATIVE,
 * COUNTER_ZERO, CLEAR_ALARM, MODE_THREE, VELOCITY, CONTROLWORD), every settings route, HOME and VELOCITY_TARGET needs an attended flag
 * that the host sets only after the operator typed a confirmation. ACKNOWLEDGE_STANDSTILL needs it too,
 * though it writes nothing: the operator, not the bench, retires the possible-motion fences. Every admission is counted per boot
 * (motionAdmissions(), PONG `motion=`): a planned stop inside POSITION, RELATIVE or MOVE, and VELOCITY's
 * own stop, counts as one more; a start 2 ENABLE's own stop after a failure does not. The per-boot caps on
 * those counts are an optional guard, off by default since 2026-11-17 (setCaps, RouteCaps::campaign() for
 * packet 22's 12 in all and 3 per route and node); scripts/s2_bench.py's ledger keeps its own count across
 * boots, its caps opt-in too (`--motion-caps`). Any failed terminal, lost reply, grant or admission refusal,
 * changed epoch, nonzero EMCY from the node, lost evidence or local abort ends the route and keeps
 * its evidence; nothing is retried, enabled, cleared, zeroed, restored or switched to another mode,
 * and an abort sends no stop. The owner receives before it transmits, so a nonzero EMCY also holds
 * back, in the very turn that received it, the node's enable, move or clear download that would
 * otherwise leave before the route has seen it: the transmit hook refuses it unsent, the action
 * ends DRIVE_FAULT and its session stays faultBlocked. A request already on its way always settles
 * first, and a frame already handed over settles as evidence. Lost evidence also
 * withdraws an active enable or move locally, as an abort does, because the lost span may have held
 * an EMCY or a status report: nothing is sent because of the loss, and a route with lost evidence
 * never ends NONE. A POSITION, RELATIVE or MOVE with a planned stop is refused before its first write
 * unless the stop's whole span still fits the route cutoff when it is asked for at its latest. The
 * predecessor a check judged is judged again just before each word write is admitted; a route that
 * requires none still requires the latest word it recorded at admission.
 *
 * VELOCITY is the one route whose operation has no endpoint of its own: its stop at the due time is
 * its only software bound. So an abort is refused while it is active, and lost evidence ends the route
 * EVIDENCE_LOSS without withdrawing it: withdrawing locally would suppress that stop and send nothing
 * in its place. A nonzero EMCY of the node is the drive's own fault report and takes the session's
 * checked fault path, cancelVelocity with DRIVE_FAULT, as AxisSession::preflight does at handover:
 * no further velocity word leaves and no stop follows. The attendant's independent cutoff is the
 * control for anything still turning.
 *
 * Sessions stay open between routes once a route has opened them: their history, latest controlword
 * and trial record must survive from one route to the next. While one is open it holds its axis's
 * owner reservation, so everything that takes its own reservation on that node (RawEvidence,
 * PdoExperiment, the K and H records) refuses. closeSessions is the explicit bench step that ends
 * this between phases of one MCU boot (backlog S15): it closes only idle sessions, sends nothing and
 * changes nothing on a drive. It is not a stop, release or disable. Closing drops each session's
 * latest controlword, so a later route that needs one refuses as after an MCU restart (a REARM,
 * POSITION, RELATIVE or MOVE with `control`, HOME with the session's `code=1 detail=3`). A regular
 * stop needs that word too, so closeSessions refuses with `stop`, closing nothing, while a session's
 * latest word is one a regular stop can follow (backlog S34, AxisSession::closeDropsStopEvidence):
 * a quick stop or a release runs first, then the close. Everything
 * that refuses later work survives in the stationary session object and here, as it would not
 * across an MCU restart: the session's move fence, clear and fault blocks, needs-stop facts, motion
 * write history and enable trials, and this object's trial identity, caps and
 * counters. The next route on that node reopens the same session object, which refuses the same way.
 * None of these needs an MCU restart to end: ACKNOWLEDGE_STANDSTILL retires the move fence and needs-stop
 * facts, and with acknowledgeFault the fault block, on two fresh reads of the drive itself; only the
 * clear block (a clear's 1 that may still be held) and the motion write history (which refuses only
 * ENABLE start 1, `history`) stay for the object's life.
 *
 * A boot-up (an unsolicited one, or after an NMT Reset Node or Reset Communication), a lost reply or a
 * best-effort stop leaves the node's route unresolved until a marker reopens it: the owner's own, or an
 * explicit drain marker (`y`, `z`). begin refuses `unresolved` until then, before it opens, reserves or
 * sends anything, as the K record does. A reopening invalidates every reservation on the node, an open
 * session's included: a session left open across it refuses `reservation` until closeSessions (`x`)
 * closes it, and the next route then opens it on the current route. A session that begin itself opens
 * without a current reservation is closed again before the refusal, so a refusal never leaves one open.
 * After a drive power cycle the order is therefore: the drive's boot-up, a marker, `x`, and the next route,
 * whose reads are on the new node epoch; a fault block the session kept is then acknowledged on two such
 * reads (`Tk<node>,<trial>,1,1`), since reads from before the boot-up no longer match the session's target.
 *
 * Grant identities start at ROUTE_GRANT_BASE, above every other bench range. The channel grants an
 * experiment only above its last grant, in authorization and in operation identity, whoever drew
 * it (SdoClient::authorizeUploadExperiment), so each route grant also continues above the channel's
 * last grant (SdoClient::lastExperiment), and begin raises the route's sessions above its last
 * granted operation: after K or H the session's own numbering was below theirs, and the homing
 * route's 2400 read was refused `why=grant` (trials 903 to 906). A later DeviceEvidence grant on
 * the same channel is still refused, which fails closed.
 */
#pragma once
#include "BenchRouteNmt.h"
#include "BenchNodes.h"
#include "BenchHeap.h"
#include "ProbeMotion.h"
#include "ConfigurationRestore.h"
#include "FirmwareProbe.h"
#include <MotorControlCAN/profiles/lichuan_c/InputSettings.h>
#include <MotorControlCAN/profiles/lichuan_c/MotionLimits.h>
#include <MotorControlCAN/profiles/lichuan_c/Persistence.h>
#include <MotorControlCAN/profiles/lichuan_c/Tuning.h>

namespace MotorControlCANExample {
static_assert(unsigned(BENCH_NODES) <= unsigned(MotorControlCAN::CANOPEN::SdoClient::CHANNELS),
              "The bench needs one SDO channel per fixture node: MOTORCONTROLCAN_SDO_CHANNELS >= BENCH_NODES");
/// Maximum simultaneous row bindings supported by this image's compiled adapter.
constexpr unsigned BENCH_ROUTE_SLOTS = MotorControlCAN::CANOPEN::SdoClient::CHANNELS;
/** POSITION_CHANGE: the number of explicit change cases, RoutePlan::changeCase 1..this value. Each case has
 * its own optional per-node motion cap row. */
constexpr uint8_t ROUTE_POSITION_CHANGE_CASES = 10;
/** Fixed route selection; not an object selector. */
enum class RouteKind : uint8_t {
    NONE,         ///< Unparsed or empty plan; refused.
    READ_ACTIONS, ///< Packet 15 P1 reads; `TA`.
    READ_IO,      ///< Packet 13 P1 reads; `TI`.
    READ_TUNING,  ///< Packet 14 T0 reads; `TU`.
    MODE_ONE,     ///< Packet 15 P2, one typed mode select to 1 (6060:00=1); `TM`.
    ENABLE,       ///< Packet 15 P3, AxisSession::requestEnable; `TE`.
    STOP,         ///< Packet 15 P4 and packet 16, AxisSession::requestStop; `TS`.
    POSITION,     ///< Packet 19 isolated absolute experiment; `TP`.
    REARM,        ///< Packet 19 post-terminal 000F after a named predecessor; `TR`.
    MOVE,         ///< Packet 20 gated move, AxisSession::requestMove or requestMoveRelative; `TG`.
    READ_HISTORY, ///< Packet 4 and packet 22 step 2, 1003 error history reads; `TH`. Not motion.
    // Appended, so that every earlier route keeps the number its records were printed with.
    RELEASED_QUICK, ///< Packet 16 step 3, one 000B on an evidenced released drive; `TQ`.
    WORD67,         ///< Packet 15, words 0006 then 0007 on an evidenced released drive; `TW`.
    RELATIVE,       ///< Packet 21 isolated relative experiment, 005F trigger; `TL`.
    SETTINGS_2202,  ///< Packet 12 T1/T2, one 2202 code and its readback; `TD`. Settings, not motion.
    IO_DI3,         ///< Packet 13 P2/P3, one DI3 change in 2400 and its readback; `TJ`. Settings.
    COUNTER_ZERO,   ///< AxisSession::requestCounterZero, 2302 0, 1, 0; `TZ`. Motion class: it moves the origin.
    /** AxisSession::requestClearAlarm, 2301 1, 0 or, from protocol 10, 6040 0x0080, 0x0000 as the line's
     * method names; `TC`. Motion class. */
    CLEAR_ALARM,
    MODE_THREE,     ///< Prompt 35, one typed mode select to 3 on an evidenced released drive; `TN`. Motion class.
    VELOCITY,       ///< Prompt 35, AxisSession::requestVelocity from released mode 3; `TV`. Motion class.
    HOME,           ///< Prompt 36, AxisSession::requestHome's admission reads and refusal; `TO`. Attended.
    VELOCITY_TARGET, ///< Gate Q03, one 60FF write and its readback on a released mode 3 drive; `TF`. Attended.
    /** The shared console's move arming: MOVE's identity and full read(s) and check, then no write; the
     * console's ProbeMotion is given them with the line's evidence (BenchConsole.h); `TY`. Attended. */
    ARM_MOVE,
    /** The console's velocity arming: VELOCITY's identity, full read and check, then no write; `TB`. Attended. */
    ARM_VELOCITY,
    /** The console's witness arming: two fresh full reads of a stationary drive at the host's reviewed 6064,
     * judged as MOVE judges an idle enabled drive or as RELEASED_QUICK judges a released one, then no write;
     * the console's stepsperturn and axis origin take it as their witness; `TX`. Attended. */
    ARM_WITNESS,
    /** Prompt 59, one volatile 2201 subdivision write and its DRIVER readback on a released drive, then a
     * fresh DRIVER read; `TK`. Settings, not motion. */
    SUBDIVISION,
    /** Protocol 11, one reviewed non-enabling 6040 word (controlwordReviewed) on a drive that reports low bits
     * 000, then observation cycles and a full read; `TT`. Motion class. */
    CONTROLWORD,
    /** Protocol 13, one volatile 2500 loop selector write and its CONTROL readback on a released drive, then a
     * fresh CONTROL read; `Tl`, lowercase because every capital is taken. Settings, not motion. */
    LOOP,
    /** Prompt 52 disabled mode experiment, one 6060 byte and raw observations; `Tm`. Never enables. */
    MODE_PROBE,
    /** Prompt 52 finite isolated forward absolute change experiment; `Tp`. */
    POSITION_CHANGE,
    /** Prompt 52 one native mid-run positive velocity change in the original finite run; `Tv`. */
    VELOCITY_CHANGE,
    /** Prompt54 finite velocity with addressed STOP then PREOP in a natural polling gap; `Tn`. */
    VELOCITY_NMT,
    /** Prompts 53/54 paired arming (2026-11-16): ARM_MOVE's identity read, full read and check on the line's
     * node, then the same on the other node, in one record; both nodes' console axes are armed from it.
     * No write; `Ta`. Attended. Absolute moves only. */
    ARM_MOVE_PAIR,
    /** The paired velocity arming: ARM_VELOCITY's identity read, full read and check on both nodes in one
     * record, with the same evidence, rate cap, ramps and stop budgets for both; `Te`. Attended. */
    ARM_VELOCITY_PAIR,
    /** Prompt 57, one explicit save parameters (2300=2) after its identity, state and motion parameter
     * reads; `Ts`. Persistent, so never run while the owner is away. Attended, settings caps. */
    SAVE,
    /** Prompt 57, one release from the measured release table, optionally the explicit experiment, and the
     * library's cycles; `Tr`. Never a stop. Attended, settings caps. */
    RELEASE,
    /** Prompt 61, one explicit restore factory settings (2300=1) with the backup guard set, after the backup
     * record and its prerequisite reads; `Tf`. Persistent and destructive, so never run while the owner is
     * away. Attended, capped per node with SAVE. */
    RESTORE,
    /** Fix round f2: the read-only re-read of the backup's groups and its compareBackup with the node's
     * backup and prepareBackupReapply plan; `Tc`. No write. */
    BACKUP_COMPARE,
    /** Prompt 77, one typed snapshot of identity, inputs, homing and soft limits; `Ti`. Uploads only. */
    LIMITS_SNAPSHOT, ///< Read-only input, homing and drive soft-limit evidence.
    INPUT_TRIAL,    ///< One verified volatile DI edit and its explicit same-node restoration.
    /** Protocol 21 (backlog S19): two fresh full reads that must both report the drive released (2100 bit 4),
     * not switched on or enabled (6041 bits 1 and 2 clear) and still (606C 0, the same 6064), then the
     * session's two-read AxisSession::acknowledgeStandstill, which clears the possible-motion fences
     * (moveFenced, velocityNeedsStop, homeNeedsStop) and sends nothing; `Tk`. Attended, no motion weight:
     * it writes nothing, enables nothing, clears no fault and the fault block stays. */
    ACKNOWLEDGE_STANDSTILL
};
/** One parsed host request. Fields a route does not use are zero. Ranges are host campaign
 * policy and the documentary native ranges, never a drive timing or safety claim. */
struct RoutePlan {
    uint8_t travelCase = 0; ///< B4 only: inside, outside, inward, outward velocity refusal or velocity crossing (1..5).
    int32_t travelMin = 0, travelMax = 0; ///< Inclusive host command coordinates for this trial.
    uint8_t guardExperiments = 0; ///< Attended only. Bit 0 permits a V range probe, bit 1 guard release zero. 6 cancels a released enable at word seven.
    bool allowChanges = false; ///< Explicit TY/TB attended change experiment; omitted means closed.

    RouteKind kind = RouteKind::NONE; ///< Selected route.
    /** MODE_PROBE: explicit 6060 candidate 2, 4, 7, 8, 9 or 10; 1 and 3 permit explicit restoration.
     * An acknowledged write/display match qualifies no motion capability. No automatic restoration. */
    uint8_t modeRaw = 0;
    /** RELEASE: 1 sets ReleaseExperiment with releaseWord; 0 runs the measured table alone. */
    uint8_t releaseExperiment = 0;
    /** RESTORE, the optional last field: 1 lets this restore replace a backup whose earlier restore may have
     * taken effect (fix round f2). Omitted means 0, and begin then refuses such a replacement. */
    bool replaceBackup = false;
    /** ACKNOWLEDGE_STANDSTILL, the optional last field: 1 also acknowledges the session's fault fence
     * (AxisSession::acknowledgeFaultCleared) on the same two reads, which must then report no fault
     * (2026-12-10, A3). Omitted means 0: the standstill acknowledgment alone. */
    bool acknowledgeFault = false;
    uint16_t releaseWord = 0; ///< RELEASE: the experiment's word, 0 or 6; 0 without the experiment.
    uint32_t newPositiveRpm = 0; ///< VELOCITY_CHANGE: explicit positive replacement rate, 1..60 RPM.
    uint32_t changeAfterMs = 0; ///< VELOCITY_CHANGE: earliest change admission after native preparation.
    /** POSITION_CHANGE: 1 bare speed, 2/3 bare acceleration/deceleration, 4 falling bit 4,
     * 5 same-endpoint speed with 003F, 6/7 new target with 003F/001F, 8 bare 607A,
     * 9/10 same-endpoint 6083/6084 with 003F (gate Q22 case 2: does a new set-point apply a changed ramp).
     * All cases are explicit experiments and qualify no capability. No case restores the object it wrote. */
    uint8_t changeCase = 0;
    uint8_t changeAfterCycle = 0; ///< POSITION_CHANGE: completed running cycle after which the change begins.
    /** POSITION_CHANGE: positive native RPM for cases 1/5, positive ms (1..2000) for 2/3/9/10, else 0. */
    uint32_t changeValue = 0;
    int32_t replacementTarget = 0; ///< POSITION_CHANGE cases 6/7/8: forward absolute native endpoint.
    uint8_t node = 0;                 ///< CANopen wire address 1..127; a pair's first node.
    /** ARM_MOVE_PAIR: the exact reviewed 6064 the other node's fresh read must show, as startPosition is the
     * first node's. */
    int32_t pairStartPosition = 0;
    uint32_t trial = 0;               ///< Nonzero trial identity; must rise for this object's life.
    bool attended = false; ///< Motion routes: the host's record of a typed attended confirmation.
    /** ENABLE: 1 EnableStart::POWER_UP or 2 EnableStart::RELEASED, both under EnableGate::MEASURED. Start 2
     * also reserves the route's own QUICK_STOP after a failure once word 15 may have reached the drive. */
    uint8_t start = 0;
    /** ENABLE: shaft observation, 0 none, 1 FREE or 2 HOLDING, recorded and not consulted. Start 1: 0, or
     * the host's relayed record. Start 2: always 1, read from the released start report, never felt. */
    uint8_t shaft = 0;
    uint16_t reviewedStatus = 0;        ///< ENABLE: exact reviewed 6041.
    int32_t reviewedPositionTarget = 0; ///< ENABLE: exact reviewed 607A, history and not intent.
    int32_t reviewedVelocityTarget = 0; ///< ENABLE: exact reviewed 60FF, history and not intent.
    /** ENABLE, STOP, COUNTER_ZERO and CLEAR_ALARM: action deadline after the request. MOVE: the move's
     * immutable deadline after its request, which the library also bounds below. VELOCITY: the run's
     * immutable deadline after its request, beyond its duration; its own stop settles before it.
     * 1..55000. */
    uint32_t deadlineMs = 0;
    /** MODE_PROBE, MODE_ONE, MODE_THREE, POSITION, RELATIVE, REARM, RELEASED_QUICK and WORD67: cycle spacing; CONTROLWORD
     * 100..2000 ms. ENABLE,
     * STOP, COUNTER_ZERO and CLEAR_ALARM: the action's observation interval. MOVE: the move's
     * MoveOptions::observationIntervalUs, in milliseconds, and the observer's cycle spacing. VELOCITY,
     * VELOCITY_CHANGE and VELOCITY_NMT: VelocityOptions::pollIntervalUs in milliseconds, 20..5000, and the
     * observation interval of the run's own stop when stopIntervalMs is 0 or the stop came before due. */
    uint32_t intervalMs = 0;
    /** Fresh observation cycles: MODE_PROBE 1..10; MODE_ONE and MODE_THREE 1..10, the most cycles the typed
     * mode select reads while 6061 does not yet report the mode; POSITION, RELATIVE, REARM and RELEASED_QUICK
     * 1..16; WORD67 1..16 after
     * its 0007; CONTROLWORD 1..ROUTE_CONTROLWORD_CYCLES after its word. */
    uint16_t cycles = 0;
    uint8_t wordCycles = 0;  ///< WORD67: fresh observation cycles after its 0006, 1..4.
    /** REARM: the acknowledged latest word the host expects it to follow on that node: 1 the 001F of a
     * finished POSITION, 2 the 010F of that record's planned HALT, 3 the 005F of a finished RELATIVE. */
    uint8_t predecessor = 0;
    /** SETTINGS_2202: the 2202 code to write, 0 off or 1 after homing (EN86/ZH86 p18). IO_DI3: the case,
     * 1 DI3 function 0 to 7 (USER0), 2 7 to 0, 3 DI3 polarity bit clear to set, 4 set to clear. */
    uint8_t code = 0;
    /** STOP: 1 HALT or 2 QUICK_STOP. POSITION, RELATIVE and MOVE: 0 none, 1 HALT, 2 QUICK_STOP. VELOCITY:
     * 1 HALT or 2 QUICK_STOP, the stop the run asks for at its due time and VelocityEvidence::stopKind. */
    uint8_t stopKind = 0;
    /** STOP, and the planned stop of POSITION, RELATIVE and MOVE: best-effort cutoff, 0 refuses that
     * branch. */
    uint32_t bestEffortMs = 0;
    /** POSITION and RELATIVE: request the stop after this many route cycles, 1..cycles. MOVE: after
     * this many complete move cycles, 1..16, while no completion is observed; a move that ends first is
     * not stopped. */
    uint16_t stopAfter = 0;
    uint32_t stopDeadlineMs = 0; ///< POSITION, RELATIVE and MOVE: the stop's sequenced deadline.
    /** POSITION, RELATIVE and MOVE: the stop's observation interval, 10..10000 ms. VELOCITY, VELOCITY_CHANGE
     * and VELOCITY_NMT (protocol 21, backlog S19): VelocityOptions::stopPollIntervalUs in milliseconds, the
     * interval of the run's own stop at or after its due time, 0 to keep intervalMs or 10..10000. */
    uint32_t stopIntervalMs = 0;
    /** POSITION, RELATIVE and MOVE: exact reviewed 6064 the fresh read, or both fresh reads, must show. */
    int32_t startPosition = 0;
    /** POSITION: 607A, -1000000..1000000 pulses (EN86/ZH86 p11). RELATIVE: 607A as the signed nonzero
     * displacement, in the same range. MOVE: the same range, as an absolute STEPS request in the native
     * frame, or the nonzero relative displacement, quantized exactly. */
    int32_t target = 0;
    /** MOVE: 0 absolute; otherwise relative, with MoveEvidence::relativeBase and the request basis 1
     * ACTUAL or 2 COMMANDED, the drive's base as the host's packet 21 record measured it. */
    uint8_t relativeBase = 0;
    /** MOVE: the relative witness's native position. 0 when absolute; for ACTUAL the start position,
     * which both fresh reads show; for COMMANDED the host's reviewed commanded position, which nothing
     * here can read back. */
    int32_t base = 0;
    /** MOVE: 0, or the other node, read through its own route and session while the move runs, at the
     * move's interval, and never written. It must first read stationary: running and alarm clear, 606C 0. */
    uint8_t observer = 0;
    /** POSITION, RELATIVE: 6081, 0..3000 rpm (EN86/ZH86 p11). MOVE: 1..3000. VELOCITY: the 60FF target's
     * magnitude in motor rpm, positive unless reverse, and the evidence's forward maximum (with reverse its
     * reverse maximum too): 1..3000 (EN86/ZH86 p13), where the library refuses above
     * VELOCITY_EXPERIMENT_MAXIMUM_RPM (60) for this attended experiment; with rangeProbe
     * 1..VELOCITY_RANGE_PROBE_MAXIMUM_RPM (6000), project policy for prompt 59, never a drive range. */
    uint32_t rpm = 0;
    uint32_t rampUpMs = 0;   ///< POSITION, RELATIVE: 6083, 0..2000 ms (EN86/ZH86 p11). MOVE, VELOCITY: 1..2000.
    uint32_t rampDownMs = 0; ///< POSITION, RELATIVE: 6084, 0..2000 ms (EN86/ZH86 p11). MOVE, VELOCITY: 1..2000.
    /** MOVE: MoveEvidence::record, the nonzero identity of the host's reviewed measurement. VELOCITY:
     * VelocityEvidence::record, the nonzero identity of this attended experiment's own record. */
    uint32_t record = 0;
    uint8_t acceptSource = 0;    ///< MOVE: MoveSignalSource of acceptance, 1 STATUSWORD or 2 MONITOR.
    uint16_t acceptMask = 0;     ///< MOVE: nonzero acceptance mask.
    uint16_t acceptValue = 0;    ///< MOVE: acceptance value, within its mask.
    uint8_t completeSource = 0;  ///< MOVE: MoveSignalSource of completion, 1 STATUSWORD or 2 MONITOR.
    uint16_t completeMask = 0;   ///< MOVE: nonzero completion mask.
    uint16_t completeValue = 0;  ///< MOVE: completion value, within its mask.
    uint8_t rule = 0;            ///< MOVE: CompletionRule, 1 AFTER_ABSENCE or 2 AFTER_ACCEPTANCE.
    /** MOVE and VELOCITY: raw identity of the record, compared exactly with the route's fresh identity
     * read by the library. */
    MotorControlCAN::LICHUAN_C::MoveFirmware firmware;
    /** VELOCITY: FiniteVelocityRequest::durationUs in milliseconds, from the request; below deadlineMs. The
     * library refuses above VELOCITY_EXPERIMENT_MAXIMUM_DURATION_US (20000 ms) for this experiment. */
    uint32_t durationMs = 0;
    /** VELOCITY: VelocityEvidence::layout, the StatusLayout number 1 EN86, 2 ZH86 or 4 OP86: the
     * statusword dialect the run's alarm and running reports are read in. */
    uint8_t layout = 0;
    /** VELOCITY: the prompt 59 range probe, VelocityEvidence::rangeProbe. The rate may then reach 6000
     * rpm and both ramps must be at least VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS; a probe qualifies nothing. */
    bool rangeProbe = false;
    /** VELOCITY (protocol 12): the prompt 59 reverse probe, VelocityEvidence::reverseProbe. The route then
     * requests -rpm, written as 60FF's two's complement I32, with rpm as the reverse range, and the library
     * ends the run on a 606C of the other sign beyond VELOCITY_REVERSE_PROBE_SIGN_MARGIN_RPM; with
     * rangeProbe too the magnitude may reach 6000 rpm. A reverse probe qualifies nothing (Q03 stays open). */
    bool reverse = false;
    /** SUBDIVISION: the 2201 candidate, SUBDIVISION_MINIMUM..SUBDIVISION_MAXIMUM (400..51200, the range both
     * EN86/ZH86 claims admit). Command pulses per turn at another value than 1000 are unmeasured (Q04). */
    uint16_t subdivision = 0;
    uint8_t input = 0xff; ///< DI3..DI6 for ordinary edits, DI0..DI2 only for isolated O2.
    uint8_t inputEdit = 0; ///< 0 function, 1 undefined-input polarity, 2 isolated O2 polarity and return.
    uint16_t inputValue = 0; ///< INPUT_TRIAL: documented function code or one polarity bit.
    uint16_t inputBaseline[9] = {}; ///< INPUT_TRIAL: caller's retained 2400:00..08 read in order.
    uint8_t method = 0;          ///< HOME: Lichuan HomingMethod 17, 18, 24 or 29.
    /** CLEAR_ALARM (protocol 10): the reset requestClearAlarm writes, 1 AlarmClearMethod::OBJECT_2301 (2301 1,
     * then 0) or 2 CONTROLWORD_BIT7 (6040 0x0080, then 0x0000). No default: the line always names it. */
    uint8_t clearMethod = 0;
    uint32_t searchRpm = 0;      ///< HOME: 6099:01 search rate in motor rpm, 1..3000 (EN86/ZH86 p13).
    uint32_t creepRpm = 0;       ///< HOME: 6099:02 creep rate in motor rpm, 1..3000.
    uint32_t homeRampMs = 0;     ///< HOME: 609A ramp time, 1..2000 ms.
    int32_t offset = 0;          ///< HOME: 607C native offset, -1000000..1000000; no unit claimed.
    /** VELOCITY_TARGET: the signed 60FF value written once, -3000..3001: the documentary 0..3000 rpm
     * (EN86/ZH86 p13), its negation, and 3001, one above it, to see whether the drive range-checks. No
     * rate, unit or direction is claimed for any value, and the drive stays released. */
    int32_t velocityValue = 0;
    /** CONTROLWORD: the one 6040 word, decimal on the line; only a word controlwordReviewed admits. */
    uint16_t controlword = 0;
    /** LOOP: the 2500 candidate, LoopMode 0 INEFFECTIVE, 1 OPEN_LOOP or 2 CLOSED_LOOP (EN86/ZH86 p19), as
     * prepareControlSettings admits them for CL86_C. What 0 does and when a change applies are unmeasured. */
    uint8_t loopMode = 0;
    /** POSITION and RELATIVE (prompt 55): an optional last field, the trigger word's own response budget in
     * microseconds, 100 through 250000. Zero or an absent field uses the binding's response timeout.
     * Below the drive's reply time it forces the trigger's response timeout. The client then sends one
     * cleanup abort. Other writes use the binding's timeout. */
    uint32_t triggerResponseUs = 0;
};
/** CONTROLWORD's reviewed set, the only words the parser, routePlanValid and the write admit: 0x0000 disable
 * voltage, 0x0006 shutdown, 0x000B quick stop and 0x0080 fault reset (a rising bit 7 edge from 0). None has
 * bits 0, 1 and 2 all set, which the CiA402 switch-on (0x0007) and enable-operation (0x000F) commands need, so
 * 0007, 000F, 001F, 010F and every other word are refused. Which of them moves this firmware from low bits 000
 * to the released report is the route's open question: nothing is measured yet.
 * @param word Candidate controlword. @return True only for the four reviewed words. */
bool controlwordReviewed(uint16_t word) noexcept;
/** @param kind Route. @return True for the paired armings, ARM_MOVE_PAIR and ARM_VELOCITY_PAIR. */
inline bool isArmingPair(RouteKind kind) noexcept {
    return kind == RouteKind::ARM_MOVE_PAIR || kind == RouteKind::ARM_VELOCITY_PAIR;
}
/** @param kind Route. @return True for the shared console's armings, ARM_MOVE, ARM_VELOCITY and ARM_WITNESS,
 * and the paired ones. */
inline bool isArming(RouteKind kind) noexcept {
    return kind == RouteKind::ARM_MOVE || kind == RouteKind::ARM_VELOCITY || kind == RouteKind::ARM_WITNESS ||
           isArmingPair(kind);
}
/** Whether a route of this plan keeps a context in RouteWork: the settings routes (SETTINGS_2202, IO_DI3,
 * SUBDIVISION, LOOP, INPUT_TRIAL), SAVE and RESTORE, the three velocity routes (VELOCITY, VELOCITY_CHANGE,
 * VELOCITY_NMT), HOME, LIMITS_SNAPSHOT, any travel case and a MOVE with an observer. BenchRoute::begin refuses
 * such a plan with "memory", before anything is sent, until attachWork has given it the block. The application
 * uses the same predicate (placeRouteWork) to allocate the block for such a route only, and gives it back
 * (releaseRouteWork) once no record holds it; no arming needs it. SAVE, RESTORE and BACKUP_COMPARE also need
 * SaveWork (routeNeedsSaveWork).
 * @param plan A parsed or built plan. @return True when the route needs RouteWork. */
bool routeNeedsWork(const RoutePlan& plan) noexcept;
/** Parse the text after the `T` command byte: a route letter, then decimal fields separated by
 * commas, with a leading minus only on signed fields and nothing else:
 * `A|I|U|H<node>,<trial>`;
 * `M<node>,<trial>,<attended>,<cycles>,<intervalMs>`;
 * `E<node>,<trial>,<attended>,<start>,<shaft>,<status>,<positionTarget>,<velocityTarget>,
 * <deadlineMs>,<intervalMs>`;
 * `S<node>,<trial>,<attended>,<kind>,<deadlineMs>,<bestEffortMs>,<intervalMs>`;
 * `P|L<node>,<trial>,<attended>,<startPosition>,<target>,<rpm>,<upMs>,<downMs>,<cycles>,<intervalMs>,
 * <stopKind>,<stopAfter>,<stopDeadlineMs>,<stopBestEffortMs>,<stopIntervalMs>[,<triggerResponseUs>]`;
 * `R<node>,<trial>,<attended>,<predecessor>,<cycles>,<intervalMs>`;
 * `Q<node>,<trial>,<attended>,<cycles>,<intervalMs>`;
 * `W<node>,<trial>,<attended>,<wordCycles>,<cycles>,<intervalMs>`;
 * `D|J<node>,<trial>,<attended>,<code>`;
 * `Z<node>,<trial>,<attended>,<deadlineMs>,<intervalMs>`;
 * `C<node>,<trial>,<attended>,<deadlineMs>,<intervalMs>,<clearMethod>`;
 * `G<node>,<trial>,<attended>,<startPosition>,<target>,<rpm>,<upMs>,<downMs>,<deadlineMs>,<intervalMs>,
 * <record>,<acceptSource>,<acceptMask>,<acceptValue>,<completeSource>,<completeMask>,<completeValue>,
 * <rule>,<1000>,<1009>,<100A>,<1018:01>,<1018:02>,<1018:03>,<2000>,<2001>,<relativeBase>,<base>,
 * <observer>,<stopKind>,<stopAfter>,<stopDeadlineMs>,<stopBestEffortMs>,<stopIntervalMs>`;
 * `N<node>,<trial>,<attended>,<cycles>,<intervalMs>`;
 * `V<node>,<trial>,<attended>,<rpm>,<upMs>,<downMs>,<durationMs>,<intervalMs>,<deadlineMs>,<stopKind>,<record>,
 * <layout>,<1000>,<1009>,<100A>,<1018:01>,<1018:02>,<1018:03>,<2000>,<2001>,<rangeProbe>,<reverse>,
 * <stopIntervalMs>`, then optionally `,<guardExperiments>` or the B4 travel fields `,<case>,<min>,<max>`;
 * `n<node>,...` as `V` without either option; `v<node>,...` as `V` without either option, then
 * `,<newPositiveRpm>,<changeAfterMs>`;
 * `O<node>,<trial>,<attended>,<method>,<searchRpm>,<creepRpm>,<rampMs>,<offset>`;
 * `F<node>,<trial>,<attended>,<value>`;
 * `K<node>,<trial>,<attended>,<subdivision>`;
 * `l<node>,<trial>,<attended>,<loopMode>`;
 * `Y<node>,<trial>,<attended>,<startPosition>,<intervalMs>,<record>,<acceptSource>,<acceptMask>,<acceptValue>,
 * <completeSource>,<completeMask>,<completeValue>,<rule>,<1000>,<1009>,<100A>,<1018:01>,<1018:02>,<1018:03>,<2000>,
 * <2001>,<relativeBase>,<base>,<stopDeadlineMs>,<stopBestEffortMs>,<stopIntervalMs>`;
 * `B<node>,<trial>,<attended>,<rpm>,<upMs>,<downMs>,<intervalMs>,<record>,<layout>,<stopKind>,<1000>,<1009>,<100A>,
 * <1018:01>,<1018:02>,<1018:03>,<2000>,<2001>,<stopDeadlineMs>,<stopBestEffortMs>,<stopIntervalMs>`;
 * `X<node>,<trial>,<attended>,<startPosition>`;
 * `a<node>,...` as `Y` with `<relativeBase>` and `<base>` 0, then `,<otherStartPosition>`;
 * `e<node>,...` as `B`; neither takes the arming's optional change flag;
 * `k<node>,<trial>,<attended>` (protocol 21);
 * `T<node>,<trial>,<attended>,<word>,<cycles>,<intervalMs>`
 * (one line each, at most ROUTE_LINE bytes).
 * The host's integrity field is not part of this text: checkRouteIntegrity removes it first.
 * @param text Borrowed characters; no terminator required.
 * @param size Character count.
 * @param output Published only on success.
 * @return False for anything else, including a value outside its stated range or a plan
 * routePlanValid refuses.
 */
bool parseRouteCommand(const char* text, size_t size, RoutePlan& output) noexcept;
/** The parser's own range and consistency check of a plan, however it was built: every field the
 * route uses within its stated range, a planned stop naming all of its policy and no stop naming
 * none, a move signal value within its mask, a nonzero relative displacement, and a move base that
 * is 0 when absolute and the start position for ACTUAL; a velocity duration below its deadline, a
 * layout other than 3 (ZH57, no 86C dialect), a rate of at most 3000 rpm without the range probe and
 * ramps of at least VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS with it, a stop interval of 0 or at least 10 ms and,
 * for a QUICK_STOP, a time after the duration longer than that stop's interval; a home method of 17, 18, 24 or 29; an enable whose start 2
 * (the released start) carries shaft 1. Fields the route does not use are not judged.
 * @param plan Borrowed for this call.
 * @return True when parseRouteCommand could have produced these route fields.
 */
bool routePlanValid(const RoutePlan& plan) noexcept;
/** CRC-32 of a route line as the host computes it: IEEE 802.3, reflected polynomial 0xEDB88320,
 * initial and final value 0xFFFFFFFF, as Python's zlib.crc32, over the command byte `T` and then
 * the text. Bit by bit, with no table.
 * @param text Borrowed characters after `T`.
 * @param size Character count.
 * @return The checksum.
 */
uint32_t routeLineCrc(const char* text, size_t size) noexcept;
/** Check the host's integrity field before anything parses the line: the text after `T` must end in
 * `,K` and eight lowercase hexadecimal digits holding routeLineCrc of every byte before `,K`. A digit
 * corrupted in transit that still parses as another valid plan fails here.
 * @param text Borrowed characters after `T`, integrity field included.
 * @param size Character count, at most ROUTE_LINE.
 * @param body Set to the length of the route text before `,K`; written only on success.
 * @return False when the field is absent, malformed or does not match.
 */
bool checkRouteIntegrity(const char* text, size_t size, size_t& body) noexcept;
/** Parse an integrity-checked record-control body, !dNODE,TRIAL or !rNODE,TRIAL. */
bool parseTrialControl(const char* body, size_t size, char& action, unsigned& node, uint32_t& trial) noexcept;
/** @param kind Route. @return Static lowercase name printed in records; "none" for NONE. */
const char* routeName(RouteKind kind) noexcept;
/** Why a route ended, as printed in its header. Device facts stay in the terminals. */
enum class RouteFailure : uint8_t {
    NONE,          ///< Every planned step completed with success evidence; not a qualification.
    AUTHORIZATION, ///< A one-use grant was refused; that upload was not admitted.
    ADMISSION,     ///< The session or owner refused a step, or a context refused preparation.
    SERVICE,       ///< A terminal other than success; kept, with any uncertainty it carries.
    CORRELATION,   ///< A settled terminal was not the request this route admitted.
    /** Copied traffic or terminals were lost; no further step was admitted, and an active enable or
     * move was withdrawn locally. Never sent anything itself. */
    EVIDENCE_LOSS,
    INVALIDATED,   ///< Reservation, node epoch or firmware progression ended before the next step.
    DEADLINE,      ///< The route cutoff or an operation deadline was reached between steps.
    PREREQUISITE,  ///< A fresh read before any write did not meet the route's stated condition.
    OBSERVATION,   ///< After a write, a fresh read or a nonzero EMCY met a stated stop condition.
    ACTION,        ///< The session's enable, move, velocity or stop ended without its success outcome.
    /** The library refused the enable, move, velocity, home or stop request, or ACKNOWLEDGE_STANDSTILL's
     * acknowledgment; nothing of it was sent. HOME ends here by design. */
    REFUSED,
    ABORTED        ///< Local abort; no stop was sent.
};
/** Local resource sample; the SDK calls behind it live in the firmware entry. */
struct RouteResources {
    uint32_t stackFree = 0;   ///< Least bytes ever free on the owner task's stack.
    uint32_t heapFree = 0;    ///< Internal heap bytes free now.
    uint32_t heapMinimum = 0; ///< Least internal heap bytes ever free.
    uint32_t largestBlock = 0; ///< Largest internal heap block free now: the next session needs one.
    uint32_t txErrors = 0;    ///< Controller TX error counter when sampled.
    uint32_t rxErrors = 0;    ///< Controller RX error counter when sampled.
};
/** Optional sampling, called at admission and at the terminal only. */
struct RouteCallbacks {
    void* context = nullptr; ///< Borrowed for this object's lifetime.
    void (*sample)(void*, RouteResources&) = nullptr; ///< Fills a zeroed sample; bounded, no I/O.
};
/** Optional per-boot admission caps (2026-11-17). Zero turns a cap off, which is the default: admissions are
 * still counted for PONG and the records, and nothing is refused for a count. An application that wants a
 * hard firmware bound, for example an unattended demonstration image, sets one with BenchRoute::setCaps. */
struct RouteCaps {
    uint8_t motionTotal = 0;     ///< Motion admissions per boot, stops counted as above; 0 is off.
    uint8_t motionPerCase = 0;   ///< Motion admissions per route kind and node per boot; 0 is off.
    /** Settings, HOME and VELOCITY_TARGET admissions per route kind and node per boot; 0 is off. SAVE is
     * capped by persistencePerNode instead. */
    uint8_t settingsPerCase = 0;
    /** SAVE and RESTORE admissions (each may write 2300) per node per boot; 0 is off (prompt 61, decision 2). Project
     * policy against unknown flash endurance, never a manufacturer limit; the library keeps no count, and
     * scripts/s2_bench.py sums the saves of every run from its ledger. */
    uint8_t persistencePerNode = 0;
    /** @return Packet 22's attended-campaign caps: 12 motion admissions in all, 3 per route and node, and
     * prompt 61's 4 saves per node. */
    static RouteCaps campaign() noexcept {
        RouteCaps c;
        c.motionTotal = 12;
        c.motionPerCase = 3;
        c.settingsPerCase = 3;
        c.persistencePerNode = 4;
        return c;
    }
};
/** Fixed capacities. */
enum {
    ROUTE_TERMINALS = 128,      ///< Copied owner terminals; a plan that could exceed it is refused.
    ROUTE_TRAFFIC = 448,        ///< Copied wire and controller records; overflow is evidence loss.
    // At 115200 baud the 107-terminal input edit/restore record took 9.5 s to dump.
    // Keep room for both 1 Hz producer heartbeats and separate asynchronous events.
    ROUTE_TAIL = 32,            ///< Bounded diagnostic records copied after the terminal.
    ROUTE_CUTOFF_MS = 60000,    ///< Route cutoff after admission (packet 22: sixty seconds a case).
    ROUTE_RESPONSE_US = MotorControlCAN::DEFAULT_RESPONSE_TIMEOUT_US, ///< Default binding timeout in microseconds.
    ROUTE_TRIGGER_RESPONSE_MINIMUM_US = 100, ///< Least RoutePlan::triggerResponseUs, host policy.
    ROUTE_TRIGGER_RESPONSE_MAXIMUM_US = 250000, ///< Largest explicit trigger experiment override in microseconds.
    ROUTE_OPERATION_US = 5000000, ///< Deadline of one read or write operation, clamped to the cutoff.
    /** RESTORE's longest hold for the backup print before its download (fix round f2), host policy: 21
     * lines of at most 96 bytes, a fraction of a second at the console's rate, with margin. */
    ROUTE_BACKUP_PRINT_US = 2000000,
    /** VELOCITY's final-enable report window, VelocityOptions::enableWindowUs in milliseconds (backlog
     * S17): the attended experiment's chosen budget, about twice the 850 to 880 ms mode 1 lag of
     * 2026-11-09, never a drive timing. */
    ROUTE_VELOCITY_WINDOW_MS = 2000,
    /** VELOCITY's spacing between window cycles, VelocityOptions::enableSpacingUs in milliseconds: the
     * smallest whose six extra cycles let a 12 s run at 5 s intervals fit ROUTE_TERMINALS. */
    ROUTE_VELOCITY_SPACING_MS = 300,
    /** Most extra seven-field cycles the window adds: ROUTE_VELOCITY_WINDOW_MS / ROUTE_VELOCITY_SPACING_MS. */
    ROUTE_VELOCITY_WINDOW_CYCLES = ROUTE_VELOCITY_WINDOW_MS / ROUTE_VELOCITY_SPACING_MS,
    /** CONTROLWORD's most observation cycles after its word, each kept for its own record line. */
    ROUTE_CONTROLWORD_CYCLES = 10,
    /** Longest request text after `T` the firmware collects, integrity field included; a longer one
     * is refused. The longest move line with its field is 220 bytes. */
    ROUTE_LINE = 256
};
/** First grant identity; RawEvidence uses 1000..4029 and ProbeApp reads count from 1. */
constexpr uint32_t ROUTE_GRANT_BASE = 100000;
/** Work of the routes routeNeedsWork names (settings, persistence, velocity, HOME, the limits snapshot, a travel
 * case and a MOVE with an observer node), which the caller places beside BenchRoute's own block, as it places a
 * session: these contexts are too large to add to that block. Written only while such a route runs; nothing in
 * it outlives that route. A route's contexts keep pointers into it until the route ends (a travel case's axis
 * and witness, which the session borrows until its move or velocity ends) and the route's end settles settings
 * and persistence from it, so BenchRoute::detachWork gives it up only with no record held and every attached
 * session idle. What later routes and the console use (the limits snapshot that copyLimits returns, the
 * input-review node, the motion counts) stays in BenchRoute.
 */
struct RouteWork {
    MotorControlCAN::AxisConfig travelAxis; ///< B4 axis and witness remain stationary until its terminal.
    MotorControlCAN::AxisReference travelWitness;
    /** The fresh group read the candidate is built and checked against: SOFT_LIMITS, IO_INPUT_CONFIGURATION
     * DRIVER (SUBDIVISION) or CONTROL (LOOP). HOME: its IO_INPUT_CONFIGURATION read, requestHome's input
     * mapping. */
    MotorControlCAN::LICHUAN_C::DriverContext prior;
    MotorControlCAN::LICHUAN_C::DriverSettingsContext transaction; ///< The one write and its readback.
    /** The session's reservation as the transaction holds it: the owner's sequence, acquired before
     * the prerequisite reads. Unchanged for the whole transaction. */
    MotorControlCAN::LICHUAN_C::AxisReservation live;
    /** The axis binding, which the write's one pre-transmit notice advances to the next configuration
     * epoch; the owner's sequence and the session then follow it. */
    MotorControlCAN::Binding binding;
    MotorControlCAN::LICHUAN_C::DriverObservation limits; ///< Scratch for getDriver.
    MotorControlCAN::LICHUAN_C::IoObservation io;         ///< Scratch for getIo.
    MotorControlCAN::LICHUAN_C::ControlObservation control; ///< LOOP: scratch for getControl.
    MotorControlCAN::LICHUAN_C::InputSettingsSnapshot inputs; ///< INPUT_TRIAL: original and checked current image.
    /** MOVE with an observer: the other node's state reads, on that node's own route and session. HOME:
     * its full state read, kept for requestHome while DRIVER is read after it. */
    MotorControlCAN::LICHUAN_C::ReadContext observer;
    /** VELOCITY: requestVelocity's inputs, built from the line and borrowed for that call only; the
     * session copies them. Here rather than in BenchRoute, whose block is the largest the heap gives. */
    MotorControlCAN::LICHUAN_C::VelocityEvidence velocityEvidence;
    MotorControlCAN::FiniteVelocityRequest velocityRequest; ///< VELOCITY: the rate and duration.
    MotorControlCAN::LICHUAN_C::VelocityProfile velocityProfile; ///< VELOCITY: the native ramps.
    MotorControlCAN::LICHUAN_C::VelocityOptions velocityOptions; ///< VELOCITY: the route's budgets.
    /** HOME: requestHome's inputs, borrowed for that call only. The evidence stays CLOSED. */
    MotorControlCAN::LICHUAN_C::HomeEvidence homeEvidence;
    MotorControlCAN::LICHUAN_C::HomeRequest homeRequest; ///< HOME: the line's method, rates, ramp, offset.
    MotorControlCAN::LICHUAN_C::HomeOptions homeOptions; ///< HOME: the route's budgets.
};
/** Work of SAVE, RESTORE and BACKUP_COMPARE (routeNeedsSaveWork): the command's three prerequisite reads and its
 * context, and the compare's re-read and output. Written only while such a route runs and read while its record
 * is held. The application places it for each such route (placeSaveWork) and gives it back once no record holds
 * it (releaseSaveWork), as RouteWork, so that no other route's memory grows and no block stays behind a route.
 * Each node's backup record and restore flag outlive it in BenchRoute (BenchRoute::backup, restoreEffects). */
struct SaveWork {
    MotorControlCAN::LICHUAN_C::PersistencePrerequisites prior; ///< Identity, STATUS/MONITORS, MOTION_PARAMETERS.
    MotorControlCAN::LICHUAN_C::PersistenceContext persistence; ///< The one save or restore and its terminal.
    PersistenceBackup after;     ///< BACKUP_COMPARE: the re-read, the route's trial its identity.
    BackupComparison comparison; ///< BACKUP_COMPARE: compareBackup's output, valid when the record says so.
    BackupReapply reapply;       ///< BACKUP_COMPARE: prepareBackupReapply's typed candidates; never written.
};
/** One owner terminal, compacted from Completion for the RESULT line. */
struct RouteTerminal {
    uint64_t admittedUs = 0;    ///< Native admission time.
    uint64_t completedUs = 0;   ///< Native terminal time.
    uint32_t operation = 0;     ///< Transfer operation.
    uint32_t request = 0;       ///< Transfer request.
    uint32_t ownerRequest = 0;  ///< Owner result handle generation.
    uint32_t step = 0;          ///< Transfer step.
    uint32_t abortCode = 0;     ///< Raw abort code.
    uint32_t nodeGeneration = 0; ///< Node epoch at admission.
    uint16_t index = 0;         ///< Object index.
    uint8_t subindex = 0;       ///< Object subindex.
    uint8_t direction = 0;      ///< SdoDirection.
    uint8_t outcome = 0;        ///< SdoOutcome.
    uint8_t flags = 0;          ///< Bit0 acknowledged, bit1 effect possible, bit2 uncertain, bit3 cleanup.
    uint8_t size = 0;           ///< Uploaded bytes.
    uint8_t reason = 0;         ///< Owner CompletionReason.
    uint8_t stages = 0;         ///< Stage bits as the RESULT line's st field.
    uint8_t node = 0;           ///< Node of the transfer's channel: a record may hold two.
    uint8_t data[4] = {};       ///< First four uploaded bytes.
};
/** One owner diagnostic other than a terminal, compacted from Diagnostic for the TRAFFIC line. */
struct RouteTraffic {
    uint64_t processedUs = 0; ///< Owner processing time.
    uint64_t receivedUs = 0;  ///< RX capture when exact.
    uint64_t earliestUs = 0;  ///< RX lower bound when bounded.
    uint64_t latestUs = 0;    ///< RX upper bound when bounded.
    uint32_t id = 0;          ///< Frame identifier.
    uint32_t epoch = 0;       ///< Controller epoch.
    uint32_t txRequest = 0;   ///< Local TX identity: SDO request or NMT generation.
    uint32_t txFrame = 0;     ///< Local TX frame number.
    uint8_t data[8] = {};     ///< Frame bytes.
    uint8_t kind = 0;         ///< DiagnosticKind.
    uint8_t dlc = 0;          ///< Wire DLC.
    uint8_t flags = 0;        ///< Bit0 ext, bit1 rtr, bit2 accepted, bit3 exact time, bit4 bounds.
    uint8_t state = 0;        ///< ControllerState or RecoveryOutcome, by kind.
    uint8_t txKind = 0;       ///< TransportTxId kind.
    uint8_t txChannel = 0;    ///< SDO channel of the local TX identity, which names its node; RESYNC: its channel.
    /** RECOVERY: its causes as bits, 1 bus-off, 2 receive lost, 4 TX expired (prompt 55). */
    uint8_t causes = 0;
};
/** Raw values of one fresh state read, kept for the prerequisite check and its summary line. */
struct RouteSnapshot {
    uint8_t blocks = 0;        ///< StateBlock bits present.
    uint8_t errorRegister = 0; ///< 1001.
    uint16_t errorCode = 0;    ///< 603F.
    uint16_t monitor = 0;      ///< 2100.
    uint16_t statusword = 0;   ///< 6041.
    uint8_t mode = 0;          ///< 6061 complete byte.
    int32_t position = 0;      ///< 6064 raw.
    int32_t velocity = 0;      ///< 606C raw.
    uint16_t logicalInputs = 0; ///< 2101 raw, with MONITORS; not printed in the snapshot lines.
};
/** Owned record of one route; only count prefixes are valid. Terminal fields never change after
 * the terminal; tail copies continue until release. */
struct RouteRecord {
    uint8_t pairedNode = 0; ///< Partner address frozen at admission, zero for single-axis routes.
    uint32_t travelRecord = 0; ///< B4 qualification used at preparation; zero if refused before qualification.
    RoutePlan plan;                            ///< Copied host request.
    RouteFailure failure = RouteFailure::NONE; ///< First terminal cause.
    const char* why = "none";                  ///< Static token naming the condition.
    bool terminal = false;                     ///< The route has ended.
    bool evidenceLost = false;                 ///< Traffic or terminal capacity or owner trace lost.
    /** Evidence was lost while an enable or move was active, and this route withdrew it locally
     * through cancelEnable or cancelMove. Nothing was sent because of it, and no stop. */
    bool lossCancel = false;
    bool tailOverflow = false;                 ///< Tail capacity or owner trace lost after terminal.
    bool unsettled = false; ///< The route ended with its own request not settled (firmware failure).
    uint8_t step = 0;       ///< Route step index reached.
    uint8_t motionTotal = 0; ///< Motion admissions this boot, including this one.
    uint8_t caseCount = 0;   ///< Motion admissions of this route and node this boot.
    uint16_t cycles = 0;     ///< Completed observation cycles.
    uint64_t startedUs = 0, completedUs = 0; ///< Admission and terminal times.
    uint64_t maxServiceGapUs = 0;            ///< Largest interval between service calls.
    RouteResources before; ///< Sample at admission.
    RouteResources after;  ///< Sample at the terminal: stackFree is the least ever, so a lower
                           ///< value than before was reached during this route.
    uint32_t dropped = 0;  ///< Lost records, saturating.
    uint8_t admission = 0; ///< BusAdmission of the last refused admission; meaningful for ADMISSION.
    uint8_t terminalCount = 0; ///< Valid terminals.
    uint16_t trafficCount = 0; ///< Valid traffic.
    uint8_t tailCount = 0;     ///< Valid tail.
    RouteTerminal terminals[ROUTE_TERMINALS]; ///< Every owner terminal in publication order.
    RouteTraffic traffic[ROUTE_TRAFFIC];      ///< Every other owner diagnostic in order.
    RouteTraffic tail[ROUTE_TAIL];            ///< Diagnostics after the terminal.
    bool checkPresent = false; ///< A prerequisite check ran on snapshot below.
    bool checkPassed = false;  ///< That check passed.
    bool limitsChecked = false; ///< LIMITS_SNAPSHOT: local input, soft-limit and homing witness checks ran.
    uint8_t softLimitState = 0; ///< LIMITS_SNAPSHOT: numeric LICHUAN_C::SoftLimitState.
    uint8_t limitCheckCode = 0; ///< LIMITS_SNAPSHOT: local guard Err, never a motion admission.
    uint8_t homeCheckCode[4] = {}; ///< LIMITS_SNAPSHOT: input witness Err for methods 17, 18, 24 and 29.
    int32_t homeCheckDetail[4] = {}; ///< LIMITS_SNAPSHOT: input witness detail for each method.
    uint8_t homeSwitchMask[4] = {}; ///< LIMITS_SNAPSHOT: bit n identifies DIn assigned for that method.
    bool inputEdited = false; ///< INPUT_TRIAL: edit matched its full readback.
    bool inputRestored = false; ///< INPUT_TRIAL: baseline restored with matched full readback.
    bool inputNeedsReview = false; ///< INPUT_TRIAL: a possible change not yet verified restored.
    /** RELEASED_QUICK, WORD67 and a relative MOVE read the state twice before their check: the second
     * read has begun, and `first` holds the first. The check judges both. */
    bool firstPresent = false;
    RouteSnapshot first;       ///< The first of the two fresh check reads.
    RouteSnapshot check;       ///< Values the check judged; with two reads, the second.
    /** A paired arming: the first node's checked read, kept when the route moved on to the other node,
     * whose check then fills `check`. */
    bool pairCheckPresent = false;
    RouteSnapshot pairCheck;
    /** Latest successful fresh read of the blocks RouteSnapshot holds. A read of ERROR_HISTORY
     * alone leaves it unchanged. */
    RouteSnapshot last;
    /** READ_HISTORY: the 1003 read succeeded and the library published it; the next two fields hold
     * it. A failed read leaves this false, with its raw terminals in the RESULT lines. */
    bool historyPresent = false;
    uint8_t historyCount = 0; ///< 1003:00 raw, 0..4: the library refuses a larger count.
    uint32_t history[4] = {}; ///< 1003:01.. raw; only the first historyCount entries were read.
    bool statusPresent = false; ///< A library request was refused; the next fields hold it.
    uint8_t statusCode = 0;     ///< Err of that refusal.
    int32_t statusDetail = 0;   ///< Detail of that refusal.
    const char* statusMessage = ""; ///< Static message of that refusal.
    /** POSITION_CHANGE: immutable admission-anchored due time and stop deadline, microseconds. */
    uint64_t changeStopDueUs = 0, changeStopEndUs = 0;
    NmtVelocityRecord velocityNmt; ///< Owned network experiment; never replaces native stop evidence.
    bool velocityNmtOffered = false; ///< Exactly one preparation attempt.
    bool velocityChangeAttempted = false; ///< VELOCITY_CHANGE: one native request attempted, never retried.
    bool velocityChangeAccepted = false; ///< VELOCITY_CHANGE: request admitted, not drive acceptance.
    bool changeTriggerPossible = false; ///< Initial trigger admitted; stop remains required on failure.
    bool changeStarted = false; ///< At least one change write admitted, not drive acceptance.
    uint8_t changeWrites = 0; ///< Acknowledged change writes; raw terminals carry exact outcomes.
    bool enableRequested = false;   ///< requestEnable accepted.
    bool stopRequested = false;     ///< requestStop returned a path other than NONE.
    uint8_t stopRequestKind = 0;    ///< StopKind asked for.
    uint8_t stopPathRequested = 0;  ///< StopPath requestStop returned.
    /** When the enable or stop was requested; an ENABLE route's own stop keeps the enable's time. */
    uint64_t actionRequestedUs = 0;
    bool emcy = false;              ///< A nonzero EMCY of this node was copied.
    uint8_t emcyData[8] = {};       ///< Its bytes.
    bool moveRequested = false;     ///< MOVE: requestMove accepted; AxisSession::moveAction holds it.
    uint8_t movePhases = 0;         ///< MOVE: bit per MovePhase seen at a service turn while active.
    uint64_t moveRequestedUs = 0;   ///< MOVE: when requestMove was accepted.
    uint32_t rearmFollows = 0;      ///< REARM: operation of the acknowledged predecessor it followed.
    uint64_t rearmFollowsUs = 0;    ///< REARM: that predecessor terminal's completion time.
    uint16_t rearmFollowsWord = 0;  ///< REARM: that predecessor's word.
    /** The session's latest acknowledged controlword at admission, whatever it was; none after an MCU
     * restart. RELEASED_QUICK and WORD67 print it and require it unchanged at their first write. */
    bool priorPresent = false;
    uint16_t priorWord = 0;      ///< Its word.
    uint32_t priorOperation = 0; ///< Its operation.
    uint64_t priorUs = 0;        ///< Its terminal's completion time.
    bool targetReadPresent = false; ///< A 607A upload of this record succeeded; targetRead holds the last.
    int32_t targetRead = 0;         ///< That 607A, raw signed.
    /** RELATIVE and a relative MOVE: at admission, this object's own record of the latest acknowledged
     * 607A download on that node, by a POSITION, RELATIVE or MOVE of this boot and node epoch. Absent
     * after any 607A that may have been written unacknowledged. */
    bool commandedKnown = false;
    int32_t commanded = 0;          ///< That 607A: an absolute target, or a displacement when relative.
    uint32_t commandedTrial = 0;    ///< The trial that wrote it.
    bool commandedRelative = false; ///< It was a displacement, with a 005F trigger.
    uint8_t witnessBasis = 0;       ///< Relative MOVE: the witness's basis, 1 ACTUAL or 2 COMMANDED.
    int32_t witnessPosition = 0;    ///< Relative MOVE: the witness's native position.
    /** SETTINGS_2202, IO_DI3, SUBDIVISION and LOOP: the library prepared the candidate; the fields below hold
     * its result. */
    bool settingsPrepared = false;
    /** The candidate equalled the prior readback: the library succeeded with nothing to write, and
     * nothing was sent. */
    bool settingsNoop = false;
    /** SAVE: prepareSave returned OK. The fields after it hold the context's result; its one download's raw
     * terminal is in probeWritten and the fields after that. */
    bool savePrepared = false;
    uint8_t saveState = 0;      ///< PersistenceState at the route's end.
    uint8_t saveOutcome = 0;    ///< Its ReadOutcome.
    uint8_t saveExecution = 0;  ///< Its ActionExecution: the download's, never durability.
    uint8_t saveAttempts = 0;   ///< 0 before a possible TX, 1 after; never more.
    uint8_t saveGuardsOff = 0;  ///< PersistenceContext::guardsOff: the records the save ran without.
    bool saveUncertain = false; ///< Its effect is unconfirmed, as after a refused or lost reply.
    /** SAVE: the 2300 reads, 0 before the download and 1 after its acknowledgement; false when not held. */
    bool save2300Present[2] = {};
    uint16_t save2300[2] = {}; ///< SAVE: the raw 2300 values of those reads, never completion evidence.
    uint32_t backupRecord = 0;     ///< RESTORE: the backup's recordId (the trial), 0 when none was started.
    uint8_t backupFields = 0;      ///< RESTORE: its fieldCount.
    uint16_t backupGroups = 0;     ///< RESTORE: its groupsRead.
    uint16_t backupUnknownGroups = 0; ///< RESTORE: its groupsUnknown.
    uint8_t backupUnknown = 0;     ///< RESTORE: its unknown scope bits.
    bool backupComplete = false;   ///< RESTORE: its complete flag, always false.
    /** RESTORE: the application reported every backup line queued and drained before the download. */
    bool backupPrinted = false;
    uint64_t backupPrintedUs = 0;  ///< RESTORE: the time it reported that, 0 when not printed.
    /** BACKUP_COMPARE: compareBackup and prepareBackupReapply succeeded; SaveWork holds their output. */
    bool compared = false;
    uint32_t compareBackupRecord = 0; ///< BACKUP_COMPARE: the compared backup's recordId, 0 when none.
    uint8_t settingsState = 0;      ///< SettingsState at the record's end.
    uint8_t settingsOutcome = 0;    ///< ReadOutcome at the record's end.
    uint16_t settingsChanged = 0;   ///< Fields the candidate changed, by group position.
    uint16_t settingsConfirmed = 0; ///< Of those, the writes acknowledged.
    bool settingsEffects = false;   ///< A write may have reached the drive.
    bool settingsUncertain = false; ///< An effect is unconfirmed.
    uint32_t configurationBefore = 0; ///< The binding's configuration epoch before the transaction.
    uint32_t configurationAfter = 0;  ///< After it: one more once a write may have left.
    /** The owner's reservation and the session follow configurationAfter: later routes on this node
     * read at the new epoch. */
    bool configurationFollowed = false;
    /** Raw group values, 0 the prior read and 1 the matched readback; present only when published.
     * SUBDIVISION: the same two facts; its DRIVER values are in driverPresent and the fields after it. LOOP:
     * the same; its CONTROL values are in controlPresent and the fields after it. */
    bool groupPresent[BENCH_ROUTE_SLOTS] = {};
    uint16_t limitSelector[BENCH_ROUTE_SLOTS] = {}; ///< SETTINGS_2202: 2202.
    uint16_t limitEntries[BENCH_ROUTE_SLOTS] = {};  ///< SETTINGS_2202: 607D:00, raw as read (two bytes, MEASURED_U16).
    int32_t limitMinimum[BENCH_ROUTE_SLOTS] = {};   ///< SETTINGS_2202: 607D:01.
    int32_t limitMaximum[BENCH_ROUTE_SLOTS] = {};   ///< SETTINGS_2202: 607D:02.
    uint16_t ioEntries[BENCH_ROUTE_SLOTS] = {};     ///< IO_DI3: 2400:00.
    uint16_t ioPolarity[BENCH_ROUTE_SLOTS] = {};    ///< IO_DI3: 2400:01, every bit.
    uint16_t ioFunctions[BENCH_ROUTE_SLOTS][7] = {};    ///< IO_DI3: 2400:02..08, DI0..6 raw.
    /** IO_DI3: one fresh MONITORS and INPUTS read after the readback; the next two fields hold it. */
    bool inputsPresent = false;
    uint16_t logicalInputs = 0; ///< 2101 raw.
    uint32_t digitalInputs = 0; ///< 60FD raw.
    /** MOVE with an observer: its check read was judged (observerPassed), and why it failed. */
    bool observerChecked = false;
    bool observerPassed = false;       ///< The observer read stationary before the move.
    const char* observerWhy = "none";  ///< Static token of the observer check, or why observing stopped.
    uint16_t observerCycles = 0;       ///< Complete observer cycles while the move or its stop ran.
    bool observerStopped = false;      ///< Observing ended early: a failed read, an EMCY or the cutoff.
    /** A cycle read 606C nonzero, 2100 running, or a 6064 other than the check's: a report, not a judgment. */
    bool observerMoved = false;
    int32_t observerMinimum = 0, observerMaximum = 0; ///< Least and greatest 6064 of the cycles.
    int32_t observerVelocity = 0;      ///< Largest magnitude of 606C in the cycles.
    uint16_t observerMonitors = 0;     ///< 2100 of every cycle, combined with OR.
    bool observerEmcy = false;         ///< A nonzero EMCY of the observer node was copied.
    uint8_t observerEmcyData[8] = {};  ///< Its bytes.
    RouteSnapshot observerCheck;       ///< The observer's check read.
    RouteSnapshot observerLast;        ///< Its latest complete cycle.
    /** Copied RX frames per node, 1 and 2, and those the owner's dispatch did not accept. */
    uint16_t nodeRx[BENCH_ROUTE_SLOTS] = {}, nodeUnmatched[BENCH_ROUTE_SLOTS] = {};
    /** The owner's whole-interface counters at admission and at the terminal: rxDropped,
     * unmatchedFrames and rxLost. A dropped frame has no node. */
    uint32_t droppedBefore = 0, droppedAfter = 0, unmatchedBefore = 0, unmatchedAfter = 0;
    uint32_t lostBefore = 0, lostAfter = 0;
    /** COUNTER_ZERO and CLEAR_ALARM: requestCounterZero or requestClearAlarm accepted;
     * AxisSession::clearAction holds it. */
    bool clearRequested = false;
    /** MODE_ONE and MODE_THREE: requestModeSelect accepted; AxisSession::clearAction holds it, and the record
     * prints TRIAL_MODE. */
    bool modeRequested = false;
    /** RELEASE: requestRelease accepted; AxisSession::clearAction holds it, and the record prints
     * TRIAL_RELEASE. */
    bool releaseRequested = false;
    bool releaseLoopPresent = false; ///< RELEASE: the CONTROL read gave a 2500 for the table's row 2.
    uint16_t releaseLoop = 0;        ///< RELEASE: that 2500, raw.
    /** VELOCITY: requestVelocity accepted; AxisSession::velocityAction holds it, and the stop it asked for
     * at its due time is the session's stopAction of the plan's kind. */
    bool velocityRequested = false;
    uint64_t velocityRequestedUs = 0; ///< VELOCITY: when requestVelocity was accepted.
    /** ACKNOWLEDGE_STANDSTILL: the session's fences when its check passed and after the acknowledgment, bit 0
     * moveFenced, bit 1 velocityNeedsStop, bit 2 homeNeedsStop, bit 3 faultBlocked; standstillAcknowledged is
     * the session's result. Before the check passed, standstillBefore and standstillAfter stay 0xff. */
    uint8_t standstillBefore = 0xff, standstillAfter = 0xff;
    /** ACKNOWLEDGE_STANDSTILL: acknowledgeStandstill returned true, after acknowledgeFaultCleared did when the
     * plan's acknowledgeFault asked for it. */
    bool standstillAcknowledged = false;
    /** HOME: the identity read was published and the IO_INPUT_CONFIGURATION group (groupPresent[0],
     * ioEntries[0], ioPolarity[0], ioFunctions[0]) and the full read (last) are held. */
    bool homeIdentity = false;
    bool homeDriverPresent = false; ///< HOME: the DRIVER group was published; the next two fields hold it.
    uint16_t homeDirection = 0;     ///< HOME: 2200 raw.
    uint16_t homeSubdivision = 0;   ///< HOME: 2201 raw.
    /** HOME: requestHome returned OK. It cannot with the closed gate; the route then withdraws it at once,
     * before any service could admit its first write. */
    bool homeAdmitted = false;
    /** VELOCITY_TARGET: the 60FF download's terminal settled; SUBDIVISION: the transaction's 2201 download's
     * terminal settled; LOOP: its 2500 download's; CONTROLWORD: its one 6040 download's terminal settled. The
     * next four fields hold it, raw. */
    bool probeWritten = false;
    uint8_t probeOutcome = 0;       ///< Its SdoOutcome.
    bool probeAcknowledged = false; ///< The server acknowledged the download.
    bool probeUncertain = false;    ///< Its effect is unconfirmed, as after a lost reply.
    uint32_t probeAbort = 0;        ///< Its raw abort code, 0 without one.
    /** VELOCITY_TARGET: the 60FF upload after the acknowledged download succeeded; the next two fields
     * hold it raw. */
    bool probeReadPresent = false;
    uint8_t probeSize = 0;          ///< Uploaded byte count.
    uint8_t probeRead[4] = {};      ///< The uploaded bytes as on the wire, least significant first.
    /** VELOCITY_TARGET: 0 no full read after the readback was judged, 1 it reported the check's
     * standstill, 2 it did not. */
    uint8_t probeAfter = 0;
    /** SUBDIVISION: 2200 and 2201 raw. 0 the prior DRIVER read, through getDriver; 1 the transaction's
     * readback uploads as their terminals delivered them, whatever the library then judged, so a value
     * the drive stored differently stays on record; 2 the fresh DRIVER read after the transaction, through
     * getDriver. driverPresent names the entries that hold both values. */
    bool driverPresent[3] = {};
    uint16_t driverDirection[3] = {};   ///< SUBDIVISION: 2200 of each entry; never written.
    uint16_t driverSubdivision[3] = {}; ///< SUBDIVISION: 2201 of each entry.
    uint8_t driverReadback = 0;         ///< SUBDIVISION: entry 1's uploads held, bit 0 2200 and bit 1 2201.
    /** LOOP: 2500 and 2501 raw, entries as for SUBDIVISION's: 0 the prior CONTROL read, through getControl; 1
     * the transaction's readback uploads as their terminals delivered them, whatever the library then judged;
     * 2 the fresh CONTROL read after the transaction. controlPresent names the entries that hold both. */
    bool controlPresent[3] = {};
    uint16_t controlLoop[3] = {};    ///< LOOP: 2500 of each entry, including an undocumented word.
    uint16_t controlEncoder[3] = {}; ///< LOOP: 2501 of each entry; never written.
    uint8_t controlReadback = 0;     ///< LOOP: entry 1's uploads held, bit 0 2500 and bit 1 2501.
    /** CONTROLWORD: each completed observation cycle's STATUS, MONITORS and FEEDBACK read, in order; `cycles`
     * holds the count. */
    RouteSnapshot controlCycles[ROUTE_CONTROLWORD_CYCLES];
    uint64_t controlCycleUs[ROUTE_CONTROLWORD_CYCLES] = {}; ///< CONTROLWORD: owner time each cycle's read completed.
    /** CONTROLWORD: the first read after the word that reported 6041 bit 1 or 2 or 606C nonzero, which ended
     * the route: 1..cycles an observation cycle, cycles + 1 the final full read; 0 none. */
    uint8_t controlMarked = 0;
    bool controlEnabled = false; ///< CONTROLWORD: that read reported 6041 bit 1 (switched on) or bit 2 (enabled).
    bool controlMoving = false;  ///< CONTROLWORD: that read reported 606C nonzero.
};
/** BenchRoute::kept bits: facts that refuse later work and survive closeSessions. */
enum SessionKept : uint8_t {
    KEPT_MOVE_FENCE = 1,     ///< AxisSession::moveFenced: a trigger may have moved without an observed completion.
    KEPT_CLEAR_BLOCK = 2,    ///< AxisSession::clearBlocked: a clear's value 1 may still be held.
    KEPT_FAULT_BLOCK = 4,    ///< AxisSession::faultBlocked: work was withdrawn for a drive fault.
    KEPT_VELOCITY_STOP = 8,  ///< AxisSession::velocityNeedsStop.
    KEPT_HOME_STOP = 16,     ///< AxisSession::homeNeedsStop.
    /** AxisSession::motionHistoryWritten: the enable stays refused. Bit 64, a 6060 write admitted by this
     * object, refused MODE_ONE until prompt 57 replaced that rule with the library's fresh check; it is no
     * longer reported. */
    KEPT_WRITTEN = 32
};
class BenchRoute;
/** A successful arming record's acquisition (isArming), as BenchRoute::armed publishes it. The
 * pointers name the route's own read storage: valid until the next route begins, which ends armed(). */
struct RouteArming {
    RoutePlan plan;                                           ///< The arming line, copied at its terminal.
    const MotorControlCAN::LICHUAN_C::ReadContext* state = nullptr; ///< The checked full read (the second, if two).
    const MotorControlCAN::LICHUAN_C::IdentityObservation* identity = nullptr; ///< The checked identity read.
    int32_t position = 0;    ///< 6064 of the checked read, raw.
    uint64_t feedbackUs = 0; ///< Earliest bound of that read's 6064 and 606C.
};
/** Format the console reply to the bench's session close (`x`), with its newline:
 * `SESSIONS closed node1=.. node2=.. kept1=.. kept2=.. motion=..; ...` or
 * `SESSIONS refused reason=.. node1=.. node2=..; ...`.
 * @param route The route object, or null when none exists yet (no route ran this boot).
 * @param refusal Null for a close, else the refusal token.
 * @param closed closeSessions's mask.
 * @param output Destination. @param size Its capacity; 192 bytes hold every line.
 * @return False when the line does not fit; output is then empty when size is nonzero.
 */
bool formatSessionsLine(const BenchRoute* route, const char* refusal, uint8_t closed, char* output,
                        size_t size) noexcept;
/** Board-supplied B4 qualification. The reviewed record must demonstrate that raw 6064 is
 * the absolute command coordinate, including sign, zero and enable-time counter changes,
 * for this binding, firmware, subdivision and boot. It also supplies measured service budgets. */
struct TravelQualification {
    MotorControlCAN::LICHUAN_C::ReadTarget target;
    MotorControlCAN::LICHUAN_C::IdentityValues firmware;
    MotorControlCAN::UnitScale commandStepsPerTurn;
    uint32_t record = 0, subdivision = 0;
    uint64_t qualifiedUs = 0, expiresUs = 0;
    uint32_t responseUs = 0;
};
/** Immutable terminal rows retained for a wire address after another node takes the execution arena. */
struct BenchTrialRows {
    unsigned node = 0, terminalCount = 0, trafficCount = 0, tailCount = 0;
    uint32_t trial = 0;
    bool tailOverflow = false, evidenceLost = false;
    const RouteTerminal* terminals = nullptr;
    const RouteTraffic* traffic = nullptr;
    const RouteTraffic* tail = nullptr;
};
/** Compact terminal evidence. Header and summary text plus only the occupied binary rows are stored.
 * A failed transfer preserves the live record. The caller supplies and releases storage explicitly. */
struct BenchTrialArchive {
    BenchTrialRows rows;
    const char* prefix = nullptr;
    unsigned prefixCount = 0;
    size_t bytes = 0;
    void* memory = nullptr;
    /** Copy one complete line into out. Set last on the END record. Return false past the end. */
    bool formatLine(unsigned cursor, char* out, size_t size, bool* last = nullptr) const noexcept;
    /** Release the archive using the allocator that supplied its storage. */
    void release(const BenchAllocator& allocator) noexcept;
};
/** One attended route at a time over borrowed sessions. Large and stationary; uses caller-owned execution storage.
 * The caller places it, attaches one session per node before that node's first route, services the
 * firmware and then this object each turn, and prints records with formatLine.
 */
class BenchRoute {
  public:
    /** Borrow stationary resources; construction does nothing else.
     * @param firmware Assembly whose application and owner carry every route.
     * @param services That assembly's service store, with routes the caller configured.
     * @param callbacks Optional resource sampling.
     * @param storage Caller-owned live record, or null until bindRecordStorage. Storage stays
     * stationary while active or retained; collector history and sessions remain in this object.
     */
    BenchRoute(FirmwareProbe& firmware, MotorControlCAN::CANOPEN::SdoClient& services,
               const RouteCallbacks& callbacks, RouteRecord* storage) noexcept;
    /** Return optional export storage to its allocator. */
    ~BenchRoute();
    /** Bind or detach an idle caller-owned record without constructing or destroying it.
     * @param storage Live record object, or null to detach; must not overlap this collector.
     * @return False unchanged while any record is held or for overlap; the same pointer succeeds.
     * Null storage refuses begin with "memory" and leaves service idle. */
    bool bindRecordStorage(RouteRecord* storage) noexcept;
    BenchRoute(const BenchRoute&) = delete;            ///< Holds live evidence and borrowed sessions.
    BenchRoute& operator=(const BenchRoute&) = delete; ///< Holds live evidence and borrowed sessions.
    /** Attach the stationary session of one node; it is opened on that node's first route.
     * @param node Node 1 or 2.
     * @param session Closed session on this firmware's owner, outliving this object.
     * @return False when the node is invalid or already has one.
     */
    bool attach(unsigned node, AxisSession& session) noexcept;
    /** Forward each consumed owner diagnostic copy to the shared console on the same task. */
    void setDiagnosticTap(void* context, void (*tap)(void*, const MotorControlCANOwner::Diagnostic&)) noexcept {
        tapContext_ = context;
        tap_ = tap;
    }
    /** @return Adapter slot for this wire address, or UINT8_MAX when absent. */
    uint8_t slotFor(unsigned node) const noexcept { return uint8_t(firmware_.nodes().slotFor(node)); }
    /** @return The sole other enabled controlled wire address, or zero when absent or ambiguous. */
    uint8_t pairNode(unsigned node) const noexcept;
    /** @param node Attached wire address. @return Its shared operator hold. */
    EnableFaultHold& enableFaultHold(unsigned node) noexcept { return holds_[slotFor(node)]; }
    /** Attach RouteWork storage before a route that routeNeedsWork names. It stays attached until detachWork.
     * @param work Borrowed until detachWork returns it or this object ends; written only while such a route runs.
     * @return False when one is already attached or the block overlaps the bound record storage.
     */
    bool attachWork(RouteWork& work) noexcept;
    /** Detach the RouteWork block so that the caller can free it, at a point where nothing can reference it: no
     * record is held (none admitted yet, or the last one released) and no attached session is busy, since a
     * session borrows a travel case's axis and witness in the block until its move or velocity ends. Call it on
     * the task that services this object. Sends nothing; copyLimits and every other retained fact are unchanged.
     * @return The detached block, no longer referenced here; null with nothing changed when none is attached,
     * while a record is held or while an attached session is busy.
     */
    RouteWork* detachWork() noexcept;
    /** Attach SaveWork storage before a route that routeNeedsSaveWork names; such a route is refused as "memory"
     * without it. It stays attached until detachSaveWork.
     * @param work Borrowed until detachSaveWork returns it or this object ends; written only while such a route
     * runs. @return False when one is already attached or the block overlaps the bound record storage.
     */
    bool attachSaveWork(SaveWork& work) noexcept;
    /** Detach the SaveWork block so that the caller can free it, at the point detachWork uses: no record is held
     * and no attached session is busy. Every use of the block runs while a record is held; the backup records and
     * restore flags stay here. Sends nothing.
     * @return The detached block, no longer referenced here; null with nothing changed when none is attached,
     * while a record is held or while an attached session is busy.
     */
    SaveWork* detachSaveWork() noexcept;
    /** @return True while a SaveWork block is attached. */
    bool saveWorkAttached() const noexcept { return save_ != nullptr; }
    /** This node's backup record (prompt 61), written by its RESTORE routes and compared by BACKUP_COMPARE. It
     * lives here, not in SaveWork, so that giving that block back keeps it. A changed binding of the node sets its
     * recordId to 0, so that no compare or restore uses it again. @param node Node 1 or 2. @return The record
     * (recordId 0 when none is current), or null for another node. */
    const PersistenceBackup* backup(unsigned node) const noexcept {
        return slotFor(node) < BENCH_ROUTE_SLOTS ? &backups_[slotFor(node)] : nullptr;
    }
    /** @param node Node 1 or 2. @return True once a RESTORE of this node may have taken effect, or its download
     * was still out at its end: begin then refuses ("backup") a RESTORE without RoutePlan::replaceBackup (fix
     * round f2). Cleared with the node's backup. */
    bool restoreEffects(unsigned node) const noexcept {
        return slotFor(node) < BENCH_ROUTE_SLOTS && restoreEffects_[slotFor(node)];
    }
    /** @return Whether RouteWork storage is attached. */
    bool workAttached() const noexcept { return work_ != nullptr; }
    /** @param node Node 1 or 2. @return Whether that node has a session attached. */
    bool attached(unsigned node) const noexcept {
        return slotFor(node) < BENCH_ROUTE_SLOTS && sessions_[slotFor(node)] != nullptr;
    }
    /** @param node Node 1 or 2. @return The attached session, or null. */
    const AxisSession* session(unsigned node) const noexcept {
        return attached(node) ? sessions_[slotFor(node)] : nullptr;
    }
    /** Admit one route. Sends nothing during this call.
     * @param plan Copied request; routePlanValid judges it again, however it was built.
     * @param nowUs Owner time, at least its last time.
     * @return Null when admitted; otherwise a static refusal token ("plan" for a plan routePlanValid
     * refuses), with nothing changed except that a session opened here with a current reservation stays
     * open. For the plan's node, and for a MOVE's observer node or a paired arming's other node with the
     * prefix "observer-" or "pair-": "unresolved" while that node's route is unresolved, before its
     * session is opened; "reservation" when its session was already open and no longer holds a current
     * owner reservation, as after a reopening of the route (closeSessions, `x`, ends it). A session
     * opened here that gets no current reservation is closed again and refused "session" ("observer",
     * "pair"), as a session that cannot open or is busy is.
     */
    const char* begin(const RoutePlan& plan, uint64_t nowUs) noexcept;
    /** One turn after the firmware's: copy diagnostics, settle, check, admit at most one step.
     * @param nowUs Owner time; an earlier value is ignored for this turn.
     */
    void service(uint64_t nowUs) noexcept;
    /** Withdraw the active route locally. Sends no stop. A request on its way settles first; an
     * active enable or move is withdrawn through AxisSession::cancelEnable or cancelMove.
     * @param nowUs Owner time.
     * @return Null when the route will end, ABORTED unless an EMCY or lost evidence already decided
     * its failure; otherwise a static refusal token. A stop in progress refuses: it settles by itself.
     */
    const char* abort(uint64_t nowUs) noexcept;
    /** Release a terminal record once local TX has retired. Sessions stay open.
     * @return False while active, with nothing retained, or while local TX is outstanding.
     */
    bool release() noexcept;
    /** Close every open, idle route session (backlog S15), so that its owner reservation returns and
     * the K and H records, or the raw and PDO experiments, can reserve that node again in this boot.
     * Sends nothing and changes nothing on a drive: AxisSession::close only, which releases the
     * reservation the session took. It is not a stop, release or disable. Each closed session drops
     * its latest controlword; a later route reopens the same session object, so its fences and
     * write history refuse as before, and this object's trial identity, caps and counters stay.
     * @param closed Set to the nodes this call closed, bit 0 node 1 and bit 1 node 2; zero on every
     * refusal but "owner".
     * @return Null when every open session closed, or none was open. Otherwise a static token, with
     * nothing closed: "record" while a route record is held, active or terminal and unreleased;
     * "state" while the firmware's own read is active or its request unreleased; "busy" while a
     * session has a stop, enable, move, velocity, home or clear in progress, an admitted request or
     * an unread result, or its node's local TX has not retired; "configuration" while a counter
     * clear's or home's move of the owner to its new configuration epoch is still owed, which
     * AxisSession::close would drop; "stop" while AxisSession::closeDropsStopEvidence holds: the
     * session's latest acknowledged controlword is one a regular stop can follow (000F, 001F, 003F,
     * 005F, 007F or 010F), which a close would drop, leaving only the best-effort stop until an MCU
     * restart (backlog S34). A stop that leaves 000B, or a release, ends it. "owner" if the owner
     * refused a release after the checks; closed then names the sessions already closed.
     */
    const char* closeSessions(uint8_t& closed) noexcept;
    /** What a session object and this object keep for a node across close and reopen, as SessionKept
     * bits: the facts that refuse later work.
     * @param node 1 or 2. @return Zero for an invalid node or one with no session attached.
     */
    uint8_t kept(unsigned node) const noexcept;
    /** @return Borrowed record from admission until release, or null. */
    const RouteRecord* record() const noexcept { return occupied_ ? record_ : nullptr; }
    /** @return True from admission until the terminal. */
    bool active() const noexcept { return occupied_ && !record_->terminal; }
    /** Authorize only an exact pending download of this route or an attached session.
     * Calls the session preflight and required settings notice once at owner handoff.
     * @param sequence Reservation identity. @param transfer Complete pending work.
     * @param now Supplied owner time. @return False for unmatched or withdrawn work.
     */
    bool preflight(MotorControlCANOwner::SequenceId sequence,
                   const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t now) noexcept;
    /** @return Motion admissions this boot, the shared console's included. */
    uint8_t motionAdmissions() const noexcept { return motionTotal_; }
    /** @return Nonzero node whose input trial needs review before further bench work. */
    uint8_t inputReviewNode() const noexcept { return inputRecoveryNode_; }
    /** While a DI edit needs review, allow explicit stops and a read-only snapshot of that node. */
    bool inputReviewAllows(const RoutePlan& plan) const noexcept {
        return !inputRecoveryNode_ || plan.kind == RouteKind::STOP ||
               (plan.kind == RouteKind::LIMITS_SNAPSHOT && plan.node == inputRecoveryNode_);
    }
    /** Retain compact observed input mapping and drive limits at their original epoch and time.
     * @param node Fixture node 1 or 2.
     * @param assignment Checked input configuration projection.
     * @param soft Checked SOFT_LIMITS projection. Inputs are copied.
     * @return True only for the current target and acquisition, with neither window
     * predating the last refresh start or crossing a drain. Motion still checks age.
     */
    bool rememberLimits(unsigned node, const MotorControlCAN::LICHUAN_C::StopInputAssignment& assignment,
                        const MotorControlCAN::LICHUAN_C::SoftLimitObservation& soft) noexcept;
    /** @param node Fixture node 1 or 2. @param assignment Copied input mapping projection.
     * @param soft Copied soft-limit projection. Both retain acquisition times and epochs.
     * @return True for a snapshot of the current route since its last reopening.
     * A pending or failed replacement leaves no usable snapshot for that lane.
     * On failure both outputs stay unchanged. Callers still check age and effective levels. */
    bool copyLimits(unsigned node, MotorControlCAN::LICHUAN_C::StopInputAssignment& assignment,
                    MotorControlCAN::LICHUAN_C::SoftLimitObservation& soft) const noexcept;
    /** Supply a reviewed fixture record in stationary board storage. The current stock fixture
     * has no record. There is no serial setter.
     * @param record Borrowed until removed, null removes it. @return False while a record is held. */
    bool setTravelQualification(const TravelQualification* record) noexcept {
        if (occupied_)
            return false;
        travel_ = record;
        return true;
    }
    /** Set the optional per-boot caps (RouteCaps; all off by default). Counts made so far stay and are judged
     * against the new caps from the next admission on. @param caps Copied. */
    void setCaps(const RouteCaps& caps) noexcept { caps_ = caps; }
    /** @return The caps in force. */
    const RouteCaps& caps() const noexcept { return caps_; }
    /** @param node 1..BENCH_ROUTE_SLOTS. @return SAVE and RESTORE admissions on that node this boot; 0 for another. */
    uint8_t persistenceAdmissions(uint8_t node) const noexcept {
        return slotFor(node) < BENCH_ROUTE_SLOTS ? persistence_[slotFor(node)] : 0;
    }
    /** The last route's arming, while nothing has replaced its reads.
     * @param output Set on true. @return True after a successful arming terminal (isArming), until
     * the next admitted route or a closeSessions that closed a session. Sends nothing. */
    bool armed(RouteArming& output) const noexcept;
    /** A paired arming's two acquisitions, while nothing has replaced their reads (as armed).
     * @param first The line's node: the read kept when the route moved on, in this object's pair scratch.
     * @param second The other node: the route's own read storage, as armed() names it.
     * Each output's plan is the single arming of its node (ARM_MOVE or ARM_VELOCITY, that node, that
     * node's reviewed start position), so the console arms each axis exactly as from TY or TB.
     * @return True after a successful paired arming terminal; armed() is false for it. Sends nothing. */
    bool armedPair(RouteArming& first, RouteArming& second) const noexcept;
    /** Whether the per-boot motion caps admit one console motion of this kind on this node, as begin judges
     * a route of that kind: a velocity counts its own stop against STOP as well.
     * @param node 1 or 2. @param kind MOVE, VELOCITY, ENABLE, COUNTER_ZERO or CLEAR_ALARM.
     * @return False for anything else or over a cap. */
    bool consoleMotionAllowed(unsigned node, RouteKind kind) const noexcept;
    /** Count one admitted console motion of this kind, as begin counts a route; a console STOP is counted
     * too, saturating, and never refused. @param node 1 or 2. @param kind As above, or STOP. */
    void countConsoleMotion(unsigned node, RouteKind kind) noexcept;
    /** Seal the addressed terminal's printable summaries, tail and loss counters on the first dump.
     * Later diagnostics still reach the owner, tap and input recovery checks. Normally uses the
     * unused traffic suffix. A full record may borrow the allocator for additional summary storage
     * until release. A refusal preserves the record and starts no dump. */
    bool sealExport(unsigned node, uint32_t trial, const BenchAllocator& allocator) noexcept;
    /** Extra heap bytes holding this node's sealed summaries. Zero when the shared arena suffices. */
    size_t exportStorageBytes(unsigned node) const noexcept {
        return occupied_ && summaryStorage_ && record_->plan.node == node ? frozenBytes_ : 0;
    }
    /** Preserve a settled record in the caller's archive and free the execution arena for another row. */
    bool archive(BenchTrialArchive& output, const BenchAllocator& allocator) noexcept;
    /** A slot may be edited only after dependent bench evidence and uncertainty are settled. */
    bool rowIdle(unsigned slot) const noexcept;
    /** Format one line of the terminal record: header, summaries, RESULT, TRAFFIC, TAIL, END.
     * @param cursor Zero-based line index.
     * @param output Destination.
     * @param size Its capacity, at least 256 bytes for every line to fit.
     * @param lastLine Optional output, true only for a successfully formatted END.
     * Reset false on failure. Stop a dump after that whole line queues successfully;
     * before an addressed dump seals the export, RX can grow the tail and move the END index.
     * @return False past the END line or before the terminal; output is then untouched.
     */
    bool formatLine(unsigned cursor, char* output, size_t size, bool* lastLine = nullptr) const noexcept;
    /** RESTORE (fix round f2): true while the route holds before its download until the backup is printed.
     * Print formatBackupLine's lines in order, then call noteBackupPrinted once the output has drained. */
    bool backupPrintPending() const noexcept;
    /** Format one backup line: cursor 0 is TRIAL_BACKUP_VALUES (trial, node, record, fields, groups), then
     * one BACKUP_FIELD per recorded field (index, subindex, raw bits, BackupWrite).
     * @param cursor Zero-based line index. @param output Destination. @param size At least 128 bytes.
     * @param lastLine Optional output, true only for the last field's line; reset false on failure.
     * @return True only for a complete line. No pending print, an invalid cursor or a short buffer
     * leaves output untouched. A formatting error clears the output string.
     */
    bool formatBackupLine(unsigned cursor, char* output, size_t size, bool* lastLine = nullptr) const noexcept;
    /** RESTORE: the application states that every formatBackupLine line was queued and has left its output
     * queue. Ignored unless a print is pending. @param nowUs Its time, kept in the record. */
    void noteBackupPrinted(uint64_t nowUs) noexcept;

  private:
    enum StepKind : uint8_t {
        STEP_STATE, STEP_GROUP, STEP_TUNING, STEP_SINGLE, STEP_CHECK_MODE, STEP_CHECK_POSITION,
        STEP_MODE_WRITE, STEP_ENABLE, STEP_STOP, STEP_POSITION_WRITES, STEP_OBSERVE, STEP_END,
        STEP_IDENTITY, STEP_CHECK_REARM, STEP_WORD_WRITE, STEP_CHECK_MOVE, STEP_MOVE,
        STEP_SECOND,         ///< A second fresh state read; the first is kept in RouteRecord::first.
        STEP_CHECK_RELEASED, ///< RELEASED_QUICK's and WORD67's check of both reads.
        STEP_PRIOR,          ///< A group read kept in RouteWork::prior.
        STEP_SETTINGS,       ///< The settings candidate, its write and readback.
        STEP_OBSERVER_CHECK, ///< MOVE: the observer node's fresh read and stationary check.
        STEP_CHECK_ALARM,    ///< CLEAR_ALARM: the fresh read must report the alarm.
        STEP_CLEAR,          ///< COUNTER_ZERO and CLEAR_ALARM: the session's clear request.
        STEP_CHECK_MODE_THREE, ///< MODE_THREE's check of both reads: released, stationary, mode 0 or 1.
        STEP_CHECK_VELOCITY, ///< VELOCITY's check: released and stationary in mode 3.
        STEP_VELOCITY,       ///< VELOCITY: the session's velocity request.
        STEP_HOME_STATE,     ///< HOME: a full state read kept in RouteWork::observer.
        STEP_HOME,           ///< HOME: the session's home request, refused before any write.
        STEP_CHECK_TARGET,   ///< VELOCITY_TARGET's check of both reads: released standstill in mode 3.
        STEP_TARGET_WRITE,   ///< VELOCITY_TARGET: the one 60FF download.
        STEP_CHECK_TARGET_AFTER, ///< VELOCITY_TARGET: the read after the readback against the check.
        STEP_CHECK_WITNESS, ///< ARM_WITNESS's check of both reads: stationary, idle or released, at the reviewed 6064.
        STEP_CHECK_CONTROLWORD, ///< CONTROLWORD's admission check of its fresh full read.
        STEP_CHANGE_FALL, ///< POSITION_CHANGE: the explicitly measured 000F falling edge.
        STEP_CHANGE_WRITES, ///< POSITION_CHANGE: the selected one-shot native change.
        STEP_CHECK_MODE_PROBE, ///< MODE_PROBE: two released, non-enabled stationary reads.
        STEP_CHECK_CONTROLWORD_AFTER, ///< CONTROLWORD: the final full read's switched-on, enabled or 606C mark.
        /** A paired arming: keep the first node's checked reads, then run the same steps on the other node. */
        STEP_PAIR_NEXT,
        STEP_MODE_SELECT, ///< MODE_ONE and MODE_THREE: the session's typed mode select request.
        STEP_SAVE,        ///< SAVE: prepareSave from SaveWork's reads, its one 2300 download and its terminal.
        STEP_RELEASE,     ///< RELEASE: the session's release request from the measured table.
        STEP_COMPARE,     ///< BACKUP_COMPARE: compareBackup and prepareBackupReapply; no I/O.
        STEP_CHECK_LIMITS, ///< LIMITS_SNAPSHOT: evaluate acquired evidence locally without admitting any work.
        STEP_INPUT_BASE, ///< INPUT_TRIAL: fresh stopped state at the original 2400 image.
        STEP_INPUT_POLL, ///< INPUT_TRIAL: one scheduled sample with effective 2101 and raw 60FD.
        STEP_INPUT_STATE, ///< INPUT_TRIAL: immediate state and input read before or after restore.
        /** ACKNOWLEDGE_STANDSTILL: checkStandstill on both reads, then the session's two-read acknowledgment. */
        STEP_ACKNOWLEDGE
    };
    struct Step {
        uint8_t kind;
        uint8_t arg;
    };
    // RX precedes TX within an owner turn, before the route has consumed its diagnostic copy.
    bool unhandledFault(uint8_t slot) const noexcept;
    void noteEmcyHandled() noexcept;
    FirmwareProbe& firmware_;
    MotorControlCAN::CANOPEN::SdoClient& services_;
    RouteCallbacks callbacks_;
    AxisSession* sessions_[BENCH_ROUTE_SLOTS] = {};
    EnableFaultHold holds_[BENCH_ROUTE_SLOTS];
    void observeEnableFaults() noexcept;
    const Step* steps_ = nullptr;
    // Scratch and work outside RouteRecord: too large for the task stack.
    MotorControlCAN::LICHUAN_C::DriverContext context_;
    MotorControlCAN::LICHUAN_C::StateObservation block_;
    MotorControlCANOwner::Diagnostic diagnostic_;
    MotorControlCAN::CANOPEN::SdoTransfer expected_, single_;
    // MOVE: the identity read the move is checked against, and each node's coordinate configuration
    // and relative witness, which the session borrows until that node's move is terminal. Written only
    // while that node's move is idle.
    MotorControlCAN::LICHUAN_C::IdentityObservation identity_;
    MotorControlCAN::AxisConfig moveAxes_[BENCH_ROUTE_SLOTS];
    MotorControlCAN::AxisReference moveReferences_[BENCH_ROUTE_SLOTS];
    const TravelQualification* travel_ = nullptr;
    bool prepareTravel(const MotorControlCAN::LICHUAN_C::ReadTarget& target, uint64_t nowUs) noexcept;
    // requestMove's other inputs, borrowed for that call only; kept here, off the owner task's stack.
    MotorControlCAN::LICHUAN_C::MoveEvidence moveEvidence_;
    MotorControlCAN::MoveRequest moveRequest_;
    MotorControlCAN::LICHUAN_C::MoveProfile moveProfile_;
    MotorControlCAN::LICHUAN_C::MoveOptions moveOptions_;
    RouteRecord* record_ = nullptr;
    uint64_t lastUs_ = 0, cutoffUs_ = 0, nextCycleUs_ = 0, cycleStartUs_ = 0, writeDeadlineUs_ = 0;
    uint64_t backupPrintDueUs_ = 0; ///< RESTORE: the end of the backup print hold, 0 before it starts.
    uint32_t lastTrial_[BENCH_ROUTE_SLOTS] = {}, generation_[BENCH_ROUTE_SLOTS] = {};
    uint32_t grant_ = ROUTE_GRANT_BASE - 1, grantedOperation_ = 0, grantedStep_ = 0;
    uint32_t writeOperation_ = 0, overwritten_ = 0, rxLost_ = 0;
    // Each node's latest acknowledged POSITION or RELATIVE trigger, 001F or 005F, and the 010F of a
    // finished POSITION's planned HALT: the only words a REARM may follow.
    uint32_t triggerOperation_[BENCH_ROUTE_SLOTS] = {}, haltOperation_[BENCH_ROUTE_SLOTS] = {};
    uint64_t triggerUs_[BENCH_ROUTE_SLOTS] = {}, haltUs_[BENCH_ROUTE_SLOTS] = {};
    // The acknowledged word write of the active route, for WORD67's 0007 to follow its own 0006.
    uint32_t writtenOperation_ = 0;
    uint64_t writtenUs_ = 0;
    // Earliest bound of the latest fresh read's 6064 and 606C: a relative witness's observation time.
    uint64_t feedbackUs_ = 0;
    // Each node's latest acknowledged 607A download of this object, for TRIAL_BASE; never authority.
    int32_t commanded_[BENCH_ROUTE_SLOTS] = {};
    uint32_t commandedTrial_[BENCH_ROUTE_SLOTS] = {}, commandedEpoch_[BENCH_ROUTE_SLOTS] = {};
    bool commandedKnown_[BENCH_ROUTE_SLOTS] = {}, commandedRelative_[BENCH_ROUTE_SLOTS] = {};
    // Motion admissions per motion route and node; read routes, READ_HISTORY included, have none. Indexed by
    // RouteKind up to VELOCITY_CHANGE, the last motion route.
    RouteCaps caps_; // Optional per-boot caps, all off by default (2026-11-17).
    uint8_t motionTotal_ = 0, motionCases_[unsigned(RouteKind::BACKUP_COMPARE) + 1][BENCH_ROUTE_SLOTS] = {};
    uint8_t positionChangeCases_[ROUTE_POSITION_CHANGE_CASES][BENCH_ROUTE_SLOTS] = {}; ///< Per experimental position case and node.
    // An arming route: a successful terminal whose reads context_ and identity_ still hold.
    bool armed_ = false;
    RoutePlan armedPlan_;
    uint8_t armedPartner_ = 0;
    int32_t armedPosition_ = 0;
    uint64_t armedFeedbackUs_ = 0;
    // A paired arming: the node the steps act on now (the line's node, then the other one), and the first
    // node's checked reads, kept here when the route moved on to the other node. ACKNOWLEDGE_STANDSTILL keeps
    // its first full read in pairRead_ too, for the session's two-read acknowledgment; it arms nothing.
    uint8_t activeNode_ = 0;
    MotorControlCAN::LICHUAN_C::ReadContext pairRead_;
    MotorControlCAN::LICHUAN_C::IdentityObservation pairIdentity_;
    int32_t pairPosition_ = 0;
    uint64_t pairFeedbackUs_ = 0;
    // Attended admissions without motion weight per route (SETTINGS_2202, IO_DI3, HOME, VELOCITY_TARGET,
    // SUBDIVISION, LOOP) and node, then MODE_PROBE rows 5 + modeRaw.
    // MODE_PROBE has a separate bounded row per candidate, so one sweep need not reset the MCU.
    /** Rows 16 and 17: SAVE and RESTORE, counted, never capped by settingsPerCase. */
    uint8_t settingsCases_[19][BENCH_ROUTE_SLOTS] = {};
    uint8_t inputRecoveryNode_ = 0; ///< Nonzero while an edit may have changed this node's input image.
    MotorControlCAN::LICHUAN_C::StopInputAssignment limitAssignment_[BENCH_ROUTE_SLOTS];
    MotorControlCAN::LICHUAN_C::SoftLimitObservation softObservation_[BENCH_ROUTE_SLOTS];
    uint32_t limitRequalifications_[BENCH_ROUTE_SLOTS] = {};
    uint64_t limitSinceUs_[BENCH_ROUTE_SLOTS] = {}; ///< Owner time at the start of the replacement reads.
    uint8_t persistence_[BENCH_ROUTE_SLOTS] = {}; ///< SAVE and RESTORE admissions per node, capped by persistencePerNode.
    // MOVE with an observer: node B's reads, apart from the route's own on node A.
    bool observerPending_ = false, observerActive_ = false;
    MotorControlCAN::CANOPEN::SdoTransfer observerExpected_;
    uint64_t observerNextUs_ = 0, observerCycleUs_ = 0;
    uint32_t observerGrantOperation_ = 0, observerGrantStep_ = 0;
    RouteWork* work_ = nullptr;
    SaveWork* save_ = nullptr;
    /** RESTORE: each node's backup record (prompt 61), replaced by that node's next RESTORE. Never complete. */
    PersistenceBackup backups_[BENCH_ROUTE_SLOTS];
    /** Per node: a RESTORE whose download may have taken effect holds this backup; only a RESTORE with
     * RoutePlan::replaceBackup replaces it (fix round f2). */
    bool restoreEffects_[BENCH_ROUTE_SLOTS] = {};
    /** No record held and no attached session busy: nothing can reference RouteWork or SaveWork. */
    bool workIdle() const noexcept;
    bool settingsSettled_ = false; ///< The transaction's result is recorded and the session followed.
    bool ownerFollowed_ = false;   ///< The owner's reservation already moved to the new epoch.
    uint8_t stepIndex_ = 0, subStep_ = 0, readMode_ = 0, readArg_ = 0;
    bool occupied_ = false, pending_ = false, stepActive_ = false, readActive_ = false;
    bool singleAdmitted_ = false, actionStarted_ = false, abortRequested_ = false, emcyHandled_ = false;
    bool lossHandled_ = false;   ///< Lost evidence has decided the end and withdrawn active work.
    /// MOVE: the planned stop was asked for, whatever its path. VELOCITY: the route's own fallback
    /// QUICK_STOP after a run that ended needing a stop with none sent (backlog S16).
    bool stopAttempted_ = false;
    RouteFailure endFailure_ = RouteFailure::NONE; ///< Abort or EMCY, applied once work settles.
    uint32_t emcyBaseline_[BENCH_ROUTE_SLOTS] = {}; ///< Each node's emcyCount when this route last handled it.
    const char* endWhy_ = "none";

    bool continueOperations(AxisSession& session, uint8_t slot, uint64_t nowUs) noexcept;
    uint32_t nextGrant(uint8_t slot) const noexcept;
    // The node the steps act on: the plan's, or a paired arming's other node once it moved on.
    MotorControlCAN::TimingPolicy timing(uint8_t channel) const noexcept;
    MotorControlCAN::TimingPolicy timing() const noexcept { return timing(slot()); }
    uint64_t settingsAgeUs() const noexcept { return 14 * MotorControlCAN::serviceBudgetUs(timing().responseTimeoutUs); }
    uint8_t node() const noexcept { return activeNode_ ? activeNode_ : record_->plan.node; }
    AxisSession& axis() noexcept { return *sessions_[slot()]; }
    const AxisSession& axis() const noexcept { return *sessions_[slot()]; }
    uint8_t slot() const noexcept { return slotFor(node()); }
    // The reviewed 6064 the active node's check judges: a paired move arming's other node has its own.
    int32_t startPosition() const noexcept {
        return activeNode_ && activeNode_ != record_->plan.node ? record_->plan.pairStartPosition
                                                                 : record_->plan.startPosition;
    }
    bool currentTarget(MotorControlCAN::LICHUAN_C::ReadTarget& output) const noexcept;
    bool limitsCurrent(uint8_t slot) const noexcept;
    void finish(RouteFailure failure, const char* why, uint64_t nowUs) noexcept;
    void endAfterSettling(RouteFailure failure, const char* why) noexcept;
    uint64_t withdrawalTime(uint64_t nowUs) const noexcept;
    void capture(bool tail) noexcept;
    void lose(uint32_t count, bool tail) noexcept;
    void copyTerminal(const MotorControlCANOwner::Completion& done) noexcept;
    void copyTraffic(const MotorControlCANOwner::Diagnostic& in, bool tail) noexcept;
    bool settle(uint64_t nowUs) noexcept;
    void advanceStep(uint64_t nowUs) noexcept;
    void nextStep(uint64_t nowUs) noexcept;
    bool startRead(uint8_t mode, uint8_t arg, uint64_t nowUs) noexcept;
    void serviceRead(uint64_t nowUs) noexcept;
    void readDone(uint64_t nowUs) noexcept;
    bool snapshot(uint8_t mask, uint64_t nowUs) noexcept;
    void admit(const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t nowUs) noexcept;
    bool checkPositionPulse(uint64_t now) noexcept;
    bool startWrite(uint64_t nowUs) noexcept;
    void serviceWrite(uint64_t nowUs) noexcept;
    bool writeTransfer(MotorControlCAN::CANOPEN::SdoTransfer& output) const noexcept;
    const char* predecessor(uint8_t write, uint8_t word = 0) const noexcept;
    const char* checkMode() const noexcept;
    const char* checkModeOneReleased() const noexcept;
    const char* checkIdle(const RouteSnapshot& snapshot) const noexcept;
    const char* checkPosition() const noexcept;
    const char* checkRearm() const noexcept;
    const char* checkMove() const noexcept;
    const char* checkReleased() const noexcept;
    const char* checkWitness() const noexcept;
    const char* checkStandstill() const noexcept;
    const char* checkModeThree() const noexcept;
    const char* checkPositionChange(uint64_t nowUs) noexcept;
    void startPositionChangeStop(uint64_t nowUs) noexcept;
    const char* checkModeProbe() const noexcept;
    const char* checkModeProbeCycle(const RouteSnapshot& snapshot) const noexcept;
    const char* checkVelocity() const noexcept;
    const char* checkTargetState(const RouteSnapshot& snapshot) const noexcept;
    const char* checkVelocityTarget() const noexcept;
    const char* checkTargetAfter() const noexcept;
    const char* checkControlword() const noexcept;
    bool markControlword(const RouteSnapshot& snapshot, uint8_t which, uint64_t nowUs) noexcept;
    void startVelocity(uint64_t nowUs) noexcept;
    void startHome(uint64_t nowUs) noexcept;
    void checkLimitsSnapshot(uint64_t nowUs) noexcept;
    void fixtureLimitOptions(const MotorControlCAN::LICHUAN_C::ReadTarget& target,
                             const MotorControlCAN::LICHUAN_C::ReadContext& state, uint64_t nowUs,
                             uint64_t maximumAgeUs, MotorControlCAN::LICHUAN_C::DriveInputFacts& facts,
                             MotorControlCAN::LICHUAN_C::MotionLimitOptions& options) const noexcept;
    MotorControlCAN::Status prepareInputTrial(const MotorControlCAN::LICHUAN_C::ReadTarget& target,
                                             uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                                             const MotorControlCAN::LICHUAN_C::ReadOptions& options) noexcept;
    bool rearmable(uint8_t slot, const AxisSession& session, uint8_t predecessor) const noexcept;
    void noteEnd(uint64_t nowUs) noexcept;
    bool noteSave(MotorControlCANOwner::SequenceId sequence, const MotorControlCAN::CANOPEN::SdoTransfer& transfer,
                  uint64_t now) noexcept;
    void serviceSave(uint64_t now) noexcept;
    /** BACKUP_COMPARE's comparison and plan from SaveWork, then the end; REFUSED "compare" on refusal. */
    void compareDone(uint64_t now) noexcept;
    void startRelease(uint64_t now) noexcept;
    MotorControlCAN::LICHUAN_C::ControlObservation releaseLoop_; ///< RELEASE: the CONTROL read for row 2.
    bool noteSettings(MotorControlCANOwner::SequenceId sequence, const MotorControlCAN::CANOPEN::SdoTransfer& transfer,
                      uint64_t nowUs) noexcept;
    void startSettings(uint64_t nowUs) noexcept;
    void serviceSettings(uint64_t nowUs) noexcept;
    bool settleSettings(uint64_t nowUs) noexcept;
    bool followConfiguration(uint64_t nowUs) noexcept;
    void publishGroup(unsigned which, const MotorControlCAN::LICHUAN_C::DriverContext* read, uint64_t nowUs) noexcept;
    AxisSession& observerAxis() noexcept { return *sessions_[slotFor(record_->plan.observer)]; }
    bool startObserverRead(uint8_t mask, uint64_t nowUs) noexcept;
    void serviceObserverRead(uint64_t nowUs) noexcept;
    void observerReadDone(uint64_t nowUs) noexcept;
    void serviceObserver(uint64_t nowUs) noexcept;
    void startClear(uint64_t nowUs) noexcept;
    void startModeSelect(uint64_t nowUs) noexcept;
    void startEnable(uint64_t nowUs) noexcept;
    void startMove(uint64_t nowUs) noexcept;
    void startStop(uint8_t kind, uint32_t deadlineMs, uint32_t bestEffortMs, uint32_t intervalMs,
                   const MotorControlCAN::LICHUAN_C::ReadContext& state, uint64_t nowUs) noexcept;
    void serviceMove(uint64_t nowUs) noexcept;
    void serviceAction(uint64_t nowUs) noexcept;
    void serviceObserve(uint64_t nowUs) noexcept;
    void observeDone(uint64_t nowUs) noexcept;
    void refreshBindings() noexcept;
    void* tapContext_ = nullptr;
    void (*tap_)(void*, const MotorControlCANOwner::Diagnostic&) = nullptr;
    unsigned frozenSummaries_ = 0;
    size_t frozenBytes_ = 0;
    uint8_t exportTail_ = ROUTE_TAIL + 1; // Above capacity until the first addressed dump.
    bool exportTailOverflow_ = false;
    char* summaryStorage_ = nullptr;
    BenchAllocator summaryAllocator_;
    const char* frozenText() const noexcept;
    BenchTrialRows exportRows() const noexcept;
    void freezeSummary() noexcept;
    unsigned summaryCount() const noexcept;
    bool formatSummary(unsigned index, char* output, size_t size) const noexcept;
};
/** Give the route a RouteWork block when this plan needs one (routeNeedsWork) and none is attached: one
 * allocation of sizeof(RouteWork) bytes, constructed in place and attached. Sends nothing.
 * @param route The route about to begin the plan. @param plan The plan.
 * @param allocator Its allocate places the block; its release, when set, returns it after a refused attachment.
 * @return True when the plan needs no block or one is attached. False when the allocation or the attachment is
 * refused; then no block stays allocated and the caller refuses the route with "memory".
 */
bool placeRouteWork(BenchRoute& route, const RoutePlan& plan, const BenchAllocator& allocator) noexcept;
/** Destroy the RouteWork block and give it back to the heap once nothing can reference it
 * (BenchRoute::detachWork). Call it on the task that services the route, with the allocator that placed the
 * block; the next route that needs one places a new block.
 * @return True when a block was given back; false with nothing changed without allocator.release, when none is
 * attached, while a record is held or while an attached session is busy.
 */
bool releaseRouteWork(BenchRoute& route, const BenchAllocator& allocator) noexcept;
/** Whether a route of this plan keeps its reads and context in SaveWork: SAVE, RESTORE and BACKUP_COMPARE.
 * BenchRoute::begin refuses such a plan with "memory", before anything is sent, until attachSaveWork has given
 * it the block. @param plan A parsed or built plan. @return True when the route needs SaveWork. */
bool routeNeedsSaveWork(const RoutePlan& plan) noexcept;
/** Give the route a SaveWork block when this plan needs one (routeNeedsSaveWork) and none is attached, as
 * placeRouteWork does for RouteWork. Sends nothing.
 * @param route The route about to begin the plan. @param plan The plan.
 * @param allocator Its allocate places the block; its release, when set, returns it after a refused attachment.
 * @return True when the plan needs no block or one is attached. False when the allocation or the attachment is
 * refused; then no block stays allocated and the caller refuses the route with "memory".
 */
bool placeSaveWork(BenchRoute& route, const RoutePlan& plan, const BenchAllocator& allocator) noexcept;
/** Destroy the SaveWork block and give it back to the heap once nothing can reference it
 * (BenchRoute::detachSaveWork), with the allocator that placed it. The backup records and restore flags stay in
 * the route; the next route that needs the block places a new one.
 * @return True when a block was given back; false with nothing changed without allocator.release, when none is
 * attached, while a record is held or while an attached session is busy.
 */
bool releaseSaveWork(BenchRoute& route, const BenchAllocator& allocator) noexcept;
} // namespace MotorControlCANExample
