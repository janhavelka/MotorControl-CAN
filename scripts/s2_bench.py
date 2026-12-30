#!/usr/bin/env python3
"""One bounded S2 bench-console request; preserves raw bytes and never resets/retries.

Single-byte commands send their byte once and capture for --seconds. For motion-readiness1/2 and persistence-read1/2,
exit 0 records an admission reply, 2 an explicit refusal and 1 a missing reply. Replay the raw capture
to check completion and individual reads. Trial commands run one named
firmware route (examples/s2_bench/BenchRoute.h): they check the recorded USB identity, require every
route parameter explicitly, check attendance where applicable, then ping, check the image protocol,
rate, soak and selected controlled node's record, send one T line and capture until that node and trial's matching
END. Each T line ends in ",K" and the CRC-32 (zlib.crc32) of every byte before it, which the firmware
checks before parsing. Capacity and fixed route bounds are checked offline. After the ping,
the selected node's reported SDO timeout supplies the move, velocity and mode-selection budgets
before the campaign counts the line. An older image checks its own timing at admission. Ctrl-C sends one local abort ('A'), which sends no stop. Nothing is retried, and
--dry-run prints the plan without enumerating, prompting, opening or creating anything. The firmware
refuses that abort while a velocity runs: its own stop at the due time is its only software bound.

A velocity line uses VelocityGate::ATTENDED_EXPERIMENT. It observes the mode 3 start and stop
without qualifying either. The runner refuses --start-qualified and --stop-qualified. The
experiment allows up to 60 rpm without --range-probe and up to 20000 ms. request.json and the
send entry record the scope. An attendant must hold the independent cutoff unless an explicit
waiver covers this motion (see --waiver-covers-motion below).

--range-probe (protocol 9, prompt 59) sets the V line's field after the identity: the library's
VelocityEvidence::rangeProbe raises that rate cap to 6000 rpm (twice the documented 3000, project policy,
never a drive limit) and requires both ramps of at least 200 ms; a probe still claims and qualifies
nothing, and every running cycle carries the library's over-speed stop. Without it nothing changed: 60 rpm.
A ramp under 200 ms with it, or a rate over 6000, is refused here before anything is sent. Under
--unattended-waiver it needs --waiver-covers-motion like every velocity line. Historical waivers
apply only to their original campaigns. request.json's velocity_scope and the send entry record range_probe.

--reverse (protocol 12, prompt 59 item 4) sets the V line's last field: the library's
VelocityEvidence::reverseProbe, under the same attended experiment. --rpm stays the rate's magnitude; the run's
rate is then -rpm, which the library writes as 60FF's two's complement I32 (-6 is 23 FF 60 00 FA FF FF FF), with
--rpm as the reverse range too. The magnitude keeps the experiment's cap, 60 rpm, or 6000 with --range-probe.
No source states which way a negative 60FF turns (ledger conflict Q03: EDS and p17 I32, p13 U32 0~3000), so
from the enable report on, before running is reported too, a 606C against the command by more than 2 rpm ends
the run with its own stop. A reverse probe still claims and qualifies nothing: reverseQualified stays false
until a reviewed record. It is a velocity line in every other respect, also under --unattended-waiver, and the
S16 alert reads its record as any velocity's. request.json's velocity_scope (reverse_probe, rate_rpm) and the
send entry (reverse_probe) record it; --reverse on another route is refused.

clear-alarm (protocol 10) needs --method, never defaulted: 2301 writes 2301 1 then 0 (EN86 p18, EDS), and
controlword writes 6040 0x0080 then 0x0000 (EN86/ZH86 p15, OP86 p13), each second value only after the first
one's acknowledgement. The C line carries it as 1 or 2; the library's admission and completion are the same
for both, and no other object or value is written. request.json's clear_method and the send entry record it.

After a velocity record whose TRIAL_VELOCITY shows needs=1 (or fenced=1) and in which no stop left
(TRIAL_STOP own=0 or exec=0, and no TRIAL_BEST_EFFORT with own=1 and a nonzero exec), the runner prints
"ALERT: node N MAY BE RUNNING: no stop left; use the cutoff" to stderr at once, before the attendant's
questions, and again at the end, keeps it in request.json as velocity_alert and exits 4 (backlog S16:
trial 1009 left node 1 turning with nothing sent).

velocity, velocity-change and velocity-nmt (protocol 21, backlog S19) carry --stop-interval-ms 10..10000 in the
line's stop interval field: the interval between the run's own stop checks at or after its due time
(VelocityOptions::stopPollIntervalUs). Without it the field is 0 and those checks keep --interval-ms; an earlier
stop always does. A mode 3 quick stop completes only on two released checks in a row, so a quick plan whose time
after the duration does not exceed that interval (and, with the node's live timeout, that interval and 15
exchanges) is refused before sending, as the firmware and the library would refuse it. The record's capacity
bound counts the stop's cycles at that interval.

acknowledge-standstill (protocol 21, the k route) takes two fresh full reads of one node and passes them to
AxisSession::acknowledgeStandstill when both report 2100 released (bit 4), 6041 bits 1 and 2 clear, 606C 0 and
the same 6064 (2100 running and alarm admitted). It retires the bench session's possible-motion fences, such as
the needs-stop a velocity run leaves when its own quick stop ended DEADLINE on a released, still drive, without
an MCU reset. It writes nothing: never an enable, a fault clear, a stop or motion; any other report is refused
and nothing changes. Attended like a settings route (an attendant, or the user's waiver), but it counts no
motion or settings case and needs no campaign. With --acknowledge-fault (2026-12-10, A3; the line's optional last
field, still protocol 21) both reads must also report 1001 0, 603F 0, the 2100 alarm bit clear and 6041 bits 3 and
7 clear, and AxisSession::acknowledgeFaultCleared first lifts the session's fault fence on the same pair: the
fence a routed drive fault (an EMCY during a velocity run, a move, homing or an enable) leaves, which before
needed an MCU restart. Run it after the alarm clear (clear-alarm) and on reads taken after it; it clears no
fault itself, and the attendant takes the responsibility for resuming on a drive whose reads show none (a
drive-internal state such as backlog S21's is not in them). TRIAL_STANDSTILL then prints fault=1; a refusal
for reads that still show a fault ends PREREQUISITE error, alarm or fault, and the session's own refusal
(clearBlocked, reads before the routed fault) REFUSED acknowledge-fault with every fence unchanged. An image
older than this field refuses the four-field line at parse, before anything is sent.

The same alert, "ALERT: node N MAY BE MOVING: the enable failed after word 15 and no stop left; use the
cutoff", follows a released-start enable record (start 2) whose enable did not succeed after its word 15 may
have reached the drive (TRIAL_ENABLE_STEP word=15 history=1 possible=1) and from which no stop left; it is
kept as enable_alert. The firmware's own QUICK_STOP after such a failure is what normally leaves.

controlword (protocol 11, the T route) is the attended single-word experiment for a drive that reports 6041 low
bits 000 and no route admits (node 1 after trial 5323's 2301 clear: 6041=8010, 2100=0001): --word names one of
the reviewed non-enabling words only, 0x0000 (disable voltage), 0x0006 (shutdown), 0x000B (quick stop) or 0x0080
(fault reset, a bit 7 edge from 0); 0x0007, 0x000F, 0x001F, 0x010F and every other word are refused here, by the
firmware's parser and before its write. One fresh full read must show 6041 bits 0..2 clear, 2100 running clear,
606C 0 and mode 0, 1, 3 or 6; then exactly one 2B 40 60 00 <lo> <hi> 00 00, --cycles 1..10 STATUS, MONITORS and
FEEDBACK reads --interval-ms 100..2000 apart, each a TRIAL_CONTROLWORD_CYCLE line, and one more full read. Word
0x0000 alone is also admitted from 6041 low bits 001 or 011 (ready to switch on, switched on; never 111) under the
other conditions: node 2 stayed at 8033 with 2100=0001 after the velocity enable refused at word 7 in open loop
(trial 5976, backlog S21), with no alarm to clear and no stop admitted. No
second word, no retry, no enable, no 6060, 60FF or 2301 write. Motion class, as every 6040 write is. When a read
after the word reports 6041 bit 1 or 2 (switched on or enabled) or 606C nonzero, the firmware ends the route
there and TRIAL_CONTROLWORD shows alert=1; the runner then prints "ALERT: node N MAY BE ENABLED OR TURNING after
controlword 0xWWWW ...; use the cutoff" at once and at the end, keeps it as controlword_alert and exits 4.

A trial's exit status: 0 a complete record; 1 a damaged, unfinished or contradictory capture; 2 refused,
nothing admitted; 3 a consistent record of a failure; 4 any alert above, whatever else holds; 5 an
unrequested MCU restart (below) without such an alert.

The runner opens the port with DTR and RTS deasserted and never requests an MCU reset (request.json
"reset": false). Boot output anywhere in a capture ("S2_BENCH ready", "MCU reset reason=", "ESP-ROM:" or
"rst:0x"; the ROM's own bytes arrive garbled at the console rate, so a marker need not start a line) is
therefore an MCU restart this runner did not request: the open itself, a hand reset, a crash, or
another tool's reset just before the open whose boot was still printing, which the capture cannot tell
apart. s2_flash.py --flash and --reset read their own restart's boot before they exit.
For a trial, boot output captured through the initial ping stops the run before the ledger
reservation or trial line. A valid PONG cannot restore the preceding session.
The ping must also have one unambiguous inventory. A second inventory or
trial reply already buffered with the ping blocks the trial.
request.json "unrequested_restart" keeps the markers with their byte offsets, the printed reset reasons
and whether the first marker was already waiting before the runner wrote a byte; false when there is
none. The same check covers the shared images' startup banners and standalone ROM rows.
An unresolved marker fragment at the ping refuses the trial without claiming a restart.
The runner prints "ALERT: UNREQUESTED MCU RESTART ..." at once and after the
dump and exits 5, for single-byte commands too, whatever their reply was. It waits for nothing and
retries nothing: the restart ended the firmware's sessions and queued work, the request may not have run
and the drives kept their own state, so read both nodes before anything else.

Motion routes also need --campaign: a JSON-lines ledger the operator names, which outlives MCU boots.
One invocation at a time holds it, through an exclusive lock file next to it from before the ledger
is read until its result entry is written. Each entry carries its sequence number and the SHA-256 of
the line before it. Before a motion line is sent the ledger is read and checked again under the lock
and the line's entry is appended and synced; the tool refuses a trial identity at or above this one,
and, with --motion-caps (an optional guard, off by default since 2026-11-17), once the campaign holds
CAMPAIGN_MOTION_TOTAL motion admissions or CAMPAIGN_PER_CASE for one route and node. A missing ledger is refused unless --new-campaign starts it, so a
mistyped path cannot reset the counts. The chain cannot show a cut tail or a restored older copy:
commit the ledger with each session's evidence.

For an attended sequence, pass --attended on each invocation while the attendant has the independent
drive-power cutoff in hand and the shaft marks are visible. This records attendance without prompting.
Optional shaft and wiring observations remain unrecorded. An explicit --fault-led prompt still asks.
Otherwise confirm attendance interactively with yes or attended. Trial numbers identify records only.

--unattended-waiver TEXT runs a trial with nobody at the bench, only on the user's own written
statement that they accept it: TEXT is that statement, stored verbatim in request.json and the send
entry. No attendant question is asked, and every observation only an attendant could make is stored
as "unattended: not observed". The line's attended field still reads 1: it records that the host's
gate was satisfied, here by the waiver. --fault-led prompt is refused. An enable needs
--waiver-covers-motion; since fix round c the power-up enable (start 1) is the library's measured power-up
start, which consults no shaft observation, so none is asked and its line carries shaft 0. An observation the
user made may still be relayed and recorded: --relayed-power-up-shaft FREE|HOLDING with
--relayed-shaft-source TEXT, the user's own report of the shaft as they felt it after the power-up and before
anything was sent, with where and when they gave it. It is stored as relayed, never inferred from the drive.

--waiver-covers-motion requires --unattended-waiver and the user's explicit acceptance of the
requested motion with nobody at the bench holding the cutoff. The runner requires this flag for
unattended enable, velocity, velocity-change, velocity-nmt and position-change trials. The velocity
bounds, S16 alerts and other checks still apply. request.json and the send entry record the waiver.

Drives kept powered (2026-11-10): mode1 decides its start from the first of its two full reads. Mode 0 is the
power-up baseline, checked as before. Mode 3 is the released standstill a stop left: both reads released with
6041 bits 0..6 0x50. Since prompt 57 mode1 and mode3 write through the library's typed mode select: one 6060
and its cycles until 6061 reports the mode, judged on the fresh report alone (no per-boot history); never
6040. An enable then
takes --released instead of --no-motion-write-recorded (exactly one of the two): start 2, which the firmware route
runs as the library's measured enable (EnableGate::MEASURED, prompt 57) on the drive's own fresh released report
alone; no record directory, stop run or per-boot history is asked (--released-by-recorded-stop and its record check
are gone since prompt 57), and the operator owns what the report cannot show. Its line carries start 2 and shaft
FREE, read from the released start report at the user's instruction of 2026-11-10 ("do not ask if holding or not,
read it") and never felt, so no shaft question is asked. A released enable refuses a relayed shaft
observation. Word 7 can move the rotor with no known displacement bound.
The library also admits the running latch a
moving quick stop leaves (2100=0014 or 0015), which must clear by word 7; word 15 waits for word 7's report to
hold still, and a 6064 or 606C change after word 15 fails the enable, after which the firmware sends its own
QUICK_STOP. Start 2 reserves that stop's terminals and time, and every enable line the identity read the
library's enable compares (prompt 57), so a start 2 line needs an interval above 1250 ms at a 10000 ms deadline
(10000/1300 is 124 terminals of 128).

velocity-target (ledger gate Q03) writes one 60FF value, --value -3000..3001, to a drive that reports
itself released at standstill in mode 3 on two fresh reads, and only after an acknowledged write reads 60FF
back raw and the state once more. It never writes 6040, 6060 or another object and never enables. It is
attended and counted like the settings routes, three per node, with no motion weight. 3001 is one above
EN86/ZH86 p13's 0..3000 rpm: it shows whether the drive range-checks the value before any negative one is
sent. The runner refuses a value outside that range before anything is sent.

subdivision (protocol 9, prompt 59 Part 3) writes one volatile 2201 value, --value 400..51200 (the range
both EN86/ZH86 claims admit), through the library's prepareSubdivisionSettings, like settings-2202: a fresh
2200/2201 read, a clean STATUS and MONITORS read that must report the drive released (2100 bit 4), the one
2201 download and the library's readback, then one more 2200/2201 read. 2200 is never written; no 6040, no
enable, no save. The record's TRIAL_DRIVER lines hold 2200 and 2201 before, as read back and after, and
TRIAL_SUBDIVISION the write's terminal; TRIAL_SETTINGS holds the configuration epochs before and after. It is
attended and counted like the settings routes, three per node, with no motion weight. A value outside the
range is refused before anything is sent.

motor-release (prompt 57, `Tr`; `release` stays the record release `r`) runs the library's release from its measured table (AxisSession::requestRelease): a
fresh 2500/2501 read for the table's row 2 and a fresh full read, then one 6040 word the table chooses (0x0006, 0x0000
or 0x0080), nothing for an already released report, and refusal before any write of every other report. --experiment
with --word 0x0000 or 0x0006 sets the library's ReleaseExperiment, admitted only for an unmeasured report or another
word than the row's, never over an alarm, running or a released report; any other word, or a word without
--experiment, is refused here before anything is sent. Then at most --cycles (1..16) cycles --interval-ms (100..5000)
apart until the row's released report (TRIAL_RELEASE). Never a stop, never a standstill claim, never resent. It is
attended and counted like the settings routes: three per node, no motion weight.

save (prompt 57, `Ts`) runs the library's explicit parameter save (prepareSave, 2300=2) with no review guard
set: a fresh identity read, a clean STATUS and MONITORS read and a MOTION_PARAMETERS read, then the one 2300
download (TRIAL_SAVE). Its acknowledgement claims no durability; nothing is resent, and a lost or refused reply
stays uncertain. It changes the drive's stored parameters, so it requires --persistent, the operator's explicit
statement that a persistent write is intended. Follow the current bench rules in docs/prompts/COMMON.md.
The save counts as an attended route with no motion weight. The route reads 2300 before the download
and again after its acknowledgement
(TRIAL_SAVE r2300a, r2300b; -1 when not held); 2300=0 is never written. Save and restore require the same
--persistence-specimen fixture label for the physical drive across all its addresses. The ledger counts
both commands even on loss. With --motion-caps a fifth attempt on either the node or specimen is refused.
Reconcile historical unlabelled entries with the physical budget before proceeding.

loop (protocol 13, backlog S21) writes one volatile 2500 loop selector, --value 0 (noneffective), 1 (open loop) or
2 (closed loop) (EN86/ZH86 p19), through the library's prepareControlSettings, like subdivision: a fresh 2500/2501
read, a clean STATUS and MONITORS read, the one 2500 download and the library's 2500/2501 readback, then one more
2500/2501 read. Its T line's route letter is the lowercase l (`Tl`), because no capital is left. The library refuses
2100 running, an alarm or an undocumented 2100 bit, and closed loop while 2501 reads 0; the firmware route also
requires 2100 to report released (bit 4), its own rule, which the library leaves undecided. 2501 is never written; no
6040, no enable, no save. A selector read back is register acceptance only, not a measured loop change, and what 0
does is unknown. The record's TRIAL_CONTROL_GROUP lines hold 2500 and 2501 before, as read back and after, and
TRIAL_LOOP the write's terminal; TRIAL_SETTINGS holds the configuration epochs. It is attended and counted like the
settings routes, three per node, with no motion weight. A value outside 0..2 is refused before anything is sent.

disarm sends one 'u' (2026-12-10): the firmware gives each console axis's heap blocks (its motion, arming state
and operator record slots, about 12 KB per armed node) back, so that routes that need RouteWork and the soak find
the heap again in the same MCU boot after a console session. It sends nothing on CAN and is no stop, release or
disable; the route sessions, their fences, needs-stop facts and holds stay. An axis that holds anything stays,
named in the reply: console (the console holds an operation, trace, monitor or scan, or still refers to the
axis), axis (a retained result or stop, or a busy session), records (an operator record is loaded), commissioning
(the helper over that node holds work) or route (a route record of that node is held). A later arming places the
axis again. Once no axis is left and the console holds nothing, the same 'u' also gives back the console's own
blocks (ProbeDevice, ProbeConsole and BenchConsole, about 35 KB) and reports console=closed; otherwise
console=kept:REASON names what kept it: axis, commissioning (the helper is placed), baseline (a node-setting
baseline is kept), persistence (persistence attempts are counted), startup (the startup recipe is attached),
console (an operation, trace, monitor, scan or startup check is held), sync, group (a group stop has members),
runtime (runtime work is queued or running), input or output. The next 'o' or '@' line places a new console: its
operation IDs start again at 1 and the node selection is the one the closed console left. The reply decides the
exit status: 0 for "DISARM freed" (no table node keeps an axis, whether or not the console closed), 2 for
"DISARM kept" or a refusal, 1 for no such line (an image without the command answers "UNKNOWN command").
The reply ends with the heap's free bytes, its largest free block and the RouteWork size, measured after the
release and the close.

close-sessions sends one 'x': the firmware closes its idle route sessions, so that K, H and the raw and PDO
experiments can reserve those nodes again in the same MCU boot (backlog S15). It sends nothing on CAN and
is no stop, release or disable. It is refused, with nothing changed, while any record is held (release it
with 'r' first), a session has work in flight, or a session's latest controlword is one a regular stop can
follow ("reason=stop", backlog S34: run a stop or release first). The firmware's reply decides the exit status: 0 for
"SESSIONS closed", 2 for "SESSIONS refused", 1 for no such line (an image without the command answers
"UNKNOWN command"). Closing drops each session's latest controlword: a later route that needs one refuses
as after an MCU restart, while fences, trial identities and the per-boot caps stay in the firmware.

mixed-frames (prompt 63 item 6) sends one 'f': the firmware puts five reviewed frames that are not CANopen
services on the CANopen fixture, each once with no retry, through one shared raw domain that it declares with
the owner's reviewed identifier plan and deactivates at the end, so CANopen keeps working in the same MCU boot.
They are the 29-bit data frame 0x18040601, whose base-ID field and low 11 bits are both 0x601 (node 1's SDO
request identifier), and the 11-bit data frames 0x680, 0x681, 0x682 and 0x6DF, in the block CiA 301 leaves
unassigned below the reserved 0x6E0-0x6FF; each is DLC 8 with the read-shaped payload 40 00 10 00 00 00 00 00
(an SDO upload request of 1000:00, never an NMT command). The expectation is no SDO reply on 0x581/0x582 and
no EMCY or boot-up. The firmware lists, per frame, the owner's raw result and what arrives until 200 ms after
its terminal, and before and after the run the owner counters, the controller's error counters and each node's
NMT, heartbeat and EMCY facts. It refuses with nothing sent unless CAN runs and no console axis, capture,
trial, record, soak, NMT request, listing, watch, marker or row holds work; the owner refuses a plan that
touches a configured CANopen identifier, and that refusal is reported, never bypassed. The run's state
is allocated at 'f' and freed after the run; "reason=memory" means it did not fit, with nothing sent. The exit
status: 0 for "MIXED end verdict=observed", 3 for "verdict=incomplete", 2 for a refusal, 1 for no end line or
lines that contradict the reviewed frame table. request.json "mixed" holds the host's summary. "observed" is
one run's local observation, never a qualification; a local TX report is not a receiver's acknowledgement.
"""
import argparse
from collections import Counter
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import signal
import sys
import zlib

from console_baud import DEFAULT_BAUD as BAUD, add_baud

COMMANDS = {"ping": b"p", "start": b"c", "stats": b"s",
            "identity1": b"1", "identity2": b"2", "raw1": b"3", "raw2": b"4",
            "persistence-read1": b"5", "persistence-read2": b"6",
            "dump": b"d", "release": b"r", "network": b"n",
            "heartbeat1": b"h", "heartbeat2": b"j", "preop1": b"q", "preop2": b"w", "tpdo1": b"m",
            "motion-readiness1": b"v", "motion-readiness2": b"b", "soak-stop": b"X",
            "trial-abort": b"A", "close-sessions": b"x",
            # 2026-12-10: the console axes' heap blocks back after a console session; nothing sent on CAN.
            "disarm": b"u",
            # Prompt 55 (PONG pdo=8): the owner's cached link lines, which send nothing on CAN, and one
            # explicit marker read on node 1 or 2 for a route that no owner resync step reopens.
            "link": b"L", "marker1": b"y", "marker2": b"z",
            # Prompt 63 item 6: five reviewed non-CANopen frames, each once, through one shared raw domain.
            "mixed-frames": b"f"}
# Single-byte commands whose reply line decides the exit status: (prefix, status) in order; no such line is 1.
READINESS_REPLIES = (("MOTION_READINESS admitted:", 0), ("MOTION_READINESS refused; no work", 2))
PERSISTENCE_READ_REPLIES = (("PERSISTENCE_READ admitted:", 0), ("PERSISTENCE_READ refused; no work", 2))
REPLIES = {"close-sessions": (("SESSIONS closed ", 0), ("SESSIONS refused ", 2)),
           "disarm": (("DISARM freed ", 0), ("DISARM kept ", 2), ("DISARM refused ", 2)),
           "motion-readiness1": READINESS_REPLIES, "motion-readiness2": READINESS_REPLIES,
           "persistence-read1": PERSISTENCE_READ_REPLIES, "persistence-read2": PERSISTENCE_READ_REPLIES,
           "mixed-frames": (("MIXED end verdict=observed ", 0), ("MIXED end verdict=incomplete ", 3),
                            ("MIXED refused ", 2), ("MIXED_ACTIVE refused", 2), ("REFUSED reason=", 2))}
# The reviewed frames of examples/s2_bench/MixedFrames.cpp in send order, (identifier, extended), all DLC 8
# with MIXED_PAYLOAD. A capture whose frame lines differ from this table contradicts the review.
MIXED_FRAMES = ((0x18040601, True), (0x680, False), (0x681, False), (0x682, False), (0x6DF, False))
MIXED_PAYLOAD = "4000100000000000"
MIXED_WINDOW_US = 200000
# A run takes about one second; a late report adds its 100 ms deadline and the 1 s release bound.
MIXED_SECONDS = 8.0
# A trial's exit status after a velocity record that may have left its node turning (velocity_alert).
VELOCITY_ALERT_STATUS = 4
# The recorded fixture, as in s2_soak.py and s2_flash.py. A changed fixture needs a reviewed edit.
FIXTURE = {"port": "COM15", "usb_serial": "94A990398B40", "vid": 0x303A, "pid": 0x1002}
# Route letter after T, whether it moves state, and the packet plan it serves.
TRIALS = {
    "readiness-actions": ("A", False, "packet 15 P1"),
    "readiness-io": ("I", False, "packet 13 P1"),
    "readiness-tuning": ("U", False, "packet 14 T0"),
    "mode1": ("M", True, "packet 15 P2"),
    "enable": ("E", True, "packet 15 P3"),
    "stop": ("S", True, "packet 15 P4 / packet 16"),
    "position": ("P", True, "packet 19"),
    "rearm": ("R", True, "packet 19 rearm"),
    "move": ("G", True, "packet 20 / packet 22 step 4"),
    "readiness-history": ("H", False, "packet 4 / packet 22 step 2"),
    "released-quick": ("Q", True, "packet 16 step 3"),
    "word67": ("W", True, "packet 15 words 6 and 7"),
    "relative": ("L", True, "packet 21 relative base"),
    # Settings routes change drive state without motion: attended and counted, with caps of their own.
    "settings-2202": ("D", False, "packet 12 T1/T2"),
    "io-di3": ("J", False, "packet 13 P2/P3"),
    # The session's two clears: counter zero moves the position reference, so both are motion class.
    "counter-zero": ("Z", True, "counter zero, 2302 0 1 0"),
    "clear-alarm": ("C", True, "alarm clear, 2301 1 0 or 6040 0080 0000"),
    # Prompt 35: one 6060=3 on a drive that reports itself released, then the library's finite velocity
    # run from released mode 3, with its own stop at the due time.
    "mode3": ("N", True, "prompt 35 released mode 3"),
    "velocity": ("V", True, "prompt 35 finite velocity"),
    # Prompt 36: the reads requestHome consumes and its refusal before any write. Nothing is written, so it
    # has the settings routes' attended class: three per route and node, no motion weight.
    "home": ("O", False, "prompt 36 homing admission"),
    # Ledger gate Q03: one 60FF write and its readback on a drive that reports itself released in mode 3.
    # The drive stays released, so it has the settings routes' attended class too.
    "velocity-target": ("F", False, "gate Q03 60FF encoding probe"),
    # Prompt 59 Part 3: one volatile 2201 write and its readback on a released drive, as settings-2202 writes
    # 2202: a settings route, attended and counted, no motion weight.
    "subdivision": ("K", False, "prompt 59 2201 subdivision"),
    # Protocol 11: one reviewed non-enabling 6040 word on a drive that reports low bits 000, then its cycles;
    # 0x0000 also from low bits 001 or 011 (backlog S21). The plan label keeps its protocol 11 text.
    # Every 6040 write is motion class (released-quick, word67, rearm, clear-alarm's bit 7).
    "controlword": ("T", True, "protocol 11 controlword from low bits 000"),
    # Protocol 13 (backlog S21): one 2500 loop selector write and its readback on a released drive, as subdivision
    # writes 2201: a settings route. Lowercase, because every capital letter is taken.
    "loop": ("l", False, "protocol 13 2500 loop selector"),
    "mode-probe": ("m", False, "prompt52 disabled mode-display probe"),
    "position-change": ("p", True, "prompt52 finite position-change experiment"),
    "velocity-change": ("v", True, "prompt52 finite positive velocity-change experiment"),
    "velocity-nmt": ("n", True, "prompt54 finite velocity with addressed NMT STOP and PREOP"),
    # Prompt 57: the release trials, one word from the library's measured release table (or the explicit
    # experiment's 0x0000 or 0x0006) and its cycles. A 6040 word that frees the shaft: motion class, as the
    # firmware's isMotion counts it (fix round c).
    "motor-release": ("r", True, "prompt 57 release table"),
    # Prompt 57: the explicit parameter save, one 2300=2 through the library's prepareSave. Persistent:
    # --persistent is required.
    "save": ("s", False, "prompt 57 explicit parameter save"),
    # Prompt 61: the explicit factory restore, one 2300=1 through prepareFactoryRestore with the backup guard
    # set. Persistent and destructive: --persistent and --backup-guard are required.
    "restore": ("f", False, "prompt 61 explicit factory restore"),
    # Fix round f2 (F-M6): the read-only re-read of the restore's backup groups, compareBackup against the node's
    # backup in firmware RAM and the typed prepareBackupReapply plan. No write; not attended.
    "backup-compare": ("c", False, "fix round f2 read-only backup compare"),
    "limits-snapshot": ("i", False, "prompt 77 read-only input, homing and soft-limit snapshot"),
    "input-trial": ("j", False, "prompt 77 one volatile DI change and same-node restore"),
    # Backlog S19: two fresh full reads, then AxisSession::acknowledgeStandstill on that pair when both report
    # released (2100 bit 4), not enabled (6041 bits 1 and 2 clear), 606C 0 and the same 6064. It retires the
    # session's possible-motion fences only; nothing is written, never an enable, a fault clear or motion.
    "acknowledge-standstill": ("k", False, "backlog S19 read-only standstill acknowledgment"),
}
# Read routes whose read effect on the drive is unknown, so an attendant may watch the fault LED before
# and after: --fault-led prompt asks, unobserved records that nobody looked.
FAULT_LED_ROUTES = ("readiness-actions", "readiness-history", "settings-2202", "io-di3")
# Attended routes that are not motion: one send counts one case, never motion weight. The two settings
# writes, and home, which writes nothing. Their send entries carry "settings": 1, the ledger's name for
# this class since the settings routes, kept so that earlier ledgers still read.
SETTINGS_ROUTES = ("settings-2202", "io-di3", "home", "velocity-target", "subdivision", "loop", "mode-probe",
                   "save", "restore", "input-trial")
# The 2300 commands (prompt 61), counted together per node against CAMPAIGN_SAVES_PER_NODE.
PERSISTENCE_LETTERS = ("s", "f")
# release's experiment words, as LICHUAN_C::ReleaseExperiment admits them: 0x0000 and 0x0006, nothing else.
RELEASE_EXPERIMENT_WORDS = (0x0000, 0x0006)
RELEASE_CYCLES = (1, 16)  # BenchRoute.cpp RELEASE_FIELDS: CYCLES and MODE_INTERVAL.
RELEASE_INTERVAL_MS = (100, 5000)
SETTINGS_LETTERS = frozenset(TRIALS[command][0] for command in SETTINGS_ROUTES)
# Attended routes that write nothing and are neither motion nor settings: the operator confirms attendance (or
# the user's waiver stands in), the line counts no motion or settings case and needs no campaign. The standstill
# acknowledgment retires the bench session's possible-motion fences on the drive's own fresh reads.
ATTENDED_READ_ROUTES = ("acknowledge-standstill",)
# PONG routes= of the line protocol this runner speaks: 3 added the CRC-32 field, 4 the rearm's
# predecessor, the move's relative base and the Q, W and L routes, 5 the D and J settings routes, the
# Z and C clears and the move's observer node, 6 the N, V and O routes of prompts 35 and 36, 7 the V line
# without the host's start and stop flags, which the firmware runs as the library's attended experiment, 8
# the F route (gate Q03's 60FF probe), 9 the V line's field after the identity, prompt 59's range probe, and
# the K route (one 2201 write), 10 the C line's last field, its reset method (2301 or 6040 bit 7), 11 the T route
# (one reviewed non-enabling 6040 word), 12 the V line's last field, prompt 59's reverse probe, 13 the l route (one
# 2500 loop selector write), 14 the explicit m/p/v change experiments, 15 the n moving NMT experiment, 16 the console's
# paired armings a and e (s2_bench_console.py), whose record waits for `d`, 17 the attended enable guard flags, 18
# the read-only snapshot i and the volatile input trial j, 19 the B4 host-window suffixes, 20 runtime node IDs and
# addressed retained records, 21 the stop interval field after the V and n lines' reverse field and before the v
# line's change fields, and the read-only standstill acknowledgment k (backlog S19). Other images refuse.
ROUTE_PROTOCOL = 21
TRAVEL_CASES = {"inside": 1, "outside": 2, "inward": 3, "outward-velocity": 4, "crossing": 5}
MOTION_ROUTES = frozenset(letter for letter, motion, _ in TRIALS.values() if motion)
# Routes whose line ends in a planned-stop tail of five fields, the first its kind.
STOP_ROUTES = ("position", "relative", "move")
STOP_LETTERS = frozenset(TRIALS[command][0] for command in STOP_ROUTES)
# A finite velocity always asks for its own stop at its due time: one more against stop, every line.
ALWAYS_STOP_ROUTES = ("velocity", "velocity-change", "velocity-nmt", "position-change")
# position-change cases 1..10 (BenchRoute.h ROUTE_POSITION_CHANGE_CASES). Cases 9 and 10 (2026-12-15, still
# protocol 21) write 6083 or 6084, the move's own 607A and 003F; an older image refuses them at parse.
POSITION_CHANGE_CASES = 10
ALWAYS_STOP_LETTERS = frozenset(TRIALS[command][0] for command in ALWAYS_STOP_ROUTES)
# StatusLayout numbers the library admits for a velocity's alarm and running reports (State.h); 3 is ZH57.
LAYOUTS = {"en86": 1, "zh86": 2, "op86": 4}
# Lichuan homing methods with an 86C sequence (EN86/ZH86 p13-15); numbers are profile-local.
HOME_METHODS = (17, 18, 24, 29)
# clear-alarm's reset method (protocol 10), as the C line numbers it: 2301 writes 2301 1 then 0 (EN86 p18, EDS);
# controlword writes 6040 0x0080 then 0x0000 (EN86/ZH86 p15, OP86 p13). No default: every record names it.
CLEAR_METHODS = {"2301": 1, "controlword": 2}
CLEAR_METHOD_BYTES = {"2301": ("2B 01 23 00 01 00 00 00", "2B 01 23 00 00 00 00 00"),
                      "controlword": ("2B 40 60 00 80 00 00 00", "2B 40 60 00 00 00 00 00")}
# velocity-target's value (BenchRoute.cpp PROBE_VALUE): EN86/ZH86 p13's 0..3000 rpm, its negation, and 3001,
# one above it, the range probe. No rate, unit or direction is claimed for any value.
VELOCITY_TARGET_RANGE = (-3000, 3001)
# controlword's reviewed set (BenchRoute.cpp REVIEWED_CONTROLWORDS), decimal on the T line. None has bits 0, 1 and
# 2 all set, which the CiA402 switch-on (0x0007) and enable-operation (0x000F) commands need; every other word is
# refused. Which of them moves the drive from low bits 000 to the released report is unmeasured.
CONTROLWORDS = {0x0000: "disable voltage", 0x0006: "shutdown", 0x000B: "quick stop",
                0x0080: "fault reset, a bit 7 edge from 0"}
CONTROLWORD_CYCLES = (1, 10)
CONTROLWORD_INTERVAL_MS = (100, 2000)
# The first entry's predecessor digest.
LEDGER_GENESIS = "0" * 64
STOP_KINDS = {"halt": 1, "quick": 2}
SIGNAL_SOURCES = {"statusword": 1, "monitor": 2}
COMPLETION_RULES = {"after-absence": 1, "after-acceptance": 2}
# The acknowledged latest word a rearm follows, of a finished record on that node.
PREDECESSORS = {"position-trigger": 1, "position-halt": 2, "relative-trigger": 3}
# A move's target: absolute, or a displacement with MoveEvidence::relativeBase ACTUAL or COMMANDED.
MOVE_BASES = {"absolute": 0, "actual": 1, "commanded": 2}
# 2202 codes as EN86/ZH86 p18 labels them; the EDS default 10 is not one.
SOFT_LIMIT_CODES = {"limits-off": 0, "after-homing": 1}
# The one DI3 change of io-di3: its function 0 (UNDEFINED) to 7 (USER0) and back, or its polarity bit.
DI3_CHANGES = {"function-user0": 1, "function-undefined": 2, "polarity-set": 3, "polarity-clear": 4}
# The firmware's record capacity, route cutoff margin and per-read budgets (BenchRoute.h).
ROUTE_TERMINALS = 128
ROUTE_DURATION_MS = 55000
ROUTE_OPERATION_MS = 5000
# Bound one expedited exchange by two intervals at the selected node's response timeout.
# Move and velocity admission also reserve their operation-specific setup and stop work.
MOVE_SERVICE_STEPS = 13
VELOCITY_SETUP_STEPS = 27
VELOCITY_WORD_MS = 10
VELOCITY_STOP_STEPS = 8
# Backlog S19: a mode 3 QUICK_STOP completes only on two released cycles in a row, so the library refuses a
# quick velocity plan whose time after due does not exceed the stop interval plus this many exchanges (the
# command and two seven-field cycles; Velocity.cpp check, VelocityError::TIME).
VELOCITY_QUICK_STOP_STEPS = 15
# Every velocity line's final-enable report window (backlog S17; BenchRoute.h ROUTE_VELOCITY_WINDOW_MS and
# ROUTE_VELOCITY_SPACING_MS): the attended experiment's chosen budget, never a drive timing. After word 15
# the run takes up to this many seven-field cycles more while word 7's report still shows.
VELOCITY_WINDOW_MS = 2000
VELOCITY_SPACING_MS = 300
VELOCITY_WINDOW_CYCLES = VELOCITY_WINDOW_MS // VELOCITY_SPACING_MS
# The scope every velocity line runs under (Velocity.h VelocityGate::ATTENDED_EXPERIMENT) and its bounds,
# VELOCITY_EXPERIMENT_MAXIMUM_RPM and VELOCITY_EXPERIMENT_MAXIMUM_DURATION_US are project limits.
VELOCITY_SCOPE = "ATTENDED_EXPERIMENT"
VELOCITY_EXPERIMENT_RPM = 60
VELOCITY_EXPERIMENT_DURATION_MS = 20000
# Prompt 59's range probe (Velocity.h VELOCITY_RANGE_PROBE_MAXIMUM_RPM, VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS):
# the same scope with the rate cap raised to twice the documented 3000 rpm and both ramps at least 200 ms.
# Project policy, never a drive range.
VELOCITY_RANGE_PROBE_RPM = 6000
VELOCITY_RANGE_PROBE_RAMP_MS = 200
VELOCITY_DOCUMENTED_RPM = 3000
# Prompt 59 item 4's reverse probe (Velocity.h VELOCITY_REVERSE_PROBE_SIGN_MARGIN_RPM): from the enable report on,
# a 606C against the command by more than this ends the run with its stop. Project policy, never a drive fact.
VELOCITY_REVERSE_SIGN_MARGIN_RPM = 2
# subdivision's 2201 value (Settings.h SUBDIVISION_MINIMUM, SUBDIVISION_MAXIMUM): the range both EN86/ZH86
# claims admit. 0..399 and 51201..65535 stay untested.
SUBDIVISION_RANGE = (400, 51200)
# loop's 2500 value (Tuning.h LoopMode, EN86/ZH86 p19), as prepareControlSettings admits it for CL86-C: 0..2.
LOOP_MODES = {0: "noneffective", 1: "open loop", 2: "closed loop"}
LOOP_RANGE = (0, 2)
# Packet 22's host campaign caps, across boots, applied only with --motion-caps (2026-11-17); the firmware's
# per-boot caps (BenchRoute RouteCaps) are off by default too.
CAMPAIGN_MOTION_TOTAL = 12
CAMPAIGN_PER_CASE = 3
# Prompt 61, decision 2: saves (2300 writes) per node across every run of a campaign, summed from the ledger's
# send entries; RouteCaps::campaign() persistencePerNode is the same 4 per boot. Project policy against unknown
# flash endurance, never a manufacturer limit; refused under --motion-caps, counted always.
CAMPAIGN_SAVES_PER_NODE = 4
SHAFT = {"FREE": 1, "HOLDING": 2}
# The enable line's start field (BenchRoute.cpp START, EnableStart in Actions.h).
ENABLE_STARTS = {"NO_MOTION_WRITE_RECORDED": 1, "RELEASED": 2}
# Start 2's own QUICK_STOP after a failure once word 15 may have reached the drive (BenchRoute.cpp
# ENABLE_STOP_MS, ENABLE_STOP_INTERVAL_MS): record 2108's planned stop budget, application policy. Every start 2
# line reserves its terminals and time, so 10000/800, which fits start 1, is refused as capacity.
ENABLE_STOP_MS = 1500
ENABLE_STOP_INTERVAL_MS = 500
# The measured power-up start's shaft basis (fix round c): none, because the library judges the fresh report
# alone and consults no shaft observation.
POWER_UP_SHAFT_BASIS = ("measured power-up start (EnableGate::MEASURED, EnableStart::POWER_UP): the fresh report "
                        "alone decides; no shaft observation is consulted or asked")
# A released start's shaft basis, stored instead of a typed answer: the drive's own released report.
RELEASED_SHAFT_BASIS = ("read from the drive's released start report (2100 bit 4 set: the power stage is off) at the "
                        "user's instruction of 2026-11-10, 'do not ask if holding or not, read it'; never felt")
PING_TIMEOUT_S = 3.0
CAPTURE_LIMIT = 1 << 20
UNOBSERVED = "unattended: not observed"


class Refused(RuntimeError):
    """Nothing was sent: the message names the fact that failed."""


class RealBackend:
    """pyserial, imported only here so that --dry-run and the tests never touch it."""

    def comports(self):
        from serial.tools import list_ports
        return list_ports.comports()

    def open(self, device, baud=BAUD):
        import serial
        port = serial.Serial(port=None, baudrate=baud, timeout=0.05, write_timeout=1)
        # Set before opening, so that opening drives neither EN nor BOOT.
        port.dtr = port.rts = False
        port.port = device
        port.open()
        return port


class RealClock:
    def utc(self):
        return datetime.now(timezone.utc).isoformat()

    def monotonic(self):
        import time
        return time.monotonic()


def check_identity(port, serial_number, ports, trial):
    """Exactly the named device on exactly the named port; a trial also needs the recorded fixture."""
    if trial and serial_number != FIXTURE["usb_serial"]:
        raise Refused("USB serial %s is not the recorded fixture %s" % (serial_number, FIXTURE["usb_serial"]))
    named = [item for item in ports if item.device.lower() == port.lower()]
    if len(named) != 1 or named[0].serial_number != serial_number or \
            (named[0].vid, named[0].pid) != (FIXTURE["vid"], FIXTURE["pid"]):
        raise Refused("port is not the uniquely selected ESP-Prog2")
    return {"port": named[0].device, "serial": named[0].serial_number, "vid": named[0].vid, "pid": named[0].pid}


def _within(parser, name, value, low, high):
    if value is None:
        parser.error("--%s is required for this route" % name)
    if not low <= value <= high:
        parser.error("--%s must be %d..%d" % (name, low, high))
    return value


def _stop_fields(args, parser, cycles):
    """The planned-stop tail shared by position and move: none names nothing, a stop names everything."""
    if args.stop_kind is None:
        parser.error("--stop-kind is required for this route (none, halt or quick)")
    if args.stop_kind == "none":
        if any(v is not None for v in (args.stop_after, args.stop_deadline_ms, args.stop_best_effort_ms,
                                       args.stop_interval_ms)):
            parser.error("--stop-kind none takes no other stop argument")
        return [0, 0, 0, 0, 0]
    deadline = _within(parser, "stop-deadline-ms", args.stop_deadline_ms, 1, 55000)
    best = _within(parser, "stop-best-effort-ms", args.stop_best_effort_ms, 0, 55000)
    if best and best < deadline:
        parser.error("--stop-best-effort-ms must be 0 or at least --stop-deadline-ms")
    return [STOP_KINDS[args.stop_kind], _within(parser, "stop-after", args.stop_after, 1, cycles),
            deadline, best, _within(parser, "stop-interval-ms", args.stop_interval_ms, 10, 10000)]


def _signal(parser, args, name):
    """One host-reviewed move signal: source, nonzero mask and a value inside it. Never defaulted."""
    source = getattr(args, name + "_source")
    if source is None:
        parser.error("--%s-source is required for this route (statusword or monitor)" % name)
    mask = _within(parser, name + "-mask", getattr(args, name + "_mask"), 1, 0xFFFF)
    value = _within(parser, name + "-value", getattr(args, name + "_value"), 0, 0xFFFF)
    if value & ~mask:
        parser.error("--%s-value has bits outside --%s-mask" % (name, name))
    return [SIGNAL_SOURCES[source], mask, value]


def input_baseline(path, node, serial, whole_snapshot=False):
    """Load a verified, released B1 capture and its input words or complete read-only image."""
    import s2_evidence

    with (path / "request.json").open("rb") as source:
        request = source.read(32769)
    with (path / "rx.bin").open("rb") as source:
        data = source.read(CAPTURE_LIMIT + 1)
    if len(request) > 32768 or len(data) > CAPTURE_LIMIT:
        raise ValueError("the baseline exceeds the capture size bound")
    meta = json.loads(request)
    if not isinstance(meta, dict) or not isinstance(meta.get("image"), dict):
        raise ValueError("the baseline lacks its capture and firmware metadata")
    if (meta.get("command"), meta.get("node"), meta.get("serial")) != ("limits-snapshot", node, serial):
        raise ValueError("the baseline must be a limits-snapshot of the same fixture and node")
    image = meta.get("image", {}).get("elf")
    if not isinstance(image, str) or re.fullmatch(r"[a-fA-F0-9]{64}", image) is None:
        raise ValueError("the baseline must identify its firmware image")
    report = s2_evidence.replay_bytes(data, meta, str(path))
    if report.verdict != "complete" or report.trace_lost or report.tail_lost:
        raise ValueError("the baseline must contain complete verified evidence")
    state = next((r.values for r in report.records if r.kind == "TRIAL_LAST" and r.status == "parsed"), {})
    results = [r.values for r in report.records if r.kind == "RESULT" and r.status == "parsed"]
    for field in ("1001", "603f", "2100", "6041", "6061", "6064", "606c"):
        observed = next((r for r in results if r["object"] == [int(field, 16), 0]), None)
        if observed is None or state.get(field) != int.from_bytes(
                bytes.fromhex(observed["data"])[:observed["size"]], "little", signed=field in ("6064", "606c")):
            raise ValueError("the baseline state summary differs from its upload of " + field)
    if not s2_evidence.input_released_still(state):
        raise ValueError("the baseline must show released standstill without a current error")
    fields = [r for r in results if r["object"][0] == 0x2400]
    if [v["object"][1] for v in fields] != list(range(9)):
        raise ValueError("the baseline lacks the nine original 2400 words")
    if whole_snapshot:
        return [(v["object"], v["size"], v["data"]) for v in results], image.lower()
    return [int.from_bytes(bytes.fromhex(value["data"])[:2], "little") for value in fields], image.lower()


def check_b4_final(path, node, serial, values, image):
    observed, firmware = input_baseline(path, node, serial, whole_snapshot=True)
    if observed != values or firmware != image:
        raise ValueError("the B1 readback changed")


def trial_line(args, parser):
    """The firmware's parseRouteCommand text, with the same ranges, from explicit arguments only."""
    node = _within(parser, "node", args.node, 1, 127)
    trial = _within(parser, "trial", args.trial, 1, 0xFFFFFFFF)
    fields = [node, trial]
    if args.command == "input-trial":
        isolated = args.input_edit == "isolated-polarity"
        terminal = _within(parser, "input", args.input, 0 if isolated else 3, 2 if isolated else 6)
        if isolated and not args.attended:
            parser.error("isolated O2 requires current attendance")
        if args.input_baseline is None or args.input_edit is None:
            parser.error("input-trial requires --input-baseline and --input-edit")
        kind = 2 if isolated else int(args.input_edit == "polarity")
        value = _within(parser, "value", args.value, 0, 1 if kind else 13)
        if not kind and 4 <= value <= 6:
            parser.error("input-trial does not assign function codes 4..6")
        try:
            from s2_evidence import input_trial_candidate
            baseline, args.input_image = input_baseline(args.input_baseline, node, args.serial)
            input_trial_candidate(baseline, terminal, kind, value)
        except (OSError, ValueError, TypeError, KeyError) as error:
            parser.error("input-trial baseline: %s" % error)
        fields += [1, terminal, kind, value, *baseline]
    elif args.command in ("mode1", "mode3"):
        fields += [1, _within(parser, "cycles", args.cycles, 1, 10), _within(parser, "interval-ms", args.interval_ms, 100, 5000)]
    elif args.command == "mode-probe":
        mode = _within(parser, "mode-raw", args.mode_raw, 1, 10)
        if mode not in (1, 2, 3, 4, 7, 8, 9, 10):
            parser.error("--mode-raw permits probes2/4/7/8/9/10 or explicit restoration1/3")
        fields += [1, mode, _within(parser, "cycles", args.cycles, 1, 10),
                   _within(parser, "interval-ms", args.interval_ms, 100, 5000)]
    elif args.command in ("velocity", "velocity-change", "velocity-nmt"):
        if args.kind is None:
            parser.error("--kind is required for this route: the stop the run asks for at its due time (halt or quick)")
        if args.layout is None:
            parser.error("--layout is required for this route (%s): the record's statusword dialect" %
                         ", ".join(sorted(LAYOUTS)))
        duration = _within(parser, "duration-ms", args.duration_ms, 1, 55000)
        deadline = _within(parser, "deadline-ms", args.deadline_ms, 1, 55000)
        if duration >= deadline:
            parser.error("--duration-ms must be below --deadline-ms: the run's own stop settles after it")
        # The firmware's rate field (BenchRoute.cpp VELOCITY_RPM, routePlanValid): 1..3000, or up to the range
        # probe's ceiling with its flag. The scope's own caps, 60 and 6000, are check_bounds' refusals.
        top = VELOCITY_RANGE_PROBE_RPM if args.range_probe else VELOCITY_DOCUMENTED_RPM
        fields += [1, _within(parser, "rpm", args.rpm, 1, top),
                   _within(parser, "ramp-up-ms", args.ramp_up_ms, 1, 2000),
                   _within(parser, "ramp-down-ms", args.ramp_down_ms, 1, 2000), duration,
                   _within(parser, "interval-ms", args.interval_ms, 20, 5000), deadline, STOP_KINDS[args.kind],
                   _within(parser, "record", args.record, 1, 0xFFFFFFFF), LAYOUTS[args.layout]]
        for name, high in (("device-type", 0xFFFFFFFF), ("hardware-version", 0xFFFF), ("software-version", 0xFFFF),
                           ("vendor-id", 0xFFFFFFFF), ("product-code", 0xFFFFFFFF), ("revision", 0xFFFFFFFF),
                           ("model-code", 0xFFFF), ("firmware-code", 0xFFFF)):
            fields.append(_within(parser, name, getattr(args, name.replace("-", "_")), 0, high))
        fields.append(1 if args.range_probe else 0)  # Protocol 9: the field after the identity.
        fields.append(1 if args.reverse else 0)  # Protocol 12: the reverse probe.
        # Protocol 21 (backlog S19): the interval between the run's own stop checks at or after its due time,
        # VelocityOptions::stopPollIntervalUs in ms; 0 (no --stop-interval-ms) keeps --interval-ms.
        fields.append(0 if args.stop_interval_ms is None else
                      _within(parser, "stop-interval-ms", args.stop_interval_ms, 10, 10000))
        if args.command == "velocity-nmt" and (args.range_probe or args.reverse or args.kind != "quick" or
                not 6 <= fields[3] <= 30 or fields[7] < 4000 or fields[1] > (0xFFFFFFFF - 1) // 2):
            parser.error("velocity-nmt requires 6..30 rpm, interval>=4000ms and quick stop; no range/reverse probe")
        if args.command == "velocity-change":
            if args.range_probe or args.reverse:
                parser.error("velocity-change refuses range/reverse probes")
            fields += [_within(parser, "change-rpm", args.change_rpm, 1, 60),
                       _within(parser, "change-after-ms", args.change_after_ms, 1, min(19999, duration - 1))]
    elif args.command == "home":
        if args.method is None or args.method not in [str(m) for m in HOME_METHODS]:
            parser.error("--method is required for this route (%s)" % ", ".join(str(m) for m in HOME_METHODS))
        fields += [1, int(args.method), _within(parser, "search-rpm", args.search_rpm, 1, 3000),
                   _within(parser, "creep-rpm", args.creep_rpm, 1, 3000),
                   _within(parser, "ramp-ms", args.ramp_ms, 1, 2000),
                   _within(parser, "offset", args.offset, -1000000, 1000000)]
    elif args.command == "enable":
        released = released_start(args)
        if int(bool(args.no_motion_write_recorded)) + int(bool(args.released)) != 1:
            parser.error("enable needs exactly one start: --no-motion-write-recorded (the trial log shows no "
                         "6040, target, ramp or mode write since power-up other than one acknowledged 6060=1) or "
                         "--released (the drive reads the released standstill; the firmware and library check that "
                         "report, the operator owns the rest)")
        # Start 1, the measured power-up start (fix round c): 0, no observation, never asked; only a relayed one
        # replaces it. Start 2: FREE, the released start report's own basis, never asked.
        start = ENABLE_STARTS["RELEASED" if released else "NO_MOTION_WRITE_RECORDED"]
        fields += [1, start, SHAFT["FREE"] if released else 0,
                   _within(parser, "status", args.status, 0, 0xFFFF),
                   _within(parser, "position-target", args.position_target, -2**31, 2**31 - 1),
                   _within(parser, "velocity-target", args.velocity_target, -2**31, 2**31 - 1),
                   _within(parser, "deadline-ms", args.deadline_ms, 1, 55000),
                   _within(parser, "interval-ms", args.interval_ms, 10, 10000)]
    elif args.command == "stop":
        if args.kind is None:
            parser.error("--kind is required for this route")
        deadline = _within(parser, "deadline-ms", args.deadline_ms, 1, 55000)
        best = _within(parser, "best-effort-ms", args.best_effort_ms, 0, 55000)
        if best and best < deadline:
            parser.error("--best-effort-ms must be 0 or at least --deadline-ms")
        fields += [1, STOP_KINDS[args.kind], deadline, best, _within(parser, "interval-ms", args.interval_ms, 10, 10000)]
    elif args.command == "position-change":
        if args.stop_kind not in ("halt", "quick"):
            parser.error("position-change requires --stop-kind halt or quick")
        case = _within(parser, "change-case", args.change_case, 1, POSITION_CHANGE_CASES)
        if case in (1, 2, 3, 8) and args.stop_kind != "quick":
            parser.error("bare-change experiments require quick stop; HALT history is not established")
        cycles = _within(parser, "cycles", args.cycles, 3, 16)
        after = _within(parser, "change-after-cycle", args.change_after_cycle, 1, cycles - 2)
        duration = _within(parser, "duration-ms", args.duration_ms, 1000, 20000)
        sd = _within(parser, "stop-deadline-ms", args.stop_deadline_ms, 1, 10000)
        be = _within(parser, "stop-best-effort-ms", args.stop_best_effort_ms, sd, 10000)
        fields += [1, _within(parser, "start-position", args.start_position, -1000000, 999999),
                   _within(parser, "target", args.target, -999999, 1000000),
                   # First prompt52 fixture experiment policy; firmware's native range is wider.
                   _within(parser, "rpm", args.rpm, 1, 60),
                   _within(parser, "ramp-up-ms", args.ramp_up_ms, 1, 2000),
                   _within(parser, "ramp-down-ms", args.ramp_down_ms, 1, 2000), case, after,
                   _within(parser, "change-value", args.change_value, 0, 2000),
                   _within(parser, "replacement-target", args.replacement_target, -1000000, 1000000),
                   duration, cycles, _within(parser, "interval-ms", args.interval_ms, 20, 5000),
                   STOP_KINDS[args.stop_kind], sd, be,
                   _within(parser, "stop-interval-ms", args.stop_interval_ms, 10, 10000)]
        if fields[4] <= fields[3]:
            parser.error("position-change requires a forward absolute endpoint")
        if case in (1, 5) and not 1 <= fields[10] <= 60:
            parser.error("speed change requires --change-value 1..60 rpm")
        if case in (2, 3, 9, 10) and not 1 <= fields[10] <= 2000:
            parser.error("ramp change requires --change-value 1..2000 ms")
        if case in (4, 6, 7, 8) and fields[10] != 0:
            parser.error("this change case requires --change-value 0")
        if case in (6, 7, 8):
            # The live firmware also proves the replacement ahead of its fresh actual position.
            # A shorter endpoint ahead of that position is a valid separate experiment.
            if fields[11] <= fields[3]:
                parser.error("replacement endpoint must be ahead of the reviewed start position")
        elif fields[11] != 0:
            parser.error("this change case requires --replacement-target 0")
    elif args.command in ("position", "relative"):
        if args.stop_kind is None:
            parser.error("--stop-kind is required for this route (none, halt or quick)")
        cycles = _within(parser, "cycles", args.cycles, 1, 16)
        target = _within(parser, "target", args.target, -1000000, 1000000)
        if args.command == "relative" and not target:
            parser.error("--target is the relative displacement: nonzero")
        fields += [1, _within(parser, "start-position", args.start_position, -2**31, 2**31 - 1), target,
                   _within(parser, "rpm", args.rpm, 0, 3000),
                   _within(parser, "ramp-up-ms", args.ramp_up_ms, 0, 2000),
                   _within(parser, "ramp-down-ms", args.ramp_down_ms, 0, 2000), cycles,
                   _within(parser, "interval-ms", args.interval_ms, 20, 5000)]
        fields += _stop_fields(args, parser, cycles)
        if args.trigger_response_us is not None:
            # Prompt 55 (bench item e): the trigger word's own response budget, the line's optional last
            # field. Below the drive's reply time it forces that one frame's timeout; nothing resends it.
            fields.append(_within(parser, "trigger-response-us", args.trigger_response_us, 100, 250000))
    elif args.command == "rearm":
        if args.predecessor is None:
            parser.error("--predecessor is required for this route (%s)" % ", ".join(PREDECESSORS))
        fields += [1, PREDECESSORS[args.predecessor], _within(parser, "cycles", args.cycles, 1, 16),
                   _within(parser, "interval-ms", args.interval_ms, 20, 5000)]
    elif args.command == "settings-2202":
        if args.soft_limit_code is None:
            parser.error("--soft-limit-code is required for this route (%s)" % ", ".join(SOFT_LIMIT_CODES))
        fields += [1, SOFT_LIMIT_CODES[args.soft_limit_code]]
    elif args.command == "io-di3":
        if args.di3_change is None:
            parser.error("--di3-change is required for this route (%s)" % ", ".join(DI3_CHANGES))
        fields += [1, DI3_CHANGES[args.di3_change]]
    elif args.command == "velocity-target":
        fields += [1, _within(parser, "value", args.value, *VELOCITY_TARGET_RANGE)]
    elif args.command == "controlword":
        if args.word is None:
            parser.error("--word is required for this route: one of %s" % _reviewed_words())
        if args.word not in CONTROLWORDS:
            parser.error("--word 0x%04X is refused: only the reviewed non-enabling words %s; never 0x0007, 0x000F, "
                         "0x001F, 0x010F or another word that could switch on or enable" %
                         (args.word & 0xFFFFFFFF, _reviewed_words()))
        fields += [1, args.word, _within(parser, "cycles", args.cycles, *CONTROLWORD_CYCLES),
                   _within(parser, "interval-ms", args.interval_ms, *CONTROLWORD_INTERVAL_MS)]
    elif args.command == "subdivision":
        fields += [1, _within(parser, "value", args.value, *SUBDIVISION_RANGE)]
    elif args.command == "save":
        if not args.persistent:
            parser.error("save writes the drive's stored parameters (2300=2): --persistent is required to state that "
                         "a persistent write is intended")
        fields += [1]
    elif args.command == "acknowledge-standstill":
        fields += [1]  # BenchRoute.cpp SAVE_FIELDS: node, trial, attended.
        if args.acknowledge_fault:
            fields += [1]  # The optional last field: also acknowledge the session's fault fence (A3).
    elif args.command == "restore":
        if not args.persistent:
            parser.error("restore writes the drive's stored parameters (2300=1, restore factory settings): --persistent "
                         "is required to state that a persistent write is intended")
        if not args.backup_guard:
            parser.error("restore runs only with its backup guard set: --backup-guard is required to state that the "
                         "route records the node's backup first and the library refuses the restore before TX "
                         "without it")
        fields += [1]
        if args.replace_backup:
            fields += [1]  # The optional last field: replace a backup whose restore may have taken effect.
    elif args.command == "loop":
        fields += [1, _within(parser, "value", args.value, *LOOP_RANGE)]
    elif args.command == "motor-release":
        # Without --experiment the library's table alone chooses the word, so none is given; with it only the
        # library's two experiment words, refused here before anything is sent otherwise.
        if args.experiment and args.word is None:
            parser.error("--word is required with --experiment: 0x0000 or 0x0006")
        if not args.experiment and args.word is not None:
            parser.error("--word belongs to motor-release only with --experiment; the measured table chooses the word")
        word = args.word if args.experiment else 0
        if word not in RELEASE_EXPERIMENT_WORDS:
            parser.error("--word 0x%04X is refused: the release experiment writes 0x0000 or 0x0006 only "
                         "(LICHUAN_C::ReleaseExperiment)" % (word & 0xFFFFFFFF))
        fields += [1, 1 if args.experiment else 0, word, _within(parser, "cycles", args.cycles, *RELEASE_CYCLES),
                   _within(parser, "interval-ms", args.interval_ms, *RELEASE_INTERVAL_MS)]
    elif args.command in ("counter-zero", "clear-alarm"):
        fields += [1, _within(parser, "deadline-ms", args.deadline_ms, 1, 55000),
                   _within(parser, "interval-ms", args.interval_ms, 10, 10000)]
        if args.command == "clear-alarm":
            if args.method not in CLEAR_METHODS:
                parser.error("--method is required for this route (%s): the reset it writes" %
                             " or ".join(CLEAR_METHODS))
            fields.append(CLEAR_METHODS[args.method])
    elif args.command == "released-quick":
        fields += [1, _within(parser, "cycles", args.cycles, 1, 16),
                   _within(parser, "interval-ms", args.interval_ms, 20, 5000)]
    elif args.command == "word67":
        fields += [1, _within(parser, "word6-cycles", args.word6_cycles, 1, 4),
                   _within(parser, "word7-cycles", args.word7_cycles, 1, 16),
                   _within(parser, "interval-ms", args.interval_ms, 20, 5000)]
    elif args.command == "move":
        if args.stop_kind is None:
            parser.error("--stop-kind is required for this route (none, halt or quick)")
        if args.rule is None:
            parser.error("--rule is required for this route (after-absence or after-acceptance)")
        start = _within(parser, "start-position", args.start_position, -2**31, 2**31 - 1)
        target = _within(parser, "target", args.target, -1000000, 1000000)
        base = MOVE_BASES[args.move_base or "absolute"]
        if base == 0 and args.base_position is not None:
            parser.error("--base-position belongs to --move-base commanded")
        if base == 1 and args.base_position not in (None, start):
            parser.error("--move-base actual takes its base from --start-position, the 6064 both reads show")
        if base == 2 and args.base_position is None:
            parser.error("--move-base commanded needs --base-position, the reviewed commanded position")
        if base and not target:
            parser.error("--target is the relative displacement: nonzero")
        witness = 0 if base == 0 else start if base == 1 else _within(
            parser, "base-position", args.base_position, -2**31, 2**31 - 1)
        fields += [1, start, target,
                   _within(parser, "rpm", args.rpm, 1, 3000),
                   _within(parser, "ramp-up-ms", args.ramp_up_ms, 1, 2000),
                   _within(parser, "ramp-down-ms", args.ramp_down_ms, 1, 2000),
                   _within(parser, "deadline-ms", args.deadline_ms, 1, 55000),
                   _within(parser, "interval-ms", args.interval_ms, 20, 5000),
                   _within(parser, "record", args.record, 1, 0xFFFFFFFF)]
        fields += _signal(parser, args, "accept") + _signal(parser, args, "complete")
        fields += [COMPLETION_RULES[args.rule]]
        for name, high in (("device-type", 0xFFFFFFFF), ("hardware-version", 0xFFFF), ("software-version", 0xFFFF),
                           ("vendor-id", 0xFFFFFFFF), ("product-code", 0xFFFFFFFF), ("revision", 0xFFFFFFFF),
                           ("model-code", 0xFFFF), ("firmware-code", 0xFFFF)):
            fields.append(_within(parser, name, getattr(args, name.replace("-", "_")), 0, high))
        observer = 0 if args.observer is None else _within(parser, "observer", args.observer, 1, 127)
        if observer == node:
            parser.error("--observer is the other node, never the moving one")
        fields += [base, witness, observer]
        fields += _stop_fields(args, parser, 16)
    if args.command != "position-change" and any(getattr(args, key) is not None for key in
            ("change_case", "change_after_cycle", "change_value", "replacement_target")):
        parser.error("position change fields belong to position-change")
    if args.command != "velocity-change" and any(getattr(args, key) is not None for key in
            ("change_rpm", "change_after_ms")):
        parser.error("velocity change fields belong to velocity-change")
    if args.command != "mode-probe" and args.mode_raw is not None:
        parser.error("--mode-raw belongs to mode-probe")
    if args.command != "move" and (args.move_base is not None or args.base_position is not None or
                                   args.observer is not None):
        parser.error("--move-base, --base-position and --observer belong to move")
    if args.command != "rearm" and args.predecessor is not None:
        parser.error("--predecessor belongs to rearm")
    if args.command not in ("position", "relative") and args.trigger_response_us is not None:
        parser.error("--trigger-response-us belongs to position and relative")
    if args.command != "settings-2202" and args.soft_limit_code is not None:
        parser.error("--soft-limit-code belongs to settings-2202")
    if args.command != "io-di3" and args.di3_change is not None:
        parser.error("--di3-change belongs to io-di3")
    if args.command not in ("velocity", "velocity-change", "velocity-nmt", "position-change") and any(getattr(args, name) is not None for name in ("duration_ms", "layout")):
        parser.error("--duration-ms and --layout belong to velocity")
    if args.command != "home" and any(getattr(args, name) is not None for name in
                                      ("search_rpm", "creep_rpm", "ramp_ms", "offset")):
        parser.error("--search-rpm, --creep-rpm, --ramp-ms and --offset belong to home")
    if args.command not in ("home", "clear-alarm") and args.method is not None:
        parser.error("--method belongs to home and clear-alarm")
    if args.command not in ("velocity-target", "subdivision", "loop", "input-trial") and args.value is not None:
        parser.error("--value belongs to velocity-target, subdivision, loop or input-trial")
    if args.command not in ("controlword", "motor-release") and args.word is not None:
        parser.error("--word belongs to controlword and motor-release")
    if args.command != "motor-release" and args.experiment:
        parser.error("--experiment belongs to motor-release")
    if args.command not in ("save", "restore") and args.persistent:
        parser.error("--persistent belongs to save and restore")
    if args.command != "restore" and args.backup_guard:
        parser.error("--backup-guard belongs to restore")
    if args.command != "restore" and args.replace_backup:
        parser.error("--replace-backup belongs to restore")
    if args.command != "acknowledge-standstill" and args.acknowledge_fault:
        parser.error("--acknowledge-fault belongs to acknowledge-standstill")
    if args.stop_interval_ms is not None and args.command not in STOP_ROUTES + (
            "position-change", "velocity", "velocity-change", "velocity-nmt"):
        parser.error("--stop-interval-ms belongs to position, relative, move, position-change and the velocity routes")
    if args.command != "velocity" and args.range_probe:
        parser.error("--range-probe belongs to velocity")
    if args.command != "velocity" and args.reverse:
        parser.error("--reverse belongs to velocity")
    if args.command != "enable" and args.released:
        parser.error("--released belongs to enable")
    if args.command not in FAULT_LED_ROUTES and args.fault_led is not None:
        parser.error("--fault-led belongs to %s" % " and ".join(FAULT_LED_ROUTES))
    if args.command in FAULT_LED_ROUTES and args.fault_led is None:
        parser.error("--fault-led is required: prompt, or unobserved when nobody can see the drive")
    flags = int(args.allow_pulse_limit_experiment) | (int(args.word_seven_release_experiment) << 1)
    if args.cancel_at_seven:
        if args.command != "enable" or not args.attended or not args.released or flags != 2:
            parser.error("cancel-at-seven needs attended released enable and explicit guard release")
        flags = 6
    if flags:
        if args.command not in ("velocity", "enable") or args.unattended_waiver:
            parser.error("guard experiments require an attendant at an enable or velocity trial")
        if args.allow_pulse_limit_experiment and (args.command != "velocity" or not args.range_probe):
            parser.error("--allow-pulse-limit-experiment requires velocity --range-probe")
        fields.append(flags)
    if args.travel_case:
        case = TRAVEL_CASES[args.travel_case]
        if args.command != ("move" if case <= 3 else "velocity") or args.travel_window is None:
            parser.error("--travel-case requires its motion route and --travel-window MIN MAX")
        if not args.unattended_waiver or not args.waiver_covers_motion or args.b4_baseline is None:
            parser.error("B4 needs --unattended-waiver, --waiver-covers-motion and --b4-baseline")
        lo, hi = args.travel_window
        if not -2**31 <= lo <= hi < 2**31 or args.rpm > 60 or flags or args.reverse or args.range_probe:
            parser.error("B4 needs an ordered I32 window and 1..60 rpm without experiment overrides")
        if case <= 3:
            if (args.stop_kind == "none" or args.move_base not in (None, "absolute") or args.observer or
                    args.deadline_ms > 3000 or max(fields[-3:-1]) > 3000 or args.target == args.start_position or
                    (lo <= args.target <= hi) != (case != 2) or (lo <= args.start_position <= hi) != (case != 3)):
                parser.error("B4 move needs the case's absolute start and endpoint, a planned stop and at most 3000 ms each")
        elif (args.duration_ms > 3000 or args.deadline_ms - args.duration_ms > 3000 or
              args.rpm * args.deadline_ms > 15000):
            parser.error("B4 velocity needs at most 3000 ms each for run and stop, and at most a quarter "
                         "motor turn at the requested speed through the final cutoff")
        fields.extend((case, lo, hi))
    elif args.travel_window is not None:
        parser.error("--travel-window requires --travel-case")
    return fields


def _reviewed_words():
    return ", ".join("0x%04X (%s)" % item for item in sorted(CONTROLWORDS.items()))


def sign_line(body):
    """The T line with its integrity field: CRC-32 (zlib, IEEE) of every byte before ",K"."""
    return "%s,K%08x" % (body, zlib.crc32(body.encode("ascii")))


def encode(command, fields):
    return (sign_line("T%s%s" % (TRIALS[command][0], ",".join(str(v) for v in fields))) + "\n").encode("ascii")


def _stop_tail(command, fields):
    """The planned-stop tail of a position, relative or move line: its last five fields, before position's
    and relative's optional trigger response field (prompt 55) when the line has one."""
    if command in ("position", "relative") and len(fields) > 10:
        return fields[10:15]
    return fields[-8:-3] if command == "move" and len(fields) == 37 else fields[-5:]


def motion_weight(command, fields):
    """Motion admissions this line counts, as the firmware counts them: one, plus a planned stop, or the
    stop a velocity always asks for itself."""
    if not TRIALS[command][1]:
        return 0, 0
    stop = 1 if command in ALWAYS_STOP_ROUTES or (command in STOP_ROUTES and _stop_tail(command, fields)[0]) else 0
    return 1 + stop, stop


def _stop_terminals(deadline, interval):
    """A session stop: its word, a seven-field cycle at once and one per interval to its deadline (a
    QUICK_STOP observing standstill reads 6064 and 606C too), and a held best-effort pair."""
    return 1 + 7 * (1 + deadline // interval) + 2


def _velocity_stop_ms(fields):
    """A V or n line's stop interval field (protocol 21, the 23rd), 0 for the run's own interval; None for an n
    line from protocol 20 or earlier, which has no such field. fields is a line this runner built, with or
    without its guard or B4 suffix: an older V line with guard flags also has 23 fields."""
    return fields[22] if len(fields) > 22 else None


def plan_bounds(command, fields, response_timeout_us=None):
    """(terminals, milliseconds) at most, as BenchRoute's terminalBound and durationBound count them, so
    that oversized plans are refused before sending. With no live node timeout, duration includes
    only its timing-independent part. fields is the line after T and its letter, without the CRC."""
    if (command == "move" and len(fields) == 37) or (command == "velocity" and len(fields) == 26):
        terminals, duration = plan_bounds(command, fields[:-3], response_timeout_us)
        return terminals + (31 if command == "move" else 22), duration
    if command in ("readiness-actions", "readiness-io", "readiness-tuning", "readiness-history"):
        return {"readiness-actions": 22, "readiness-io": 37, "readiness-tuning": 45, "readiness-history": 16}[command], 0
    if command == "settings-2202":
        return 4 + 5 + 1 + 4, 0  # SOFT_LIMITS, STATUS and MONITORS, the write, the readback.
    if command == "io-di3":
        return 9 + 5 + 1 + 9 + 4, 0  # The input group, the state, the write, the readback, 2101 and 60FD.
    if command == "limits-snapshot":
        return 9 + 9 + 10 + 6 + 4, 0  # Identity, DI config, state with 60FD, homing, soft limits.
    if command == "input-trial":
        return 107, 300
    if command == "subdivision":
        return 2 + 5 + 1 + 2 + 2, 0  # DRIVER, STATUS and MONITORS, the 2201 write, the readback, DRIVER again.
    if command == "loop":
        return 2 + 5 + 1 + 2 + 2, 0  # CONTROL, STATUS and MONITORS, the 2500 write, the readback, CONTROL again.
    if command == "save":
        # Identity, STATUS and MONITORS, MOTION_PARAMETERS, 2300, the one 2300 download, 2300 (prompt 61).
        return 9 + 5 + 3 + 1 + 1 + 1, 0
    if command == "restore":
        # DRIVER, SOFT_LIMITS, IO_INPUT_CONFIGURATION, CONTROL (the backup), identity, STATUS and MONITORS,
        # MOTION_PARAMETERS, 2300, the one 2300 download, 2300 (BenchRoute.cpp terminalBound).
        return 2 + 4 + 9 + 2 + 9 + 5 + 3 + 1 + 1 + 1, 0
    if command == "backup-compare":
        return 2 + 4 + 9 + 2 + 3, 0  # The backup's five groups again; no write (BenchRoute.cpp terminalBound).
    if command == "acknowledge-standstill":
        return 9 + 9, 0  # Two full reads; the acknowledgment itself sends nothing (BenchRoute.cpp terminalBound).
    # BenchRoute::modeSelectSpanMs truncates after computing the full eight-exchange budget.
    mode_select_ms = 8 * 2 * (response_timeout_us or 0) // 1000
    if command == "motor-release":
        cycles, interval = fields[5:7]
        # Identity (prompt 57), CONTROL (2500, 2501), the full read, the one word, at most the stated
        # seven-field cycles and one of margin, within the mode select's span (BenchRoute.cpp terminalBound
        # and durationBound).
        return 9 + 2 + 9 + 1 + 7 * (cycles + 1), mode_select_ms + cycles * interval
    if command == "mode1":
        cycles, interval = fields[3:5]
        # Identity (prompt 57), the readiness reads less their image, a second full read, then the typed mode
        # select: its 6060 and at most the stated seven-field cycles plus one of margin, within its write and
        # one cycle at the configured binding timeout and the stated intervals.
        return 9 + 15 + 9 + 1 + 7 * (cycles + 1), mode_select_ms + cycles * interval
    if command == "mode-probe":
        cycles, interval = fields[4:6]
        return 9 + 9 + 1 + 9 + 7 * (cycles - 1), cycles * interval
    if command == "mode3":
        cycles, interval = fields[3:5]
        # Identity (prompt 57), two full reads, then the typed mode select, bounded as mode1's.
        return 9 + 9 + 9 + 1 + 7 * (cycles + 1), mode_select_ms + cycles * interval
    if command == "position-change":
        return (2 + 9 + 3 + 1 + 5 + 2 + 7 + 4 + 7 * fields[13] + _stop_terminals(fields[16], fields[18]),
                fields[12] + fields[17])
    if command == "velocity-change":
        terminals, duration = plan_bounds("velocity", fields[:-2], response_timeout_us)
        return terminals + 8, duration
    if command in ("velocity", "velocity-nmt"):
        duration, interval, deadline = fields[6:9]
        stop = _velocity_stop_ms(fields) or interval
        # RUNNING waits one interval; an early own stop adds one immediate cycle and retains the
        # original deadline: at most ceil(deadline/interval) cycle starts. A stop at or after due follows at
        # most ceil(duration/interval)-1 running cycles and starts at most ceil((deadline-duration)/stop
        # interval) of its own (BenchRoute.cpp velocityCycles, backlog S19). Their joint bound also covers
        # S16's separate fallback, which reads at the stop interval. The no-observation path can use five
        # unsent stop attempts: its unused seven-field cycle plus the three reserved stop terminals cover
        # these. Runtime maxPolls stays ceil(duration/interval).
        cycles = max(-(-deadline // interval), -(-duration // interval) - 1 + -(-(deadline - duration) // stop))
        return (2 + 9 + 9 + 3 + 3 + 7 * 3 + 7 * VELOCITY_WINDOW_CYCLES + 7 * cycles +
                3, deadline)
    if command == "home":
        return 9 + 9 + 9 + 2, 0  # Identity, 2400:00..08, the full read, 2200 and 2201. No write.
    if command == "velocity-target":
        return 9 + 9 + 1 + 1 + 9, 0  # Two full reads, the 60FF write, its upload, one more full read.
    if command == "controlword":
        cycles, interval = fields[4:6]
        return 9 + 1 + 7 * cycles + 9, cycles * interval  # The full read, the word, the cycles, a full read.
    if command == "enable":
        start, deadline, interval = fields[3], fields[8], fields[9]
        # Start 2 reserves the route's own QUICK_STOP after a failure once word 15 may have left.
        stop = start == ENABLE_STARTS["RELEASED"]
        # Identity (prompt 57: the enable compares it), the full read, 607A and 60FF, three words, cycles.
        return (9 + 9 + 2 + 3 + 7 * (3 + deadline // interval) +
                (_stop_terminals(ENABLE_STOP_MS, ENABLE_STOP_INTERVAL_MS) if stop else 3),
                deadline + (ENABLE_STOP_MS if stop else 0))
    if command == "stop":
        deadline, best, interval = fields[4:7]
        return 5 + _stop_terminals(deadline, interval), max(deadline, best)
    stop_kind, after, stop_deadline, stop_best, stop_interval = (_stop_tail(command, fields) if command in STOP_ROUTES
                                                                 else (0,) * 5)
    stop_terminals = _stop_terminals(stop_deadline, stop_interval) if stop_kind else 0
    stop_span = max(stop_deadline, stop_best) if stop_kind else 0
    if command in ("position", "relative"):
        cycles, interval = fields[8:10]
        # The writes' one operation deadline, then each cycle before the stop at most an interval or one
        # read's operation deadline, then the stop's whole span.
        planned = ROUTE_OPERATION_MS + after * max(interval, ROUTE_OPERATION_MS) + stop_span if stop_kind else 0
        return 20 + 7 * cycles + stop_terminals, max(cycles * interval + stop_span, planned)
    if command == "rearm":
        cycles, interval = fields[4:6]
        return 9 + 1 + 7 * cycles, cycles * interval
    if command == "released-quick":
        cycles, interval = fields[3:5]
        return 9 + 9 + 1 + 7 * cycles, cycles * interval
    if command == "word67":
        six, seven, interval = fields[3:6]
        return 9 + 9 + 1 + 7 * six + 1 + 7 * seven, (six + seven) * interval
    if command == "move":
        deadline, interval, relative, observer = fields[8], fields[9], fields[26], fields[28]
        # An observer adds its check read and an image cycle per interval while the move or its stop runs.
        watched = 9 + 7 * (2 + (deadline + stop_span) // interval) if observer else 0
        return (2 + 9 + 9 + (9 if relative else 0) + 4 + 1 + 7 * (2 + deadline // interval) + 1 + stop_terminals +
                watched, deadline + stop_span)
    if command == "counter-zero":
        deadline, interval = fields[3:5]
        return 7 + 3 + 7 * (2 + deadline // interval), deadline  # The state, 0 1 0, seven-field cycles.
    if command == "clear-alarm":
        deadline, interval = fields[3:5]
        # ERRORS, 1003 with at most four entries, MONITORS, STATUS and FEEDBACK (the mode 3 latched release
        # needs 606C); 1 0; five-field cycles; ERRORS once.
        return 2 + 5 + 5 + 2 + 2 + 5 * (2 + deadline // interval) + 2, deadline
    raise ValueError("no bound for %s" % command)


def check_bounds(command, fields, response_timeout_us=None):
    """Refuse a plan the firmware would refuse as capacity or duration, or a move deadline the library would
    refuse before its first write; the firmware would still count each of them, planned stop included."""
    terminals, duration = plan_bounds(command, fields, response_timeout_us)
    if terminals > ROUTE_TERMINALS:
        raise Refused("capacity: this plan can produce %d terminals, over the record's %d" %
                      (terminals, ROUTE_TERMINALS))
    if duration > ROUTE_DURATION_MS:
        raise Refused("duration: this plan can need %d ms, over %d inside the route cutoff" %
                      (duration, ROUTE_DURATION_MS))
    if command in ("velocity", "velocity-nmt") and _velocity_stop_ms(fields) is not None:
        # Backlog S19, timing-independent (BenchRoute.cpp routePlanValid): the field is 0 or 10..10000 ms, and
        # a quick stop's second check starts one stop interval after its first, so the time after due must
        # exceed that interval.
        stop = _velocity_stop_ms(fields)
        if stop and not 10 <= stop <= 10000:
            raise Refused("velocity stop interval: %d ms is neither 0 nor 10..10000 ms" % stop)
        stop = stop or fields[7]
        if fields[9] == STOP_KINDS["quick"] and fields[8] - fields[6] <= stop:
            raise Refused("velocity quick stop: %d ms after the duration does not exceed the %d ms stop interval, "
                          "so its second check cannot start" % (fields[8] - fields[6], stop))
    if (command == "move" and len(fields) == 37) or (command == "velocity" and len(fields) == 26):
        # B4 takes queue and response bounds from the board's physical qualification.
        # The native operation compares those budgets with the actual deadline before its first download.
        if command == "velocity" and fields[6] <= VELOCITY_WINDOW_MS + 2 * VELOCITY_WORD_MS:
            raise Refused("B4 duration cannot cover the mandatory enable window and word intervals")
        return
    exchange_us = 2 * (response_timeout_us or 0)
    if command == "move" and fields[8] * 1000 <= MOVE_SERVICE_STEPS * exchange_us:
        raise Refused("move deadline: %d ms does not cover %d SDO services at responseTimeoutUs=%d" %
                      (fields[8], MOVE_SERVICE_STEPS, response_timeout_us))
    if command == "velocity-change":
        check_bounds("velocity", fields[:-2], response_timeout_us)
    if command == "velocity-nmt":
        if not (6 <= fields[3] <= 30 and fields[7] >= 4000 and fields[9] == 2 and
                fields[1] <= (0xFFFFFFFF - 1) // 2 and not fields[20] and not fields[21]):
            raise Refused("velocity-nmt requires 6..30 rpm, interval>=4000ms, quick stop and no range/reverse probe")
    if command in ("velocity", "velocity-nmt"):
        rpm, up, down, duration, deadline, probe, reverse = (fields[3], fields[4], fields[5], fields[6], fields[8],
                                                             fields[20], fields[21])
        cap = VELOCITY_RANGE_PROBE_RPM if probe else VELOCITY_EXPERIMENT_RPM
        if rpm > cap:
            raise Refused("velocity rpm: %s%d is over the %s scope's %d rpm%s" % (
                "the reverse probe's magnitude " if reverse else "", rpm, VELOCITY_SCOPE, cap,
                " with the range probe" if probe else " (6000 only with --range-probe)"))
        if probe and min(up, down) < VELOCITY_RANGE_PROBE_RAMP_MS:
            raise Refused("velocity range probe ramps: %d ms up and %d ms down; the library requires at least %d ms "
                          "for each" % (up, down, VELOCITY_RANGE_PROBE_RAMP_MS))
        if duration > VELOCITY_EXPERIMENT_DURATION_MS:
            raise Refused("velocity duration: %d ms is over the %s scope's %d ms" %
                          (duration, VELOCITY_SCOPE, VELOCITY_EXPERIMENT_DURATION_MS))
        setup_us = VELOCITY_SETUP_STEPS * exchange_us + 1000 * (VELOCITY_WINDOW_MS + 2 * VELOCITY_WORD_MS)
        if duration * 1000 < setup_us:
            raise Refused("velocity duration: %d ms cannot cover the %d us setup and enable window" %
                          (duration, setup_us))
        if (deadline - duration) * 1000 <= VELOCITY_STOP_STEPS * exchange_us:
            raise Refused("velocity deadline: %d ms leaves %d ms after the duration; the stop reserve needs "
                          "over %d us" % (deadline, deadline - duration, VELOCITY_STOP_STEPS * exchange_us))
        stop = _velocity_stop_ms(fields)
        if stop is not None and fields[9] == STOP_KINDS["quick"]:
            # Backlog S19 (Velocity.cpp check): the command, two seven-field cycles at full service budgets and
            # one stop interval between them must fit after due, or the library refuses before any write.
            needed_us = 1000 * (stop or fields[7]) + VELOCITY_QUICK_STOP_STEPS * exchange_us
            if (deadline - duration) * 1000 <= needed_us:
                raise Refused("velocity quick stop: %d ms after the duration does not exceed one %d ms stop interval "
                              "and %d exchanges (%d us); the library refuses before any write" %
                              (deadline - duration, stop or fields[7], VELOCITY_QUICK_STOP_STEPS, needed_us))


def _integer(value, low, high):
    """A JSON integer in range; a bool or a float is not one."""
    return type(value) is int and low <= value <= high


def released_start(args):
    """An enable from the released standstill (start 2): --released, the firmware's measured enable."""
    return args.command == "enable" and bool(getattr(args, "released", False))


def _send_problem(entry):
    """What makes a send entry inconsistent with itself, or None."""
    route, node, trial, motion, stop = (entry.get(k) for k in ("route", "node", "trial", "motion", "stop"))
    settings = entry.get("settings", 0)  # Entries before the settings routes have none.
    if not _integer(settings, 0, 1) or bool(settings) != (route in SETTINGS_LETTERS):
        return "settings %r does not match route %s" % (settings, route)
    if route not in {letter for letter, _, _ in TRIALS.values()} or not _integer(node, 1, 127):
        return "route or node"
    if "persistence_specimen" in entry and (route not in PERSISTENCE_LETTERS or
            not _valid_persistence_specimen(entry["persistence_specimen"])):
        return "persistence specimen requires a save or restore and a valid fixture label"
    if not _integer(trial, 1, 0xFFFFFFFF):
        return "trial is not an integer 1..4294967295"
    if not _integer(stop, 0, 1) or (stop and route not in STOP_LETTERS | ALWAYS_STOP_LETTERS) or \
            not _integer(motion, 0, 2):
        return "stop or motion"
    if route in ALWAYS_STOP_LETTERS and not stop:
        return "route %s always counts its own stop" % route
    if motion != ((1 + stop) if route in MOTION_ROUTES else 0):
        return "motion %d does not match route %s with stop %d" % (motion, route, stop)
    line = entry.get("line")
    body, separator, _ = line.rpartition(",K") if isinstance(line, str) else ("", "", "")
    if not separator or sign_line(body) != line:
        return "line has no matching integrity field"
    fields = body[2:].split(",")
    if body[:2] != "T" + route or fields[:2] != [str(node), str(trial)]:
        return "line names another route, node or trial"
    if route in STOP_LETTERS:
        kind = _stop_tail({"P": "position", "L": "relative", "G": "move"}[route], fields)
        if not kind or (kind[0] != "0") != bool(stop):
            return "line's stop kind does not match stop %d" % stop
    if route in ("m", "p", "v", "n"):
        # Protocol 21 added the v and n lines' stop interval field; an earlier campaign's entries keep theirs.
        counts = {"m": (6,), "p": (19,), "v": (24, 25), "n": (22, 23)}[route]
        try:
            values = [int(value) for value in fields]
        except ValueError:
            return "change line has a noninteger field"
        if len(values) not in counts or any(str(value) != raw for value, raw in zip(values, fields)):
            return "change line has a different field count or noncanonical integer"
        if values[2] != 1:
            return "change line has no explicit experiment attendance"
        if route == "m" and values[3] not in (1, 2, 3, 4, 7, 8, 9, 10):
            return "mode probe line names an excluded candidate"
        if route == "p" and values[8] not in range(1, POSITION_CHANGE_CASES + 1):
            return "position change line names another case"
    if route == "n":
        try:
            check_bounds("velocity-nmt", values)
        except Refused as exc:
            return "NMT experiment line: %s" % exc
    # Protocol 10 entries name the clear's method; earlier C lines had five fields and no method.
    if route == "C" and "clear_method" in entry and \
            (entry["clear_method"] not in CLEAR_METHODS or fields[5:] != [str(CLEAR_METHODS[entry["clear_method"]])]):
        return "clear_method %r does not match the line's method field" % (entry["clear_method"],)
    # Protocol 11: a T line holds only a reviewed word, and its entry names the same one.
    if route == "T" and (len(fields) != 6 or fields[3] not in {str(word) for word in CONTROLWORDS} or
                         entry.get("controlword") != "0x%04X" % int(fields[3])):
        return "controlword %r does not match a reviewed word on the line" % (entry.get("controlword"),)
    # Protocol 12: a V entry names its reverse probe, the 22nd field; earlier V lines had 21 fields and their
    # entries no such name. Protocol 21 added the stop interval field after it (23 fields, 24 with guard flags,
    # 26 with B4's suffix).
    if route == "V" and "reverse_probe" in entry and \
            (len(fields) not in (22, 23, 24, 25, 26) or entry["reverse_probe"] is not (fields[21] == "1")):
        return "reverse_probe %r does not match the line's reverse field" % (entry["reverse_probe"],)
    return None


def _paired_problem(entry):
    """Strict additive reservation schema: two moves and two stops, never a refund."""
    if set(entry) != {"event", "seq", "prev", "trial", "axes", "stop_kind", "stop_after_ms", "motion", "stop"}:
        return "paired reservation fields"
    if (entry["event"] != "paired_reservation" or not _integer(entry["trial"], 1, 0xFFFFFFFF) or
            type(entry["motion"]) is not int or entry["motion"] != 4 or
            type(entry["stop"]) is not int or entry["stop"] != 2 or
            entry["stop_kind"] not in ("normal", "fast") or
            not _integer(entry["stop_after_ms"], 1, 20000)):
        return "paired reservation identity or bounds"
    axes = entry["axes"]
    if type(axes) is not list or len(axes) != 2:
        return "paired reservation requires exactly two axes"
    for axis in axes:
        if type(axis) is not dict or set(axis) != {"axis_id", "node", "target", "rpm", "ramp_up_ms", "ramp_down_ms"}:
            return "paired axis fields"
        if (not _integer(axis["axis_id"], 1, 0xFFFFFFFF) or not _integer(axis["node"], 1, 127) or
                not _integer(axis["target"], -1000000, 1000000) or
                not _integer(axis["rpm"], 1, 60) or not _integer(axis["ramp_up_ms"], 1, 2000) or
                not _integer(axis["ramp_down_ms"], 1, 2000)):
            return "paired axis bounds"
    if axes[0]["axis_id"] == axes[1]["axis_id"] or axes[0]["node"] == axes[1]["node"]:
        return "paired axes must be distinct logical identities and fixture nodes"
    return None


class CampaignLock:
    """An exclusive lock file next to the ledger for one whole invocation. Only its holder removes it;
    one left by a crash is refused until the operator checks the ledger and removes it."""

    def __init__(self, ledger):
        self.path = Path(str(ledger) + ".lock")
        self.held = False

    def acquire(self, clock):
        try:
            descriptor = os.open(self.path, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
        except FileExistsError:
            raise Refused("campaign busy: %s exists. Another invocation holds this ledger, or one ended "
                          "without releasing it; when no runner is active, check the ledger and remove %s "
                          "yourself" % (self.path, self.path))
        except OSError as error:
            raise Refused("campaign lock %s cannot be created: %s" % (self.path, error))
        self.held = True
        try:
            os.write(descriptor, (json.dumps({"pid": os.getpid(), "utc": clock.utc()}) + "\n").encode("utf-8"))
            os.fsync(descriptor)
        finally:
            os.close(descriptor)
        return self

    def release(self):
        if self.held:
            self.held = False
            os.remove(self.path)


def _valid_persistence_specimen(value):
    return isinstance(value, str) and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,63}", value) is not None


class Campaign:
    """The host's campaign ledger: JSON lines, appended and synced, never rewritten or reset here.

    A "send" entry is written before its line is sent, so a crash after sending still counts it; a
    "result" entry follows the capture. Every send counts, admitted or refused by the firmware: each is
    a deliberate trial. Counts never reset with an MCU boot, a new image or a released record. Each
    entry holds "seq", its line number from 1, and "prev", the SHA-256 of the previous line's bytes
    without its LF (LEDGER_GENESIS for the first), so a changed, removed or inserted line is refused.
    A cut tail or a restored older copy is still a valid chain: git history of the committed ledger is
    the anchor for those.
    """

    def __init__(self, path, new, caps=False):
        self.path, self.new = Path(path), new
        self.caps = caps  # --motion-caps: packet 22's counts become refusals; the ledger records either way.
        self.entries = []
        self.last_digest = LEDGER_GENESIS

    def load(self):
        exists = self.path.exists()
        if self.new and exists:
            raise Refused("--new-campaign names an existing ledger %s" % self.path)
        if not self.new and not exists:
            raise Refused("campaign ledger %s does not exist; name the campaign's ledger, or start one with "
                          "--new-campaign" % self.path)
        self.entries = []
        self.last_digest = LEDGER_GENESIS
        if not exists:
            return self
        raw = self.path.read_bytes()
        if raw and not raw.endswith(b"\n"):
            raise Refused("campaign ledger %s ends in a partial line; it cannot be counted" % self.path)
        previous, last_send = LEDGER_GENESIS, None
        for number, line in enumerate(raw.split(b"\n")[:-1], 1):
            try:
                entry = json.loads(line.decode("utf-8"))
            except ValueError:
                raise Refused("campaign ledger line %d is not JSON; it cannot be counted" % number)
            if not isinstance(entry, dict) or entry.get("event") not in ("send", "result", "paired_reservation"):
                raise Refused("campaign ledger line %d is not a send or result entry" % number)
            if not _integer(entry.get("seq"), number, number):
                raise Refused("campaign ledger line %d has seq %r: a line is missing, added or reordered" %
                              (number, entry.get("seq")))
            if entry.get("prev") != previous:
                raise Refused("campaign ledger line %d does not chain to line %d: an earlier line changed" %
                              (number, number - 1))
            if entry["event"] == "paired_reservation":
                problem = _paired_problem(entry)
                if problem:
                    raise Refused("campaign ledger line %d is an inconsistent paired reservation: %s" % (number, problem))
                last_send = None
            elif entry["event"] == "send":
                problem = _send_problem(entry)
                if problem:
                    raise Refused("campaign ledger line %d is an inconsistent send entry: %s" % (number, problem))
                last_send = entry
            elif last_send is None or entry.get("trial") != last_send["trial"] or \
                    entry.get("node") != last_send["node"]:
                raise Refused("campaign ledger line %d is a result entry without its send entry" % number)
            else:
                last_send = None
            previous = hashlib.sha256(line).hexdigest()
            self.entries.append(entry)
        self.last_digest = previous
        return self

    def counts(self):
        total, cases = 0, Counter()
        for entry in self.entries:
            if entry["event"] == "paired_reservation":
                total += 4
                for axis in entry["axes"]:
                    cases[("M", axis["node"])] += 1
                    cases[("S", axis["node"])] += 1
                continue
            if entry["event"] != "send":
                continue
            if entry.get("settings"):
                key = entry["route"]
                if key == "m":
                    key += entry["line"].split(",")[3]
                cases[(key, entry["node"])] += 1  # Each disabled mode candidate has its own cap.
            if not entry["motion"]:
                continue
            total += entry["motion"]
            key = entry["route"]
            if key == "p":
                key += entry["line"].split(",")[8]
            cases[(key, entry["node"])] += 1
            cases[("S", entry["node"])] += entry["stop"]
        return total, cases

    def check(self, command, fields, persistence_specimen=None):
        """Check trial identity, settlement and accounting before handing off any line."""
        letter, node, trial = TRIALS[command][0], fields[0], fields[1]
        # Older ledger entries remain readable. A new unlabelled attempt would
        # disappear from the drive's count at its next address, even with caps on.
        if letter in PERSISTENCE_LETTERS and not _valid_persistence_specimen(persistence_specimen):
            raise Refused("save and restore require --persistence-specimen for the physical drive")
        sends = [entry for entry in self.entries if entry["event"] in ("send", "paired_reservation")]
        settled = {entry["trial"] for entry in self.entries if entry["event"] == "result" and
                   entry.get("input_settled")}
        for entry in sends:
            if entry.get("command") == "input-trial" and entry["trial"] not in settled:
                if command != "stop" and (command != "limits-snapshot" or node != entry["node"]):
                    raise Refused("input trial %d on node %d has no verified settlement; review its retained baseline"
                                  % (entry["trial"], entry["node"]))
        highest = max((entry["trial"] for entry in sends), default=0)
        if trial <= highest:
            raise Refused("trial %d is not above every trial of this campaign (highest %d)" % (trial, highest))
        motion, stop = motion_weight(command, fields)
        total, cases = self.counts()
        if command == "mode-probe":
            letter += str(fields[3])
        if command == "position-change":
            letter += str(fields[8])
        if not self.caps:
            return
        persistence = sum(cases[(key, node)] for key in PERSISTENCE_LETTERS)
        if letter in PERSISTENCE_LETTERS and persistence + 1 > CAMPAIGN_SAVES_PER_NODE:
            raise Refused("the campaign holds %d saves on node %d, the cap is %d" %
                          (persistence, node, CAMPAIGN_SAVES_PER_NODE))
        if letter in PERSISTENCE_LETTERS:
            attempts = self.specimen_attempts(persistence_specimen)
            if attempts >= CAMPAIGN_SAVES_PER_NODE:
                raise Refused("the campaign holds %d persistence attempts for specimen %s, the cap is %d" %
                              (attempts, persistence_specimen, CAMPAIGN_SAVES_PER_NODE))
        if command in SETTINGS_ROUTES and letter not in PERSISTENCE_LETTERS and \
                cases[(letter, node)] + 1 > CAMPAIGN_PER_CASE:
            raise Refused("the campaign holds %d %s admissions on node %d, the cap is %d" %
                          (cases[(letter, node)], command, node, CAMPAIGN_PER_CASE))
        if not motion:
            return
        if total + motion > CAMPAIGN_MOTION_TOTAL:
            raise Refused("the campaign holds %d motion admissions; this line would make %d, over %d" %
                          (total, total + motion, CAMPAIGN_MOTION_TOTAL))
        if cases[(letter, node)] + 1 > CAMPAIGN_PER_CASE:
            raise Refused("the campaign holds %d %s admissions on node %d, the cap is %d" %
                          (cases[(letter, node)], command, node, CAMPAIGN_PER_CASE))
        if stop and cases[("S", node)] + 1 > CAMPAIGN_PER_CASE:
            raise Refused("the planned stop would be stop admission %d on node %d, the cap is %d" %
                          (cases[("S", node)] + 1, node, CAMPAIGN_PER_CASE))

    def saves(self, node):
        """Saves and factory restores sent to a node in every run of this campaign: each send entry may have
        written 2300."""
        cases = self.counts()[1]
        return sum(cases[(key, node)] for key in PERSISTENCE_LETTERS)

    def specimen_attempts(self, label):
        """Count each labelled save or restore once, regardless of its result or address."""
        return sum(entry["event"] == "send" and "persistence_specimen" in entry and
                   entry["persistence_specimen"] == label
                   for entry in self.entries)

    def summary(self):
        total, cases = self.counts()
        return {"path": str(self.path), "motion_total": total,
                "cases": {"%s%d" % key: count for key, count in sorted(cases.items()) if count}}

    def reserve_pair(self, *, trial, axes, stop_kind, stop_after_ms):
        """Append and fsync all four effects before the first paired movement handoff.

        Caller holds CampaignLock through the entire attempt. Refusal, interrupted
        output and absent motion do not refund a reservation or permit replay.
        """
        entry = dict(event="paired_reservation", trial=trial, axes=axes, stop_kind=stop_kind,
                     stop_after_ms=stop_after_ms, motion=4, stop=2,
                     seq=len(self.entries) + 1, prev=self.last_digest)
        problem = _paired_problem(entry)
        if problem:
            raise Refused(problem)
        highest = max((row["trial"] for row in self.entries if row["event"] in ("send", "paired_reservation")), default=0)
        if trial <= highest:
            raise Refused("paired trial is not above every prior campaign trial")
        total, cases = self.counts()
        if self.caps and total + 4 > CAMPAIGN_MOTION_TOTAL:
            raise Refused("paired reservation exceeds the campaign motion cap")
        for axis in axes:
            if self.caps and any(cases[(kind, axis["node"])] + 1 > CAMPAIGN_PER_CASE for kind in ("M", "S")):
                raise Refused("paired reservation exceeds a per-node move or stop cap")
        self.append({key: value for key, value in entry.items() if key not in ("seq", "prev")})
        return self.summary()

    def append(self, entry):
        """One synced line chained to the last; an error propagates, and then nothing is sent."""
        entry = dict(entry, seq=len(self.entries) + 1, prev=self.last_digest)
        line = json.dumps(entry, sort_keys=True).encode("utf-8")
        with open(self.path, "ab") as ledger:
            if ledger.write(line + b"\n") != len(line) + 1:
                raise OSError("short campaign ledger write")
            ledger.flush()
            os.fsync(ledger.fileno())
        self.entries.append(entry)
        self.last_digest = hashlib.sha256(line).hexdigest()


def ask_operator(ask, record, key, question, accept):
    """One typed answer; accept returns the stored value or None to refuse."""
    try:
        answer = ask(question).strip()
    except EOFError:
        answer = ""
    value = accept(answer)
    record[key] = {"question": question, "typed": answer, "accepted": value is not None}
    if value is None:
        raise Refused("%s: typed %r" % (key, answer))
    return value


def before_send(args, fields, ask, operator):
    """Record the source of attendance before sending. The firmware takes it as given."""
    node, trial = fields[0], fields[1]
    _, motion, _ = TRIALS[args.command]
    attended = motion or args.command in SETTINGS_ROUTES + ATTENDED_READ_ROUTES
    if attended and args.unattended_waiver:
        operator["attended"] = {"unattended": True, "waiver": args.unattended_waiver, "accepted": True}
        if args.waiver_covers_motion:
            operator["attended"]["covers_motion"] = True
    elif attended and args.attended:
        operator["attended"] = {"source": "--attended", "accepted": True}
    elif attended:
        # Keep existing scripted answers usable only for their original trial.
        def confirm(text):
            if text.casefold() in ("yes", "y", "attended", "attended for all") or text == "ATTENDED %d" % trial:
                return text
            return None

        ask_operator(ask, operator, "attended",
                     "Confirm %s on node %d with the independent drive-power cutoff in hand "
                     "and shaft mark visible? [yes/no] " % (args.command, node), confirm)
    if released_start(args):
        # Never asked: a released start report is its own basis (the user's instruction of 2026-11-10). The line
        # already carries FREE, and the library does not consult it for a released start.
        operator["power_up_shaft"] = {"typed": "FREE", "read_from_drive": True, "basis": RELEASED_SHAFT_BASIS,
                                      "accepted": True}
        fields[4] = SHAFT["FREE"]
    elif args.command == "enable" and args.relayed_power_up_shaft:
        # The user felt it and reported it; the lead relays it with its source (2026-11-09).
        operator["power_up_shaft"] = {"typed": args.relayed_power_up_shaft, "relayed": True,
                                      "source": args.relayed_shaft_source, "accepted": True}
        fields[4] = SHAFT[args.relayed_power_up_shaft]
    elif args.command == "enable":
        # Fix round c: start 1 is the library's measured power-up enable, judged on the fresh report alone, which
        # consults no shaft observation; COMMON forbids a typed one while the owner is away. Never asked: field 5
        # stays 0 (none recorded).
        operator["power_up_shaft"] = {"asked": False, "basis": POWER_UP_SHAFT_BASIS, "accepted": True}
        fields[4] = 0
    if args.command == "home":
        # Recorded, never sent and never interpreted: the route opens no homing gate whatever is typed.
        question = ("Attendant: which DI terminals of node %d are wired to a switch, as seen? Type NONE, or the "
                    "terminals and switches: " % node)
        if args.unattended_waiver:
            operator["home_inputs_wired"] = {"question": question, "typed": UNOBSERVED}
        elif args.attended:
            operator["home_inputs_wired"] = {"asked": False, "typed": "not recorded"}
        else:
            ask_operator(ask, operator, "home_inputs_wired", question, lambda text: text or None)
    if args.command in FAULT_LED_ROUTES and args.fault_led == "prompt":
        ask_operator(ask, operator, "fault_led_before",
                     "Fault LED of node %d now, as seen (for example off, red, red blinking): " % node,
                     lambda text: text or None)
    elif args.command in FAULT_LED_ROUTES:
        operator["fault_led_before"] = {"typed": "unobserved", "accepted": True}


def after_capture(args, fields, ask, operator):
    """Observations after the route; recorded, never sent and never interpreted."""
    node = fields[0]
    questions = []
    if TRIALS[args.command][1]:
        questions.append(("shaft_after", "Attendant: describe the node %d shaft now: movement, direction, "
                                         "approximate rotation against the mark, or NONE: " % node))
    if args.command == "enable":
        questions.append(("holding_after", "Attendant: if known, was node %d FREE or HOLDING? " % node))
    if args.command in FAULT_LED_ROUTES and args.fault_led == "prompt":
        questions.append(("fault_led_after", "Fault LED of node %d now, as seen: " % node))
    for key, question in questions:
        if args.unattended_waiver:
            operator[key] = {"question": question, "typed": UNOBSERVED}
            continue
        if args.attended and key in ("shaft_after", "holding_after"):
            operator[key] = {"asked": False, "typed": "not recorded"}
            continue
        try:
            answer = ask(question).strip()
        except EOFError:
            answer = ""
        operator[key] = {"question": question, "typed": answer or "not recorded"}


def repository_state():
    import subprocess
    root = Path(__file__).resolve().parents[1]
    try:
        revision = subprocess.run(["git", "-C", str(root), "rev-parse", "HEAD"], capture_output=True, text=True,
                                  timeout=30, check=False).stdout.strip()
        status = subprocess.run(["git", "-C", str(root), "status", "--porcelain"], capture_output=True, text=True,
                                timeout=30, check=False).stdout
        return {"host_revision": revision, "host_dirty": bool(status.strip())}
    except OSError:
        return {"host_revision": None, "host_dirty": None}


class Capture:
    """Raw bytes as received; lines are parsed only to know when to stop."""

    def __init__(self, port, clock):
        self.port, self.clock = port, clock
        self.data = bytearray()
        self.partial = bytearray()
        self.lines = []

    def read(self):
        chunk = self.port.read(min(max(self.port.in_waiting, 1), 4096))
        if chunk:
            self.data.extend(chunk)
            self.partial.extend(chunk)
            while b"\n" in self.partial:
                line, _, rest = self.partial.partition(b"\n")
                # Accept LF or CRLF. Keep any extra CR visible to the shared smoke startup checks.
                self.lines.append(line.removesuffix(b"\r").decode("utf-8", errors="replace"))
                self.partial = bytearray(rest)
            if len(self.data) > CAPTURE_LIMIT:
                raise RuntimeError("bounded capture capacity exceeded")
        return chunk

    def until(self, seconds, done):
        deadline = self.clock.monotonic() + seconds
        seen = len(self.lines)
        while self.clock.monotonic() < deadline:
            self.read()
            for line in self.lines[seen:]:
                if done(line):
                    # The reply may share a read with the start of a boot line.
                    while partial_restart_marker(self.partial) and self.clock.monotonic() < deadline:
                        if not self.read():
                            break
                    return line
            seen = len(self.lines)
        return None

    def send(self, data):
        if self.port.write(data) != len(data):
            raise RuntimeError("short command write; do not replay")


def reply_line(command, data):
    """The first reply line of a checked single-byte command and its exit status; (None, 1) without one."""
    for line in bytes(data).decode("utf8", errors="replace").splitlines():
        for prefix, status in REPLIES.get(command, ()):
            if line.startswith(prefix):
                return line, status
    return None, 1


def mixed_summary(data):
    """Check a mixed-frame capture's lines against the reviewed table; an observation, never a qualification.

    Returns the end line's verdict and facts, and every contradiction found: a malformed or repeated line,
    a frame that is not the reviewed one, a missing window, or end counts that disagree with the frame lines.
    """
    import s2_evidence  # Imported here: s2_evidence imports this module's COMMANDS.
    records, _ = s2_evidence.parse_bytes(bytes(data))
    # A refusal is the reply, not a run line; a MIXED line no row fits is a damaged one.
    lines = [r for r in records if r.kind.startswith("MIXED_") or (r.kind == "UNKNOWN" and r.raw.startswith("MIXED"))]
    problems = ["line %d malformed: %s" % (r.number, r.reason or r.raw) for r in lines if r.status != "parsed"]
    problems += ["line %d has unexpected fields %s" % (r.number, ",".join(sorted(r.extra)))
                 for r in lines if r.status == "parsed" and r.extra]
    parsed = [r for r in lines if r.status == "parsed"]
    begins = [r.values for r in parsed if r.kind == "MIXED_BEGIN"]
    ends = [r.values for r in parsed if r.kind == "MIXED_END"]
    frames = [r.values for r in parsed if r.kind in ("MIXED_FRAME", "MIXED_FRAME_UNSENT")]
    windows = [r.values["frame"] for r in parsed if r.kind == "MIXED_WINDOW"]
    rx = [r.values for r in parsed if r.kind == "MIXED_RX"]
    summary = {"verdict": ends[0]["verdict"] if len(ends) == 1 else None, "qualified": False,
               "window_ms": MIXED_WINDOW_US // 1000, "frames": [], "quiet": None, "problems": problems}
    if not lines:
        summary["consistent"] = True
        return summary
    if len(begins) != 1 or len(ends) > 1:
        problems.append("%d begin and %d end lines" % (len(begins), len(ends)))
    if begins and (begins[0]["frames"] != len(MIXED_FRAMES) or begins[0]["windowUs"] != MIXED_WINDOW_US):
        problems.append("begin line names another run")
    if [f["frame"] for f in frames] != list(range(len(frames))) or (ends and len(frames) != len(MIXED_FRAMES)):
        problems.append("frame lines out of order or missing")
    for values in frames:
        index = values["frame"]
        if index >= len(MIXED_FRAMES) or (values["id"], bool(values["ext"])) != MIXED_FRAMES[index] or \
                values["dlc"] != 8 or values["data"] != MIXED_PAYLOAD:
            problems.append("frame %d is not the reviewed frame" % index)
            continue
        sent = values["admission"] == "accepted" and "outcome" in values
        if values["admission"] == "accepted" and not sent:
            problems.append("frame %d accepted without its result" % index)
        summary["frames"].append({"frame": index, "id": "%x" % values["id"], "extended": bool(values["ext"]),
                                  "admission": values["admission"], "outcome": values.get("outcome"),
                                  "transmitted": bool(values.get("transmitted")),
                                  "released": bool(values.get("released"))})
        if (values["admission"] != "skipped") != (windows.count(index) == 1) or windows.count(index) > 1:
            problems.append("frame %d window line missing or repeated" % index)
    if ends:
        end = ends[0]
        counted = (sum(f["admission"] == "accepted" for f in summary["frames"]),
                   sum(f["outcome"] == "local-tx" and f["transmitted"] for f in summary["frames"]),
                   sum(f["released"] for f in summary["frames"]), len(rx))
        if (end["sent"], end["transmitted"], end["released"], end["seen"]) != counted:
            problems.append("end counts disagree with the frame and rx lines")
        observed = (len(summary["frames"]) == len(MIXED_FRAMES) and end["deactivated"] and
                    all(f["admission"] == "accepted" and f["outcome"] == "local-tx" and f["transmitted"] and
                        f["released"] for f in summary["frames"]))
        if end["verdict"] not in ("observed", "incomplete") or (end["verdict"] == "observed") != observed:
            problems.append("end verdict %s contradicts the frame lines" % end["verdict"])
        summary.update(quiet=bool(end["quiet"]), replies=end["replies"], emcy=end["emcy"], boot_ups=end["bootUps"],
                       raw=end["raw"], deactivated=bool(end["deactivated"]),
                       released_later=any(r.kind == "MIXED_RELEASED" for r in parsed))
    summary["consistent"] = not problems
    return summary


def pong_values(line):
    return dict(word.split("=", 1) for word in line.split()[1:] if "=" in word)


def record_fields(line):
    """Reject duplicate fields before using a route inventory or an addressed reply."""
    fields = pong_values(line)
    return fields if len(fields) == sum("=" in word for word in line.split()[1:]) else {}


def ambiguous_ping(data, *replies, expect_pong=False):
    """Reject extra inventories or premature replies, including a split final line.

    The trial capture includes the expected PONG. The console has already consumed it.
    """
    prefixes = (b"PONG ", b"PONG_REFUSED ", *replies)
    for row in data.splitlines(keepends=True):
        if expect_pong and row.startswith(b"PONG "):
            expect_pong = False
        elif row.startswith(prefixes) or any(prefix.startswith(row) for prefix in prefixes):
            return True
    return expect_pong


def ping_well_formed(values):
    """True when the gate fields of a protocol-20 PONG are present and well formed."""
    return (all(re.fullmatch(r"[0-9]{1,10}", values.get(key, "")) for key in ("soak", "active", "running")) and
            re.fullmatch(r"[0-9a-fA-F]{64}", values.get("elf", "")) is not None)


def retained_trials(text):
    """Return each node's retained trial, or None for a missing or ambiguous inventory."""
    records = {}
    if text != "-":
        for field in text.split(","):
            item = re.fullmatch(r"([1-9][0-9]{0,2}):([1-9][0-9]{0,9})", field)
            if not item or int(item[1]) > 127 or int(item[2]) > 0xffffffff or int(item[1]) in records:
                return None
            records[int(item[1])] = int(item[2])
    return records


def route_refusal(values, node, baud):
    """Check the protocol-20 node inventory and ownership before a trial line is sent."""
    controlled = set()
    text = values.get("controlled", "")
    if text != "-":
        for field in text.split(","):
            if not re.fullmatch(r"[1-9][0-9]{0,2}", field) or int(field) > 127 or int(field) in controlled:
                return "invalid_route_inventory"
            controlled.add(int(field))
    occupied = retained_trials(values.get("records", ""))
    if occupied is None or values.get("trial") != str(int(bool(occupied))):
        return "invalid_route_inventory"
    if values.get("baud") != str(baud):
        return "console_baud_mismatch"
    if node not in controlled:
        return "node_not_controlled"
    return "trial_record_held" if node in occupied else None


def backup_values(report):
    """Keep the original capture schema. Only the replay decoder decides whether the print is intact."""
    header = next((r.values for r in report.records if r.kind == "TRIAL_BACKUP_VALUES" and r.status == "parsed"), None)
    if header is None:
        return None
    values = [{"object": "%04x:%02x" % tuple(r.values["object"]), "raw": "%08x" % r.values["raw"],
               "write": str(r.values["write"])}
              for r in report.records if r.kind == "BACKUP_FIELD" and r.status == "parsed"]
    return {"record": str(header["record"]), "node": str(header["node"]), "fields": header["fields"],
            "groups": "%04x" % header["groups"], "values": values,
            "complete": bool(values) and report.ended and not report.errors}


def restore_unrecorded(command, fields, data, backup):
    """Why a Tf record whose restore was prepared does not count as recorded, or None: its backup values
    must have arrived whole before the record (fix round f2, F-M6)."""
    if command != "restore":
        return None
    if not any(line.startswith("TRIAL_RESTORE ") and pong_values(line).get("prepared") == "1"
               for line in bytes(data).decode("utf8", errors="replace").splitlines()):
        return None
    if backup is None:
        return "trial %d prepared the factory restore without a readable backup header" % fields[1]
    if not backup["complete"]:
        return ("trial %d prepared the factory restore without a verified backup (%d of %d fields decoded)"
                % (fields[1], len(backup["values"]), backup["fields"]))
    return None


def velocity_alert(command, fields, data):
    """The attendant's alert after a velocity record, or None (backlog S16; trial 1009 left node 1 turning
    with no stop sent). It fires when TRIAL_VELOCITY reports the run's needs-stop (needs=1) or the
    session's (fenced=1) and no stop of this record left: TRIAL_STOP has own=0 or exec=0, and no
    TRIAL_BEST_EFFORT has own=1 with a nonzero exec. A stop line the record lacks is a stop that did not
    leave. Only lines between this trial's TRIAL header and its END count; data is after the prefix."""
    if command not in ("velocity", "velocity-change", "velocity-nmt"):
        return None
    node, trial = fields[0], fields[1]
    header = "TRIAL id=%d node=%d route=%s " % (trial, node, command)
    velocity, stop, best = None, None, []
    inside = False
    for line in bytes(data).decode("utf8", errors="replace").splitlines():
        if line.startswith(header):
            inside = True
        elif inside and line.startswith("END trial "):
            break
        elif inside:
            values = pong_values(line)
            if line.startswith("TRIAL_VELOCITY "):
                velocity = values
            elif line.startswith("TRIAL_STOP "):
                stop = values
            elif line.startswith("TRIAL_BEST_EFFORT "):
                best.append(values)
    if velocity is None or "1" not in (velocity.get("needs"), velocity.get("fenced")):
        return None

    def left(values):
        return values is not None and values.get("own") == "1" and values.get("exec", "0") != "0"
    if left(stop) or any(left(values) for values in best):
        return None
    return "node %d MAY BE RUNNING: no stop left; use the cutoff" % node


def position_change_alert(command, fields, data):
    """Alert only when this finite trial retains possible trigger execution and no stop that left."""
    if command != "position-change":
        return None
    node, trial = fields[:2]
    header = "TRIAL id=%d node=%d route=position-change " % (trial, node)
    inside, trigger_seen, trigger, possible, stop_left = False, False, False, False, False
    for line in bytes(data).decode("utf8", errors="replace").splitlines():
        if line.startswith(header):
            inside = True
        elif inside and line.startswith("END trial "):
            break
        elif inside:
            values = pong_values(line)
            if line.startswith("TRIAL_CHANGE "):
                possible = values.get("possible") == "1"
            elif (line.startswith("RESULT ") and values.get("object") == "6040:00" and
                  values.get("dir") == "1" and values.get("node") == str(node)):
                # The route's first 6040 download is its initial trigger; an admitted but proved-unsent
                # request alone is insufficient to assert possible motion.
                if not trigger_seen:
                    trigger_seen = True
                    trigger = values.get("possible") == "1"
            elif line.startswith(("TRIAL_STOP ", "TRIAL_BEST_EFFORT ")):
                stop_left |= values.get("own") == "1" and values.get("exec", "0") != "0"
    if possible and trigger and not stop_left:
        return "node %d MAY BE RUNNING: position trigger may have left with no stop; use the cutoff" % node
    return None


def enable_alert(command, fields, data):
    """The attendant's alert after a released-start enable record (start 2, 2026-11-10), or None. It fires
    when TRIAL_ENABLE reports this record's enable not SUCCEEDED (own=1, state other than 2) after its word 15
    may have reached the drive (TRIAL_ENABLE_STEP word=15 history=1 possible=1), and no stop of this record
    left, read as velocity_alert reads it. The drive retains its 607A target, an interrupted move's too, and may
    then be enabled and moving to it. Only lines between this trial's TRIAL header and its END count."""
    if command != "enable" or fields[3] != ENABLE_STARTS["RELEASED"]:
        return None
    node, trial = fields[0], fields[1]
    header = "TRIAL id=%d node=%d route=enable " % (trial, node)
    enable, fifteen, stop, best = None, None, None, []
    inside = False
    for line in bytes(data).decode("utf8", errors="replace").splitlines():
        if line.startswith(header):
            inside = True
        elif inside and line.startswith("END trial "):
            break
        elif inside:
            values = pong_values(line)
            if line.startswith("TRIAL_ENABLE "):
                enable = values
            elif line.startswith("TRIAL_ENABLE_STEP ") and values.get("word") == "15":
                fifteen = values
            elif line.startswith("TRIAL_STOP "):
                stop = values
            elif line.startswith("TRIAL_BEST_EFFORT "):
                best.append(values)
    if enable is None or fifteen is None or enable.get("own") != "1" or enable.get("state") == "2" or \
            (fifteen.get("history"), fifteen.get("possible")) != ("1", "1"):
        return None

    def left(values):
        return values is not None and values.get("own") == "1" and values.get("exec", "0") != "0"
    if left(stop) or any(left(values) for values in best):
        return None
    return "node %d MAY BE MOVING: the enable failed after word 15 and no stop left; use the cutoff" % node


def controlword_alert(command, fields, data):
    """The attendant's alert after a controlword record (protocol 11), or None. It fires when TRIAL_CONTROLWORD
    shows alert=1: a read after the word reported 6041 bit 1 or 2 (switched on or enabled) or 606C nonzero, and
    the firmware ended the route there with nothing more sent. The marked read is the TRIAL_CONTROLWORD_CYCLE of
    that number, or TRIAL_LAST for the final read. Only lines between this trial's TRIAL header and its END
    count."""
    if command != "controlword":
        return None
    node, trial = fields[0], fields[1]
    header = "TRIAL id=%d node=%d route=controlword " % (trial, node)
    summary, cycles, last = None, {}, None
    inside = False
    for line in bytes(data).decode("utf8", errors="replace").splitlines():
        if line.startswith(header):
            inside = True
        elif inside and line.startswith("END trial "):
            break
        elif inside:
            values = pong_values(line)
            if line.startswith("TRIAL_CONTROLWORD "):
                summary = values
            elif line.startswith("TRIAL_CONTROLWORD_CYCLE "):
                cycles[values.get("which")] = values
            elif line.startswith("TRIAL_LAST "):
                last = values
    if summary is None or summary.get("alert") != "1":
        return None
    read = cycles.get(summary.get("marked")) or last or {}
    return ("node %d MAY BE ENABLED OR TURNING after controlword 0x%s (read %s: 6041=%s 606C=%s); nothing more "
            "was sent; use the cutoff" % (node, summary.get("word", "?").upper(), summary.get("marked", "?"),
                                          read.get("6041", "?"), read.get("606c", "?")))


def run_trial(args, fields, port, clock, meta, record=None):
    """Ping, check the image, send one line, capture to the record's END. Returns the stop reason.
    record, when given, is called just before the line is written; if it raises nothing is sent."""
    capture = Capture(port, clock)
    capture.until(0.2, lambda line: False)  # Retain whatever already waits; never flush unseen evidence.
    meta["prefix_bytes"] = len(capture.data)
    capture.send(b"p")
    pong = capture.until(PING_TIMEOUT_S, lambda line: line.startswith("PONG "))
    meta["sent"] = ["70"]
    reason = None
    if pong is None:
        reason = "no_ping"
    else:
        values = record_fields(pong)
        meta["image"] = {key: values.get(key) for key in ("base", "elf", "sdk", "target")}
        routes = values.get("routes", "0")
        if not values:
            reason = "malformed_ping"
        elif routes == "0":
            reason = "image_without_routes"  # An older image would read the line as single-byte commands.
        elif routes != str(ROUTE_PROTOCOL):
            reason = "image_route_version"  # Another line protocol, older or newer; nothing is sent.
        elif getattr(args, "expected_elf", None) and values.get("elf") != args.expected_elf:
            reason = "frozen_image_mismatch"
        elif not ping_well_formed(values):
            # Bytes lost inside the line (2026-12-05: "elf=...097302soak=0" dropped 37 bytes) must not
            # read as a running soak or a stopped controller; nothing is sent either way.
            reason = "malformed_ping"
        elif values.get("soak") != "0":
            reason = "soak_running"
        elif values.get("active") != "1" or values.get("running") != "1":
            reason = "can_not_started"
        elif args.command == "input-trial" and args.input_image != values.get("elf", "").lower():
            reason = "input_baseline_image_mismatch"
        elif args.b4_baseline and args.b4_image != values.get("elf", "").lower():
            reason = "b4_baseline_image_mismatch"
        else:
            meta["route_protocol"] = ROUTE_PROTOCOL
            reason = route_refusal(values, fields[0], args.baud)
    # The inventory may end exactly at a read boundary. Check the queued
    # tail once and refuse a larger backlog before reserving a trial.
    if pong is not None and port.in_waiting:
        capture.read()
    if unrequested_restart(capture.data, meta["prefix_bytes"]):
        return capture, "restart_before_trial"
    if partial_restart_marker(capture.partial):
        return capture, "incomplete_restart_marker"
    if reason is None and (port.in_waiting or ambiguous_ping(
            capture.data[meta["prefix_bytes"]:], b"TRIAL admitted ", b"TRIAL_REFUSED ",
            b"END trial ", expect_pong=True)):
        return capture, "ambiguous_ping"
    if reason is None:
        reported = values.get("response%dUs" % fields[0])
        if reported is not None:
            timeout_us = int(reported) if re.fullmatch(r"[0-9]{1,10}", reported) else 0
            if not 1 <= timeout_us <= 0xffffffff:
                reason = "invalid_binding_timeout"
            else:
                meta["response_timeout_us"] = timeout_us
                try:
                    check_bounds(args.command, fields, timeout_us)
                except Refused as error:
                    meta["timing_refusal"] = str(error)
                    reason = "binding_timing_refused"
    if reason is None:
        line = encode(args.command, fields)
        meta.update(line=line.decode("ascii").strip(), tx_hex=line.hex())
        if record is not None:
            try:
                record(line.decode("ascii").strip())
            except OSError as error:
                meta["campaign_error"] = str(error)
                return capture, "campaign_unwritten"
            except Refused as error:  # The ledger read again under the lock refused this line.
                meta["campaign_error"] = str(error)
                return capture, "campaign_refused"
        capture.send(line)
        meta["sent"].append(line.hex())
        aborted = []

        def interrupted(_number, _frame):
            if not aborted:  # One local abort, never a stop and never repeated.
                aborted.append(True)
                capture.send(b"A")
                meta["sent"].append("41")

        previous = None
        try:
            previous = signal.signal(signal.SIGINT, interrupted)
        except ValueError:
            pass  # Not the main thread, as under a test runner.
        try:
            def finished(text):
                facts = pong_values(text)
                same = facts.get("node") == str(fields[0]) and facts.get("trial", "").rstrip(";") == str(fields[1])
                if text.startswith("END trial "):
                    return same
                return text.startswith("TRIAL_REFUSED ") and ("node" not in facts or same)

            end = capture.until(args.seconds, finished)
        finally:
            if previous is not None:
                signal.signal(signal.SIGINT, previous)
        meta["aborted"] = bool(aborted)
        reason = "no_end" if end is None else "refused" if end.startswith("TRIAL_REFUSED") else "ended"
    return capture, reason


# Boot output: the bench image's first two lines and the ROM banner. The ROM prints at 115200 baud, so at
# another console rate its bytes arrive garbled and the image's first line follows them on the same line;
# a marker therefore counts anywhere in the capture, not only at a line start.
BOOT_MARKERS = (b"S2_BENCH ready", b"MCU reset reason=", b"ESP-ROM:", b"rst:0x")
# Other images on the same board also invalidate an established session or a retained read.
# A damaged diagnostic can lose its colon. The product name alone also
# appears in ordinary human-readable version replies.
RESET_MARKERS = BOOT_MARKERS + (b"MotorControl-CAN:", b"MotorControl-CAN reset reason=", b"SMOKE ")
# Standalone ROM rows. A bare "mode:" can be a normal human console reply.
ROM_PREFIXES = (b"Build:", b"Saved PC:", b"SPIWP:", b"mode:DIO, clock div:", b"load:0x", b"entry 0x")
RESTART_OUTPUT = re.compile(b"|".join(map(re.escape, RESET_MARKERS)) + b"|^(?:" +
                            b"|".join(map(re.escape, ROM_PREFIXES)) + b")", re.MULTILINE)
MARKER_OVERLAP = max(map(len, RESET_MARKERS + ROM_PREFIXES)) - 1
MARKER_FRAGMENTS = tuple(marker[:n] for marker in RESET_MARKERS for n in range(1, len(marker)))
ROM_FRAGMENTS = tuple(marker[:n] for marker in ROM_PREFIXES for n in range(1, len(marker)))
RESET_REASON = re.compile(rb"MCU reset reason=([A-Za-z0-9_]+) raw=([0-9]+)")
BOOT_MARKERS_KEPT = 16
# Exit status of a capture that holds boot output although this runner never resets (exit 4 still wins).
RESTART_STATUS = 5


def partial_restart_marker(data):
    """A read ended inside a possible marker. Resolve it before acting on the reply."""
    return data.endswith(MARKER_FRAGMENTS) or data.rsplit(b"\n", 1)[-1] in ROM_FRAGMENTS


def unrequested_restart(data, prefix_bytes):
    """Boot output in a capture from a port opened without a reset, or None when it holds none.

    Lists the first BOOT_MARKERS_KEPT markers with their byte offsets and the reset reasons the image
    printed; before_command says the first marker was already waiting before the runner wrote a byte.
    This is an observation only: whether the open's DTR/RTS lines, a hand reset or a crash caused it
    is not established here."""
    data = bytes(data)
    found = [(match.start(), match.group().decode("ascii")) for match in RESTART_OUTPUT.finditer(data)]
    if not found:
        return None
    return {"markers": [{"offset": offset, "marker": marker} for offset, marker in found[:BOOT_MARKERS_KEPT]],
            "markers_found": len(found), "before_command": found[0][0] < prefix_bytes,
            "reset_reasons": [{"reason": match[1].decode("ascii"), "raw": int(match[2])}
                              for match in RESET_REASON.finditer(data)][:BOOT_MARKERS_KEPT]}


def print_received(data):
    """Echo the received bytes as text. A redirected stdout uses the console code page (cp1252 here), which
    cannot encode every decoded character, such as U+FFFD for garbled boot bytes (.build/c1205/080-reset1
    ended in UnicodeEncodeError); those print as escapes. rx.bin keeps the bytes themselves."""
    text = bytes(data).decode("utf8", errors="replace")
    encoding = getattr(sys.stdout, "encoding", None) or "utf-8"
    print(text.encode(encoding, errors="backslashreplace").decode(encoding), end="")


def restart_alert(restart):
    reasons = ", ".join(item["reason"] for item in restart["reset_reasons"]) or "not printed"
    return ("UNREQUESTED MCU RESTART: boot output at byte %d (reset reason %s) in a capture opened without a "
            "reset. The firmware's sessions, queued work and this request's effect are unknown or ended; the "
            "drives kept their own state. Nothing was retried. Read both nodes before anything else." % (
                restart["markers"][0]["offset"], reasons))


def dry_run(args, fields):
    print("DRY RUN: no port enumerated or opened, no prompt, nothing created. Verdict: INCOMPLETE.")
    print("  require USB %s %04X:%04X uniquely on %s" % (args.serial, FIXTURE["vid"], FIXTURE["pid"], args.port))
    if args.command in TRIALS:
        _, motion, plan = TRIALS[args.command]
        attended = motion or args.command in SETTINGS_ROUTES + ATTENDED_READ_ROUTES
        if attended and args.unattended_waiver:
            print("  unattended under the user's waiver %r: no attendant question; observations stored as %r" %
                  (args.unattended_waiver, UNOBSERVED))
            if args.relayed_power_up_shaft:
                print("  relayed power-up shaft %s, source %r" % (args.relayed_power_up_shaft,
                                                                args.relayed_shaft_source))
        elif attended and args.attended:
            print("  --attended confirms attendance for this run, no shaft questions")
        elif attended:
            print("  confirm attendance with yes or pass --attended for an attended run")
        terminals, duration = plan_bounds(args.command, fields)
        try:
            check_bounds(args.command, fields)
            if args.command in ("mode1", "mode3", "motor-release"):
                print("  at most %d terminals of %d, %d ms plus eight exchanges at the node timeout" %
                      (terminals, ROUTE_TERMINALS, duration))
            else:
                print("  at most %d terminals of %d and %d ms of %d" %
                      (terminals, ROUTE_TERMINALS, duration, ROUTE_DURATION_MS))
            if args.command in ("move", "velocity", "velocity-change", "velocity-nmt",
                                "mode1", "mode3", "motor-release"):
                print("  check the selected node's service timeout after the live ping")
        except Refused as error:
            print("  would refuse before sending: %s" % error)
        if args.campaign is not None:
            lock = CampaignLock(args.campaign).path
            print("  hold %s for the whole run%s" % (lock, "; would refuse now: campaign busy" if lock.exists()
                                                       else ""))
            try:
                campaign = Campaign(args.campaign, args.new_campaign, args.motion_caps).load()
                campaign.check(args.command, fields, args.persistence_specimen)
                if args.persistence_specimen is not None:
                    print("  specimen %s has %d prior persistence attempts across all nodes" %
                          (args.persistence_specimen, campaign.specimen_attempts(args.persistence_specimen)))
                print("  campaign %s: %s; this line would be appended before it is sent" %
                      (args.campaign, campaign.summary()))
            except Refused as error:
                print("  campaign %s would refuse: %s" % (args.campaign, error))
        if args.command == "enable" and args.released:
            print("  start 2 RELEASED (--released): the library's measured enable (EnableGate::MEASURED) on the "
                  "drive's own fresh released report alone, checked by the firmware route and the library; no "
                  "record, stop run or per-boot history; the operator owns that no earlier command is pending")
            print("  library: mode 1, 2100 released (in place either way, running latched admitted), 6041 bits 0..6 "
                  "0x50 or 0x31, 606C 0; 6041 bits 5 and 6 may change; the latch (2100 running, 6041 bit 14) must clear "
                  "by word 7; 6064 repeats in word 6's cycles, is free in word 7's (word 7 moves the rotor to the "
                  "drive's internal command, no bound known) and word 15 waits until two word 7 cycles read the "
                  "same 6064; any 6064 or 606C change after word 15 fails; success claims no position continuity, "
                  "so read the start of the next move fresh")
            print("  route: if the enable fails once word 15 may have reached the drive, one QUICK_STOP follows at "
                  "once (%d ms, cycles every %d ms, best effort to the same deadline); reserved in the bounds "
                  "above, never counted as motion" % (ENABLE_STOP_MS, ENABLE_STOP_INTERVAL_MS))
            print("  no shaft question: field 5 is FREE, %s" % RELEASED_SHAFT_BASIS)
        elif args.command == "enable":
            print("  start 1 NO_MOTION_WRITE_RECORDED: the library's measured power-up enable (EnableGate::MEASURED, "
                  "EnableStart::POWER_UP) on the fresh report alone; no shaft question: field 5 is %d"
                  % fields[4])
        if args.allow_pulse_limit_experiment:
            print("  attended over-limit experiment: the 2.5 MHz margin may be exceeded; a power cycle may be needed")
        if args.word_seven_release_experiment:
            print("  attended word-seven experiment: offer release word 0000 to the guard outside a measured row")
        if args.command == "mode1":
            print("  two full reads; the first decides the start: mode 0, the power-up check on both; mode 3, both "
                  "released (2100 bit 4, alarm clear, 6041 bits 0..6 0x50, 606C 0, 1001 and 603F 0, the same 6064, "
                  "2100 running admitted latched); then the library's typed mode select (prepareModeSelect): "
                  "2F 60 60 00 01 00 00 00 once, never 6040, and its cycles until 6061 reads 1, at most %d, each "
                  "in its scope (released or the power-up report as admitted, 606C 0, that 6064); no per-boot "
                  "history" % fields[3])
        if args.command == "home":
            if not (args.attended or args.unattended_waiver):
                print("  ask the attendant which DI terminals are wired (recorded only)")
            print("  HomeEvidence is CLOSED, so the library refuses before any write")
        if args.command == "velocity-target":
            written = (fields[3] & 0xFFFFFFFF).to_bytes(4, "little")
            print("  gate Q03, 60FF encoding: refused before any write unless two fresh full reads both report "
                  "released standstill in mode 3 (2100 bit 4, alarm clear, 6041 low bits 000, 606C 0, 1001 and 603F "
                  "0, the same 6064; 2100 running admitted latched)")
            print("  then one download 23 FF 60 00 %s (value %d, four bytes two's complement); only if it is "
                  "acknowledged one 60FF upload, kept raw, and one more full read that must report the same "
                  "standstill; an abort or lost reply ends there; never 6040, 6060 or another object, no enable, "
                  "no retry" % (" ".join("%02X" % byte for byte in written), fields[3]))
        if args.command in ("velocity", "velocity-change", "velocity-nmt"):
            weight, _ = motion_weight(args.command, fields)
            print("  VelocityEvidence gate %s, startQualified 0, stopQualified 0: the run measures its start and "
                  "stop and claims neither; from this line: record %d, layout %d, stop kind %d (motion weight %d "
                  "with its own stop)" % (VELOCITY_SCOPE, fields[10], fields[11], fields[9], weight))
            print("  enable report window %d ms, cycles %d ms apart, at most %d more after word 15 (backlog S17): "
                  "the experiment's chosen budget, not a drive timing; the record's TRIAL_VELOCITY_WINDOW and "
                  "TRIAL_VELOCITY_SAMPLE which=2..4 bracket the enable report" %
                  (VELOCITY_WINDOW_MS, VELOCITY_SPACING_MS, VELOCITY_WINDOW_CYCLES))
            if fields[20]:
                print("  range probe (prompt 59): VelocityEvidence::rangeProbe, rate cap %d rpm (project policy, "
                      "never a drive limit), both ramps at least %d ms, the library's over-speed stop in every "
                      "running cycle; the run qualifies nothing" %
                      (VELOCITY_RANGE_PROBE_RPM, VELOCITY_RANGE_PROBE_RAMP_MS))
            else:
                print("  no range probe: the experiment's %d rpm cap" % VELOCITY_EXPERIMENT_RPM)
            if fields[21]:
                written = (-fields[3] & 0xFFFFFFFF).to_bytes(4, "little")
                print("  reverse probe (prompt 59 item 4): VelocityEvidence::reverseProbe, rate %d rpm, 60FF written "
                      "23 FF 60 00 %s (two's complement I32; Q03 open, no source states the direction); from the "
                      "enable report on, before running too, a 606C against the command by more than %d rpm ends the "
                      "run with its own stop; reverseQualified stays 0, the run qualifies nothing" %
                      (-fields[3], " ".join("%02X" % byte for byte in written), VELOCITY_REVERSE_SIGN_MARGIN_RPM))
            else:
                print("  no reverse probe: a positive rate, 60FF %d" % fields[3])
            print("  own stop checks at or after due every %d ms (%s; backlog S19); an earlier stop keeps the "
                  "run's %d ms" % (fields[22] or fields[7], "--stop-interval-ms" if fields[22] else
                                   "the run's interval", fields[7]))
            if args.command == "velocity-change":
                print("  one explicit positive change to %d rpm after %d ms, at a fresh complete RUNNING cycle; "
                      "no replay, original stop and deadline unchanged" % (fields[23], fields[24]))
        if args.command == "clear-alarm":
            name = next(k for k, v in CLEAR_METHODS.items() if v == fields[5])
            print("  clear method %s: after the library's admission, %s, then %s only after the first one's "
                  "acknowledgement; no enable, 6060 or other write, no retry" % ((name,) + CLEAR_METHOD_BYTES[name]))
        if args.command == "controlword":
            word = fields[3]
            print("  protocol 11: refused before any write unless one fresh full read shows 6041 bits 0..2 clear (bit 3 "
                  "either way), 2100 running clear, 606C 0 and mode 0, 1, 3 or 6, with the session's latest word "
                  "unchanged since admission")
            print("  then one download 2B 40 60 00 %02X %02X 00 00 (0x%04X, %s), %d STATUS/MONITORS/FEEDBACK cycles "
                  "%d ms apart and one more full read; no second word, no retry, no enable, no 6060, 60FF or 2301 "
                  "write" % (word & 0xFF, word >> 8, word, CONTROLWORDS[word], fields[4], fields[5]))
            print("  a read after the word with 6041 bit 1 or 2 or 606C nonzero ends the route there (alert=1): the "
                  "runner prints ALERT and exits 4; use the cutoff")
        if args.command == "subdivision":
            print("  prompt 59 Part 3, 2201: one fresh 2200/2201 read and a clean STATUS and MONITORS read that "
                  "must report released (2100 bit 4, no running or alarm); the library refuses before any write "
                  "otherwise")
            print("  then one download 2B 01 22 00 %s (2201 = %d), the library's 2200/2201 readback, and one more "
                  "2200/2201 read at the advanced configuration epoch; 2200 never written; no 6040, no enable, no "
                  "save, no retry; when the drive applies the value is unmeasured (Q04)" %
                  (" ".join("%02X" % byte for byte in fields[3].to_bytes(2, "little") + b"\0\0"), fields[3]))
        if args.command == "motor-release":
            print("  prompt 57: one fresh 2500/2501 read for the table's row 2 and one fresh full read; the library's "
                  "release table chooses the word (0x0006 from the power-up report, 0x0000 from mode 3 8033/0001 with "
                  "a fresh 2500=1, 0x0080 from 8010/0001), sends nothing for an already released report and refuses "
                  "every other report before any write")
            if fields[3]:
                print("  experiment: word 0x%04X, admitted only for an unmeasured report or another word than the "
                      "row's, never over an alarm, running or a released report; the result is marked EXPERIMENT"
                      % fields[4])
            print("  then at most %d STATUS/MONITORS/FEEDBACK cycles %d ms apart until the row's released report; "
                  "never a stop, never a standstill claim, no second word, no retry" % (fields[5], fields[6]))
        if args.command == "restore":
            print("  prompt 61: the backup record (DRIVER, SOFT_LIMITS, IO_INPUT_CONFIGURATION, CONTROL, "
                  "MOTION_PARAMETERS; never complete), identity and clean STATUS/MONITORS reads, 2300, then the "
                  "library's prepareFactoryRestore with the backup guard set: one download 2B 00 23 00 01 00 00 00 "
                  "(2300 = 1, restore factory settings), and 2300 after an acknowledgement; persistent "
                  "(--persistent and --backup-guard given)")
            print("  refused before the restore unless the route's MONITORS read reports 2100 released; the backup's "
                  "typed values (TRIAL_BACKUP_VALUES and one BACKUP_FIELD per field) are printed before the download "
                  "is requested, and a record without them is not a recorded restore (exit status 1)")
            print("  a backup whose restore may have taken effect is replaced only with --replace-backup%s; a trial "
                  "number not above the last one is refused before any read"
                  % (" (given)" if len(fields) > 3 else ""))
            print("  nothing is re-applied: backup-compare re-reads and prints compareBackup and the "
                  "prepareBackupReapply plan; re-applying is explicit typed writes; no retry, never 2300 = 0")
        if args.command == "acknowledge-standstill":
            print("  backlog S19: two fresh full reads; refused before the acknowledgment unless both report "
                  "2100 released (bit 4), 6041 bits 1 and 2 clear, 606C 0 and the same 6064 (2100 running and "
                  "alarm admitted)")
            print("  then AxisSession::acknowledgeStandstill on that pair: it retires this session's possible-"
                  "motion fences (move, velocity and homing needs-stop) only; nothing is written, never an "
                  "enable, a fault clear, a stop or motion; TRIAL_STANDSTILL prints the fences before and after")
            if len(fields) > 3:
                print("  --acknowledge-fault: both reads must also report 1001 0, 603F 0, the 2100 alarm bit clear "
                      "and 6041 bits 3 and 7 clear, and AxisSession::acknowledgeFaultCleared first lifts the "
                      "fault fence (bit 3, 08) on the same pair; it clears no fault, and the drive-internal state of "
                      "backlog S21 is not in the reads")
        if args.command == "backup-compare":
            print("  fix round f2: DRIVER, SOFT_LIMITS, IO_INPUT_CONFIGURATION, CONTROL and MOTION_PARAMETERS read "
                  "again, then compareBackup against this node's backup in firmware RAM and the typed "
                  "prepareBackupReapply plan; no write, refused without a backup since the firmware started")
        if args.command == "limits-snapshot":
            print("  38 typed uploads on the selected node: identity, 2400:00..08, full state with raw 60FD, "
                  "homing and soft limits with observed two-byte 607D:00; no settings download, enable or motion")
        if args.command == "input-trial":
            print("  same node and firmware as the retained baseline; compare all nine fresh input words, require "
                  "released standstill, one typed DI change, three 100 ms samples, then typed same-node restore "
                  "and matched full readback; on uncertainty stop and retain the baseline without retry")
        if args.command == "save":
            print("  prompt 57: one fresh identity read, a clean STATUS and MONITORS read and one MOTION_PARAMETERS "
                  "read, then the library's prepareSave with no review guard: one download 2B 00 23 00 02 00 00 00 "
                  "(2300 = 2, save parameters); persistent (--persistent given)")
            print("  its acknowledgement claims no durability; no readback, restart, retry or second write; a lost or "
                  "refused reply stays uncertain")
        if args.command == "loop":
            print("  protocol 13, 2500: one fresh 2500/2501 read and a clean STATUS and MONITORS read; the library "
                  "refuses 2100 running, an alarm or an undocumented bit, and closed loop while 2501 reads 0, and the "
                  "route refuses unless 2100 reports released (bit 4), all before any write")
            print("  then one download 2B 00 25 00 %02X 00 00 00 (2500 = %d, %s), the library's 2500/2501 readback, "
                  "and one more 2500/2501 read at the advanced configuration epoch; 2501 never written; no 6040, no "
                  "enable, no save, no retry; a read-back selector is register acceptance only" %
                  (fields[3], fields[3], LOOP_MODES[fields[3]]))
        print("  send p; require routes=%d soak=0 active=1 running=1 and this controlled node free" % ROUTE_PROTOCOL)
        print("  then send once: %r (%s)" % (encode(args.command, fields), plan))
        print("  capture until END trial or TRIAL_REFUSED, at most %s s; Ctrl-C sends one A" % args.seconds)
    else:
        print("  send once: %r, capture %s s" % (COMMANDS[args.command], args.seconds))
        if args.command == "mixed-frames":
            print("  the firmware sends each once, no retry, through one shared raw domain it deactivates at the "
                  "end: " + ", ".join("%X (%s-bit)" % (i, 29 if e else 11) for i, e in MIXED_FRAMES) +
                  "; DLC 8, data " + MIXED_PAYLOAD + "; then a %d ms window after each" % (MIXED_WINDOW_US // 1000))
            print("  verdict observed or incomplete, never qualified; 1 also when the lines contradict that table")
        if args.command in REPLIES:
            print("  exit " + ", ".join("%d on %r" % (status, prefix.strip()) for prefix, status in
                                        REPLIES[args.command]) + ", 1 on neither")
    print("  write %s" % args.output)


def arguments(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    add_baud(parser)
    parser.add_argument("--port", required=True)
    parser.add_argument("--serial", required=True, help="Exact ESP-Prog2 USB serial number")
    parser.add_argument("--command", choices=sorted(set(COMMANDS) | set(TRIALS)), required=True)
    parser.add_argument("--seconds", type=float, help="Capture time: 1..30, or 1..300 for a trial (default 120)")
    parser.add_argument("--output", type=Path, help="New evidence directory")
    parser.add_argument("--dry-run", action="store_true", help="Print the plan; touches nothing")
    trial = parser.add_argument_group("trial routes; every value is required explicitly")
    for name in ("node", "trial", "cycles", "interval-ms", "position-target", "velocity-target", "deadline-ms",
                 "best-effort-ms", "start-position", "target", "rpm", "ramp-up-ms", "ramp-down-ms", "stop-after",
                 "stop-deadline-ms", "stop-best-effort-ms", "stop-interval-ms", "record", "word6-cycles",
                 "word7-cycles"):
        trial.add_argument("--" + name, type=int)
    trial.add_argument("--status", type=lambda text: int(text, 0), help="Reviewed 6041, for example 0x8037")
    trial.add_argument("--kind", choices=("halt", "quick"))
    trial.add_argument("--stop-kind", choices=("none", "halt", "quick"))
    trial.add_argument("--trigger-response-us", type=int,
                       help="position/relative, prompt 55: the 001F/005F trigger's own response budget, "
                            "100..250000 us; below the reply time it forces that one frame's timeout")
    trial.add_argument("--predecessor", choices=sorted(PREDECESSORS),
                       help="rearm: the acknowledged latest word it follows, of a finished record on that node")
    trial.add_argument("--soft-limit-code", choices=sorted(SOFT_LIMIT_CODES), help="settings-2202: the 2202 code")
    trial.add_argument("--di3-change", choices=sorted(DI3_CHANGES), help="io-di3: the one DI3 change")
    velocity = parser.add_argument_group("velocity: the attended experiment's evidence, never defaulted; also "
                                         "--rpm (at most %d, or %d with --range-probe), ramps, --interval-ms, "
                                         "--deadline-ms, --kind, --record (the trial's own) and the identity fields" %
                                         (VELOCITY_EXPERIMENT_RPM, VELOCITY_RANGE_PROBE_RPM))
    velocity.add_argument("--range-probe", action="store_true",
                          help="prompt 59's range probe: rate cap %d rpm, both ramps at least %d ms; still the "
                               "attended experiment, qualifying nothing" %
                               (VELOCITY_RANGE_PROBE_RPM, VELOCITY_RANGE_PROBE_RAMP_MS))
    velocity.add_argument("--reverse", action="store_true",
                          help="prompt 59's reverse probe: the rate is -rpm (60FF two's complement), with the "
                               "experiment's magnitude cap; a 606C of the other sign beyond %d rpm ends the run; still "
                               "the attended experiment, qualifying nothing (Q03 open)" %
                               VELOCITY_REVERSE_SIGN_MARGIN_RPM)
    velocity.add_argument("--duration-ms", type=int, help="FiniteVelocityRequest duration from the request, below "
                                                          "--deadline-ms and at most %d" %
                                                          VELOCITY_EXPERIMENT_DURATION_MS)
    velocity.add_argument("--layout", choices=sorted(LAYOUTS), help="VelocityEvidence statusword dialect")
    # Kept only to refuse them: the line has no such field, and no record measured either fact.
    velocity.add_argument("--start-qualified", help=argparse.SUPPRESS)
    velocity.add_argument("--stop-qualified", help=argparse.SUPPRESS)
    home = parser.add_argument_group("home: the request the library refuses before any write; clear-alarm: "
                                     "the reset it writes")
    home.add_argument("--method", choices=[str(m) for m in HOME_METHODS] + sorted(CLEAR_METHODS),
                      help="home: Lichuan homing method; clear-alarm: 2301 (2301 1, 0) or controlword (6040 "
                           "0x0080, 0x0000), required, no default")
    home.add_argument("--search-rpm", type=int, help="6099:01 motor rpm, 1..3000")
    home.add_argument("--creep-rpm", type=int, help="6099:02 motor rpm, 1..3000")
    home.add_argument("--ramp-ms", type=int, help="609A ms, 1..2000")
    home.add_argument("--offset", type=int, help="607C native offset, -1000000..1000000")
    probe = parser.add_argument_group("velocity-target: gate Q03's one 60FF write on a released mode 3 drive; "
                                      "subdivision: prompt 59's one volatile 2201 write on a released drive; "
                                      "loop: protocol 13's one volatile 2500 write on a released drive")
    probe.add_argument("--value", type=int, help="velocity-target: the signed 60FF value, %d..%d; 3001 is the range "
                       "probe. subdivision: the 2201 value, %d..%d. loop: the 2500 code, %d..%d (0 noneffective, 1 open "
                       "loop, 2 closed loop)" % (VELOCITY_TARGET_RANGE + SUBDIVISION_RANGE + LOOP_RANGE))
    trial.add_argument("--change-case", type=int, choices=range(1, POSITION_CHANGE_CASES + 1),
                       help="position-change: 1 bare 6081, 2 bare 6083, 3 bare 6084, 4 fall, 5 immediate speed (6081, "
                       "same 607A, 003F), 6 immediate target, 7 buffered target, 8 bare target, 9 immediate 6083 and "
                       "10 immediate 6084 (the ramp in ms, same 607A, 003F). No case writes the old value back")
    trial.add_argument("--change-after-cycle", type=int)
    trial.add_argument("--change-value", type=int)
    trial.add_argument("--replacement-target", type=int)
    trial.add_argument("--change-rpm", type=int)
    trial.add_argument("--change-after-ms", type=int)
    trial.add_argument("--mode-raw", type=int, help="mode-probe: disabled6060 candidate; no implicit restore")
    word = parser.add_argument_group("controlword (protocol 11): one reviewed non-enabling 6040 word on a drive that "
                                     "reports low bits 000 (0x0000 also from 001 or 011); also --cycles 1..10 and "
                                     "--interval-ms 100..2000")
    word.add_argument("--word", type=lambda text: int(text, 0),
                      help="controlword: the one 6040 word, only %s; motor-release: the experiment's word, 0x0000 or "
                           "0x0006" % ", ".join("0x%04X" % w for w in sorted(CONTROLWORDS)))
    word.add_argument("--experiment", action="store_true",
                      help="motor-release: set LICHUAN_C::ReleaseExperiment with --word; without it the measured table "
                           "chooses the word")
    trial.add_argument("--backup-guard", action="store_true",
                       help="restore: the operator's statement that the restore runs with its backup guard set; the "
                            "route records the node's backup first")
    trial.add_argument("--replace-backup", action="store_true",
                       help="restore: replace this node's backup although its earlier restore may have taken effect "
                            "(fix round f2); without it the firmware refuses before any read")
    trial.add_argument("--acknowledge-fault", action="store_true",
                       help="acknowledge-standstill: also lift the session's fault fence on the same two reads, "
                            "which must then report no fault (AxisSession::acknowledgeFaultCleared, 2026-12-10); "
                            "it clears no fault itself")
    trial.add_argument("--persistent", action="store_true",
                       help="Confirm intent to write 2300 for save (2) or factory restore (1)")
    move = parser.add_argument_group("move: the reviewed measurement record's evidence, never defaulted")
    for name in ("accept", "complete"):
        move.add_argument("--%s-source" % name, choices=sorted(SIGNAL_SOURCES))
        move.add_argument("--%s-mask" % name, type=lambda text: int(text, 0))
        move.add_argument("--%s-value" % name, type=lambda text: int(text, 0))
    move.add_argument("--rule", choices=sorted(COMPLETION_RULES))
    move.add_argument("--move-base", choices=sorted(MOVE_BASES),
                      help="absolute (default), or a relative --target with the drive's measured base")
    move.add_argument("--base-position", type=int,
                      help="commanded only: the reviewed commanded position the displacement is added to")
    move.add_argument("--observer", type=int,
                      help="the other node, read at the move's interval while it runs and never written")
    for name in ("device-type", "hardware-version", "software-version", "vendor-id", "product-code", "revision",
                 "model-code", "firmware-code"):
        move.add_argument("--" + name, type=lambda text: int(text, 0), help="Raw identity value of the record")
    ledger = parser.add_argument_group("campaign ledger, across boots")
    ledger.add_argument("--campaign", type=Path, help="JSON-lines campaign ledger; required for motion routes")
    ledger.add_argument("--new-campaign", action="store_true", help="Start the named ledger; refused if it exists")
    ledger.add_argument("--persistence-specimen",
                        help="Required for save and restore. Use the same fixture label across node changes")
    ledger.add_argument("--motion-caps", action="store_true",
                        help="Optional guard: refuse past %d motion admissions in the campaign, or %d per route and "
                             "node, or %d saves and restores per node or specimen" %
                             (CAMPAIGN_MOTION_TOTAL, CAMPAIGN_PER_CASE, CAMPAIGN_SAVES_PER_NODE))
    trial.add_argument("--fault-led", choices=("prompt", "unobserved"))
    trial.add_argument("--input-baseline", type=Path, help="input-trial: prior complete limits-snapshot directory")
    trial.add_argument("--travel-case", choices=TRAVEL_CASES, help="B4 case on a qualified fixture")
    trial.add_argument("--b4-baseline", type=Path, help="Same-node pre-campaign B1 capture. With "
                       "limits-snapshot, verify the final released standstill and compare all 38 raw values.")
    trial.add_argument("--travel-window", nargs=2, type=int, metavar=("MIN", "MAX"),
                       help="B4 inclusive host window in absolute command steps")
    trial.add_argument("--input", type=int, help="DI3..DI6, or DI0..DI2 for isolated O2 only")
    trial.add_argument("--input-edit", choices=("function", "polarity", "isolated-polarity"),
                       help="input-trial: meaning of --value")
    trial.add_argument("--cancel-at-seven", action="store_true",
                       help="cancel released enable before word 15, with the single word-seven guard")
    trial.add_argument("--no-motion-write-recorded", action="store_true",
                       help="The trial log shows no motion write since power-up apart from one acknowledged 6060=1")
    trial.add_argument("--released", action="store_true",
                       help="enable, instead of --no-motion-write-recorded: start 2 on the drive's own fresh released "
                            "standstill report, which the firmware and library check; the operator owns the premise "
                            "that no earlier command is pending (no record needed)")
    trial.add_argument("--allow-pulse-limit-experiment", action="store_true",
                       help="attended velocity --range-probe only: permit a command above 2.5 MHz")
    trial.add_argument("--word-seven-release-experiment", action="store_true",
                       help="attended enable or velocity only: request guard word 0000 outside a measured release row")
    attendance = trial.add_mutually_exclusive_group()
    attendance.add_argument("--attended", action="store_true",
                            help="Confirm attendance for this invocation with the independent cutoff in hand "
                                 "and shaft marks visible. Skip optional shaft and wiring questions.")
    attendance.add_argument("--unattended-waiver", metavar="TEXT",
                            help="The user's own written acceptance of a trial with nobody at the bench, verbatim")
    trial.add_argument("--waiver-covers-motion", action="store_true",
                       help="with --unattended-waiver: the statement explicitly accepts unattended enables and "
                            "velocity runs with nobody holding the cutoff; admits velocity and the released enable")
    trial.add_argument("--relayed-power-up-shaft", choices=sorted(SHAFT),
                       help="enable under --unattended-waiver: the shaft as the user felt it after the power-up")
    trial.add_argument("--relayed-shaft-source", metavar="TEXT",
                       help="Where and when the user gave the relayed shaft observation, verbatim")
    args = parser.parse_args(argv)
    if args.command != "input-trial" and (args.input_baseline or args.input is not None or args.input_edit is not None):
        parser.error("--input-baseline, --input and --input-edit belong to input-trial")
    is_trial = args.command in TRIALS
    if args.attended and args.command in FAULT_LED_ROUTES and args.fault_led is None:
        args.fault_led = "unobserved"
    if (args.travel_case or args.travel_window) and args.command not in ("move", "velocity"):
        parser.error("--travel-case and --travel-window belong to B4 move or velocity")
    if args.b4_baseline is not None:
        if not args.travel_case and args.command != "limits-snapshot":
            parser.error("--b4-baseline belongs to a B4 case or its final limits-snapshot")
        try:
            args.b4_values, args.b4_image = input_baseline(args.b4_baseline, args.node, args.serial, whole_snapshot=True)
        except (OSError, ValueError, TypeError) as error:
            parser.error("invalid B4 baseline: " + str(error))
    if args.start_qualified is not None or args.stop_qualified is not None:
        parser.error("--start-qualified and --stop-qualified are refused: the %s route cannot qualify a mode 3 "
                     "start or stop" % VELOCITY_SCOPE)
    if args.unattended_waiver is not None:
        if not is_trial:
            parser.error("--unattended-waiver belongs to trial commands")
        if not args.unattended_waiver.strip():
            parser.error("--unattended-waiver needs the user's statement")
        if args.command == "io-di3":
            parser.error("unattended input edits require input-trial with a snapshot and restore")
        if released_start(args) and not args.waiver_covers_motion:
            parser.error("--unattended-waiver refuses a released enable: word 7 moves the rotor to "
                         "the drive's internal command with no bound known, so the attendant with the independent "
                         "cutoff is its only control")
        if args.command == "enable" and not released_start(args) and not args.waiver_covers_motion:
            parser.error("--unattended-waiver refuses a power-up enable without --waiver-covers-motion: word 7 "
                         "energizes the drive again, so the attendant with the independent cutoff is its only "
                         "control; no shaft observation is needed")
        if args.fault_led == "prompt":
            parser.error("--unattended-waiver refuses --fault-led prompt: nobody can see the drive")
        if args.command in ("velocity", "velocity-change", "velocity-nmt", "position-change") and not args.waiver_covers_motion:
            parser.error("--unattended-waiver refuses velocity or position changes without --waiver-covers-motion. "
                         "An attendant must otherwise hold the independent drive-power cutoff")
    if args.waiver_covers_motion and args.unattended_waiver is None:
        parser.error("--waiver-covers-motion belongs to --unattended-waiver")
    if args.relayed_power_up_shaft or args.relayed_shaft_source is not None:
        if released_start(args):
            parser.error("--relayed-power-up-shaft is a power-up observation; a released enable "
                         "takes its shaft basis from the released start report")
        if args.command != "enable" or not args.unattended_waiver:
            parser.error("--relayed-power-up-shaft belongs to an enable under --unattended-waiver")
        if not args.relayed_power_up_shaft or not (args.relayed_shaft_source or "").strip():
            parser.error("--relayed-power-up-shaft needs both the observation and its --relayed-shaft-source")
    if args.seconds is None:
        args.seconds = 120.0 if is_trial else MIXED_SECONDS if args.command == "mixed-frames" else 4.0
    if not 1 <= args.seconds <= (300 if is_trial else 30):
        parser.error("seconds must be 1..%d" % (300 if is_trial else 30))
    if args.output is None and not args.dry_run:
        parser.error("--output is required")
    fields = trial_line(args, parser) if is_trial else None
    if not is_trial and any(getattr(args, name) is not None for name in ("node", "trial")):
        parser.error("--node and --trial belong to trial commands")
    if not is_trial and (args.campaign is not None or args.new_campaign):
        parser.error("--campaign belongs to trial commands")
    if is_trial and (TRIALS[args.command][1] or args.command in SETTINGS_ROUTES) and args.campaign is None:
        parser.error("--campaign is required for a motion or settings route: name the campaign's ledger; counts "
                     "are kept across boots")
    if args.new_campaign and args.campaign is None:
        parser.error("--new-campaign needs --campaign")
    if args.persistence_specimen is not None:
        if args.command not in ("save", "restore"):
            parser.error("--persistence-specimen belongs to save and restore")
        if not _valid_persistence_specimen(args.persistence_specimen):
            parser.error("--persistence-specimen needs a 1..64 character fixture label (letters, digits, dot, _ or -)")
    return args, fields


def main(argv=None, backend=None, clock=None, ask=input):
    args, fields = arguments(argv)
    if args.dry_run:
        dry_run(args, fields)
        return 0
    backend = backend or RealBackend()
    clock = clock or RealClock()
    is_trial = args.command in TRIALS
    operator = {}
    campaign = lock = None
    try:
        if is_trial:
            check_bounds(args.command, fields)
        usb = check_identity(args.port, args.serial, backend.comports(), is_trial)
        if is_trial and args.campaign is not None:
            # Held from before the ledger is read until its result entry is written.
            lock = CampaignLock(args.campaign).acquire(clock)
            campaign = Campaign(args.campaign, args.new_campaign, args.motion_caps).load()
            campaign.check(args.command, fields, args.persistence_specimen)
        if is_trial:
            before_send(args, fields, ask, operator)
    except Refused as error:
        if lock is not None:
            lock.release()
        print("REFUSED: %s; nothing sent or created" % error, file=sys.stderr)
        return 2
    meta = {}
    try:
        return capture_request(args, argv, fields, backend, clock, ask, usb, operator, campaign, meta)
    finally:
        if lock is not None and "campaign_error" in meta:
            # A ledger that could not be written, or changed under the lock, needs the operator first.
            print("campaign lock %s kept: %s; check the ledger before removing the lock" %
                  (lock.path, meta["campaign_error"]), file=sys.stderr)
        elif lock is not None:
            lock.release()


def capture_request(args, argv, fields, backend, clock, ask, usb, operator, campaign, meta):
    """Everything after the refusals: the evidence directory, the one request, the ledger entries."""
    is_trial = args.command in TRIALS
    args.output.mkdir(parents=True, exist_ok=False)
    meta.update({"started_utc": clock.utc(), "port": args.port, "serial": args.serial, "usb": usb, "baud": args.baud,
                 "command": args.command, "seconds": args.seconds, "reset": False, "retry": False})
    if is_trial:
        meta.update(node=fields[0], trial=fields[1], plan=TRIALS[args.command][2], fields=list(fields),
                    operator=operator, argv=list(argv) if argv is not None else sys.argv[1:])
        if args.command in ("velocity", "velocity-change", "velocity-nmt"):
            probe, reverse = bool(fields[20]), bool(fields[21])
            meta["velocity_scope"] = {"gate": VELOCITY_SCOPE, "start_qualified": False, "stop_qualified": False,
                                      "record": fields[10], "range_probe": probe,
                                      "maximum_rpm": VELOCITY_RANGE_PROBE_RPM if probe else VELOCITY_EXPERIMENT_RPM,
                                      "maximum_duration_ms": VELOCITY_EXPERIMENT_DURATION_MS}
            if probe:
                meta["velocity_scope"]["minimum_ramp_ms"] = VELOCITY_RANGE_PROBE_RAMP_MS
            # Protocol 12: the reverse probe and the signed rate it requests; the reverse qualification stays false.
            meta["velocity_scope"].update(reverse_probe=reverse, reverse_qualified=False,
                                          rate_rpm=-fields[3] if reverse else fields[3])
            # Protocol 21 (backlog S19): the own stop's check interval at or after due; 0 keeps the run's.
            meta["velocity_scope"]["stop_interval_ms"] = fields[22]
            if reverse:
                meta["velocity_scope"]["reverse_sign_margin_rpm"] = VELOCITY_REVERSE_SIGN_MARGIN_RPM
            if args.command == "velocity-nmt":
                meta["nmt_scope"] = {"gate": "ATTENDED_EXPERIMENT", "qualified": False,
                                     "stop_stage_us": 1500000, "preop_stage_us": 1500000,
                                     "preplanned_preop": True, "broadcast": False}
            if args.command == "velocity-change":
                meta["change_scope"] = {"gate": VELOCITY_SCOPE, "record": fields[10], "qualified": False,
                                        "rate_rpm": fields[23], "after_ms": fields[24]}
        if args.command == "position-change":
            meta["change_scope"] = {"gate": VELOCITY_SCOPE, "record": fields[1], "qualified": False,
                                    "case": fields[8], "fixture_maximum_rpm": 60}
        if args.command == "clear-alarm":
            meta["clear_method"] = args.method
        if args.command == "controlword":
            meta["controlword"] = "0x%04X" % fields[3]
        if args.command == "input-trial":
            meta["input_baseline"] = {"capture": str(args.input_baseline), "elf": args.input_image,
                                      "words": fields[6:], "terminal": fields[3], "edit": fields[4], "value": fields[5]}
        if args.b4_baseline:
            meta["b4_baseline"] = {"capture": str(args.b4_baseline), "elf": args.b4_image}
        if args.command == "enable":
            meta["enable_start"] = "RELEASED" if released_start(args) else "NO_MOTION_WRITE_RECORDED"
            if args.released:
                # The drive's own fresh released report, checked by the firmware and the library's measured gate.
                meta["start_basis"] = "released report (--released); the operator owns that no command is pending"
        meta.update(repository_state())
        if campaign is not None:
            meta["campaign"] = dict(campaign.summary(), before=True)
    else:
        meta["tx_hex"] = COMMANDS[args.command].hex()
    motion, stop = motion_weight(args.command, fields) if is_trial else (0, 0)

    def record(line):
        """The ledger read and checked again under the lock, then the send entry, synced before the line
        goes out: it counts even if the host then fails."""
        campaign.load()
        campaign.check(args.command, fields, args.persistence_specimen)
        entry = {"event": "send", "utc": clock.utc(), "command": args.command,
                 "route": TRIALS[args.command][0], "node": fields[0], "trial": fields[1],
                 "motion": motion, "stop": stop, "line": line, "output": str(args.output),
                 "image": meta.get("image")}
        if args.command in SETTINGS_ROUTES:
            entry["settings"] = 1
        if args.persistence_specimen is not None:
            entry["persistence_specimen"] = args.persistence_specimen
            meta["persistence_specimen"] = args.persistence_specimen
            meta["prior_specimen_attempts"] = campaign.specimen_attempts(args.persistence_specimen)
        if args.command in ("velocity", "velocity-change", "velocity-nmt"):
            entry["scope"] = VELOCITY_SCOPE
            entry["range_probe"] = bool(fields[20])
            entry["reverse_probe"] = bool(fields[21])
        if args.command == "clear-alarm":
            entry["clear_method"] = args.method
        if args.command == "controlword":
            entry["controlword"] = "0x%04X" % fields[3]
        if args.unattended_waiver:
            entry["unattended_waiver"] = args.unattended_waiver
        if args.waiver_covers_motion:
            entry["waiver_covers_motion"] = True
        campaign.append(entry)
    data = bytearray()
    try:
        port = backend.open(args.port, args.baud)
        try:
            if is_trial:
                capture, reason = run_trial(args, fields, port, clock, meta, record if campaign else None)
                data = capture.data
                meta["reason"] = reason
                # Before the attendant's questions after the route: the cutoff may be needed now.
                body = data[meta["prefix_bytes"]:]
                if args.command == "restore":
                    import s2_evidence
                    meta["backup"] = backup_values(s2_evidence.replay_bytes(body, meta))
                    unrecorded = restore_unrecorded(args.command, fields, body, meta["backup"])
                    if unrecorded:
                        meta["backup_unrecorded"] = unrecorded
                if args.command == "input-trial":
                    import s2_evidence
                    report = s2_evidence.replay_bytes(data, meta)
                    result = next((r.values for r in report.records if r.kind == "TRIAL_INPUT_EDIT" and
                                   r.status == "parsed"), {})
                    submitted = any(r.kind == "RESULT" and r.status == "parsed" and r.values.get("dir") and
                                    r.values.get("possible") for r in report.records)
                    meta["input_settled"] = ((reason == "refused" and report.verdict == "refused") or
                                             (reason == "ended" and bool(result) and
                                              not report.trace_lost and not report.tail_lost and not result["review"] and
                                              ((report.verdict == "complete" and result["restored"]) or
                                               (report.verdict == "failed-evidence" and not submitted))))
                for key, check in (("velocity_alert", velocity_alert), ("enable_alert", enable_alert),
                                   ("controlword_alert", controlword_alert), ("position_change_alert", position_change_alert)):
                    alert = check(args.command, fields, body)
                    if alert:
                        meta[key] = alert
                        print("ALERT: " + alert, file=sys.stderr)
            else:
                # Retain any already waiting output; never flush unseen evidence.
                data.extend(port.read(port.in_waiting))
                meta["prefix_bytes"] = len(data)
                if port.write(COMMANDS[args.command]) != 1:
                    raise RuntimeError("short command write; do not replay")
                until = clock.monotonic() + args.seconds
                while clock.monotonic() < until:
                    data.extend(port.read(min(max(port.in_waiting, 1), 4096)))
                    if len(data) > 131072:
                        raise RuntimeError("bounded capture capacity exceeded")
                if args.command in REPLIES:
                    # Only bytes after the request: a stale reply already waiting decides nothing.
                    meta["reply"], meta["reply_status"] = reply_line(args.command, data[meta["prefix_bytes"]:])
                if args.command == "mixed-frames":
                    meta["mixed"] = mixed_summary(data[meta["prefix_bytes"]:])
                    if not meta["mixed"]["consistent"]:
                        meta["reply_status"] = 1
        finally:
            port.close()
        meta["status"] = "captured"
    except Exception as error:  # Raw bytes and the reason are kept; nothing is replayed.
        meta["status"] = "failed"
        meta["error"] = str(error)
        raise
    finally:
        meta["ended_utc"] = clock.utc()
        # This runner never resets the MCU, so any boot output here is a restart nobody asked for.
        meta["unrequested_restart"] = unrequested_restart(data, meta.get("prefix_bytes", 0)) or False
        if meta["unrequested_restart"]:
            print("ALERT: " + restart_alert(meta["unrequested_restart"]), file=sys.stderr)
        if campaign is not None and "line" in meta and \
                meta.get("reason") not in ("campaign_unwritten", "campaign_refused"):
            try:  # The send entry already counts it; this records how it ended.
                result = {"event": "result", "utc": meta["ended_utc"], "trial": fields[1],
                          "node": fields[0], "reason": meta.get("reason"), "status": meta.get("status"),
                          "aborted": meta.get("aborted", False), "output": str(args.output)}
                if args.command == "input-trial":
                    result["input_settled"] = meta.get("input_settled", False)
                campaign.append(result)
            except OSError as error:
                meta["campaign_error"] = str(error)
        if is_trial and meta.get("status") == "captured":
            after_capture(args, fields, ask, operator)
        (args.output / "rx.bin").write_bytes(bytes(data))
        (args.output / "rx.txt").write_bytes(bytes(data).decode("utf8", errors="replace").encode("utf8"))
        (args.output / "request.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf8")
    print_received(data)
    print("\nEvidence:", args.output)
    restarted = meta["unrequested_restart"]
    if restarted:
        print("ALERT: " + restart_alert(restarted), file=sys.stderr)  # Again after the dump, where it is seen.
    if not is_trial:
        return RESTART_STATUS if restarted else meta.get("reply_status", 0)
    import s2_evidence  # Imported here: s2_evidence imports this module's COMMANDS.
    report = s2_evidence.replay_capture(args.output, manifest=Path(args.output) / "absent.json")
    print("verdict:", report.verdict, "failure:", report.failure_name or report.failure, "reason:", meta["reason"])
    # 4: a velocity, released-start enable or controlword record whose node may still move, whatever else the
    # record shows; 2: nothing admitted; 1: damaged, unfinished or contradictory; 3: a consistent record of a failure.
    alert = (meta.get("velocity_alert") or meta.get("enable_alert") or meta.get("controlword_alert") or
             meta.get("position_change_alert"))
    if alert:
        print("ALERT: " + alert, file=sys.stderr)
        return VELOCITY_ALERT_STATUS
    if restarted:
        return RESTART_STATUS
    if meta.get("timing_refusal"):
        print("REFUSED: %s; no trial line sent" % meta["timing_refusal"], file=sys.stderr)
    if meta["reason"] != "ended":
        return 1 if meta["reason"] == "no_end" else 2
    if args.command == "input-trial" and not meta.get("input_settled"):
        print("INPUT TRIAL UNSETTLED: review the retained baseline and trial evidence", file=sys.stderr)
        return 1
    if meta.get("backup_unrecorded"):
        print("BACKUP UNRECORDED: " + meta["backup_unrecorded"], file=sys.stderr)
        return 1
    if report.verdict in ("incomplete", "inconsistent"):
        return 1
    if args.command == "limits-snapshot" and args.b4_baseline:
        try:
            check_b4_final(args.output, args.node, args.serial, args.b4_values, args.b4_image)
        except (OSError, ValueError, TypeError) as error:
            print("B4 final verification failed:", error, file=sys.stderr)
            return 1
    return 3 if report.verdict == "failed-evidence" else 0


if __name__ == "__main__":
    raise SystemExit(main())
