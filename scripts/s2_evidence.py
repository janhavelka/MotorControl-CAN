#!/usr/bin/env python3
"""Replay retained S2 bench captures offline; never opens a port or edits evidence.

A capture is an output directory of scripts/s2_bench.py: rx.bin (authoritative
bytes), rx.txt and request.json. An s2_pdo.py session directory (session.json,
no request.json) gets the verdict "unsupported": scripts/s2_pdo.py analyze reads
it. GRAMMAR below describes bench text records;
interleaved shared-console JSONL uses console_jsonl's existing record rules. To
support a new bench record add one row, and name its signals to have it reach
the transition log. Lines matching no row are preserved and counted, never dropped.

Verdicts are separate facts. "complete" means a consistent, fully terminated
capture of a successful record, not a qualified device behavior. A raw upload is
never a typed success, whatever its bytes: only a typed EVIDENCE terminal counts
as one, and width disagreements with the EDS stay listed.
"""

import argparse
from collections import Counter
from dataclasses import dataclass, field
from functools import lru_cache
import hashlib
import json
from pathlib import Path
import re
from typing import NamedTuple

from s2_bench import COMMANDS, sign_line
from console_jsonl import record_problems


ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "docs/bench/SHA256SUMS.json"
TIME_BASIS = "firmware processing microseconds; receive bounds are separate, no wall clock"

# Firmware enumerations as currently declared. Older images may number these
# differently, so raw values are always retained next to the current name.
OUTCOMES = ("SUCCESS", "SERVER_ABORT", "CLIENT_ABORT", "TIMEOUT", "CANCELLED", "BUS_OFF", "REBOOT",
            "BINDING_INVALIDATED", "CORRELATION_LOST", "TRANSPORT_ERROR", "UNSUPPORTED",
            "UNCONFIRMED_SENT")
FAILURES = ("NONE", "AUTHORIZATION", "ADMISSION", "SERVICE", "CORRELATION", "EVIDENCE_LOSS",
            "INVALIDATED", "DEADLINE", "READBACK")
# BenchRoute RouteFailure, printed in a TRIAL header.
TRIAL_FAILURES = ("NONE", "AUTHORIZATION", "ADMISSION", "SERVICE", "CORRELATION", "EVIDENCE_LOSS",
                  "INVALIDATED", "DEADLINE", "PREREQUISITE", "OBSERVATION", "ACTION", "REFUSED", "ABORTED")
# owner DiagnosticKind; RESYNC, TX_EXPIRED and LISTENER from prompt 55.
RX, TX, TX_REPORT, TERMINAL, CONTROLLER, RECOVERY, RESYNC, TX_EXPIRED, LISTENER = range(9)

# Native values worth tracking as status. Anything else stays in the record list.
STATUS_OBJECTS = {
    (0x6041, 0): "statusword_6041", (0x6061, 0): "mode_display_6061", (0x603F, 0): "fault_code_603f",
    (0x1001, 0): "error_register_1001", (0x1017, 0): "heartbeat_ms_1017",
    (0x2100, 0): "monitor_2100", (0x2101, 0): "monitor_2101", (0x2102, 0): "monitor_2102",
    (0x60FD, 0): "digital_inputs_60fd",
}


# ---------------------------------------------------------------- record grammar
def _result_signals(record, node):
    """A failure is a transition too: terminal outcome and uncertainty are health."""
    values = record.values
    out = [("health", "sdo_outcome", node, values["outcome"]),
           ("health", "effect_uncertain", node, values["uncertain"])]
    name = STATUS_OBJECTS.get(tuple(values["object"]))
    if name and values["outcome"] == 0:
        out.append(("status", name, node, "0x" + _value(values).hex()))
    return out


def _value(values):
    """Actual indicated bytes as most-significant-first, for a readable native value."""
    return bytes(reversed(bytes.fromhex(values["data"])[:values["size"]]))


def _frame_signals(record, _node):
    values, kind = record.values, record.values["k"]
    identifier = values.get("id", 0)
    payload = bytes.fromhex(values["data"])
    if kind == RX and 0x700 < identifier <= 0x77F and values.get("dlc") == 1:
        return [("nmt", "wire_state", identifier - 0x700, "0x%02x" % payload[0])]
    if kind == RX and 0x80 < identifier <= 0xFF:
        return [("health", "emcy", identifier - 0x80, payload.hex())]
    if kind == TX:
        return [("controller", "tx_enqueue_ok", None, values["ok"])]
    if kind == TX_REPORT:
        return [("controller", "tx_report_ok", None, values["ok"])]
    if kind == CONTROLLER:
        return [("controller", "controller_state", None, values.get("ctrl", record.raw))]
    if kind == RECOVERY:
        return [("controller", "recovery", None, values.get("rec", record.raw))]
    if kind == RESYNC:
        return [("health", "resync_step", values.get("ch"), values.get("rs"))]
    if kind == TX_EXPIRED:
        return [("controller", "tx_expired", None, True)]
    if kind == LISTENER:
        return [("controller", "no_listener", None, values.get("nl"))]
    return []


def _event_signals(record, _node):
    values = record.values
    identifier, payload = values["id"], bytes.fromhex(values["data"])
    if 0x700 < identifier <= 0x77F:
        return [("nmt", "wire_state", identifier - 0x700, "0x%02x" % payload[0]),
                ("nmt", "event_disposition", identifier - 0x700, values["disposition"])]
    if 0x80 < identifier <= 0xFF:
        return [("health", "emcy", identifier - 0x80, payload.hex())]
    return [("nmt", "event_other", None, record.raw)]


def _boot_signals(record, _node):
    return [("health", "boot", None, record.raw)]


# Soak status names, by the question they answer. A value signal keeps its object in its name.
SOAK_HEALTH = {"health", "streak", "lastError"}
SOAK_NETWORK = {"nmt", "eligibility", "heartbeat", "unresolved", "nodeEpoch", "serverSessions", "producer"}
SOAK_VALUES = {"6041", "6061", "2100", "2101", "2102", "6064", "606c", "1000", "1009", "100a", "1018:00",
               "1018:01", "1018:02", "1018:03", "2000", "2001"}


def _soak_category(signal):
    return ("health" if signal in SOAK_HEALTH else "nmt" if signal in SOAK_NETWORK else
            "status" if signal in SOAK_VALUES else "controller")


def _soak_transition(record, _node):
    values = record.values
    return [(_soak_category(values["sig"]), values["sig"], values["node"] or None, "0x%x" % values["to"])]


def _soak_emcy(record, _node):
    return [("health", "emcy", record.values["node"], record.values["data"])]


def _soak_boot(record, _node):
    return [("health", "boot_up", record.values["node"], record.values["data"])]


def _soak_stop(record, _node):
    return [("health", "reads_stopped", record.values["node"], record.values["reason"])]


class Row(NamedTuple):
    """One line form. fields tokens are name:type, optional ?, optional >canonical name."""
    kind: str  # Record kind; several rows may share one across firmware versions.
    head: str  # Exact line prefix.
    role: str  # start, refused, header, terminal, traffic, tail, end, response, boot, error.
    fields: str = ""  # Empty for a fixed text line.
    time: str = ""  # Field holding firmware processing time, if any.
    signals: object = ()  # (category, field, ...) names, or a function(record, node).
    per_node: bool = False  # Tuple signals belong to this record's node field.


# epoch is the controller epoch of that frame. txk/txr/txf are its local TX identity.
_FRAME = ("k:u p:u id:x ext:b rtr:b dlc:u data:h ok:b exact:b t:u bounds:b lo:u hi:u "
          "epoch:u? step:u? op:u? ctrl:s? rec:s? causes:x? rs:u? ch:u? nl:b? txk:u? txr:u? txf:u? txc:u?")
_FRAME_OLD = "kind:u>k time:u>p id:x ext:b rtr:b dlc:u data:h accepted:b>ok captureKnown:b>exact"
# req is the transfer's request, oreq the owner's result handle, ne the node epoch at admission,
# reason the owner's closure and st its stages: bit0 adapter admitted, bit1 controller accepted,
# bit2 queued, bit3 possible TX, bit4 confirmed TX, bit5 acknowledged, bit6 uncertain, bit7 cleanup.
_RESULT = ("op:u? req:u? oreq:u? step:u object:o dir:u? outcome:u ack:b possible:b uncertain:b abort:x "
           "cleanup:b? size:u data:h admitted:u completed:u epoch:u? ne:u? reason:u? st:x? node:u?")
_STATS = (("controller", "running"), ("controller", "inhibited"), ("controller", "flags"),
          ("health", "dropped"), ("health", "errors"), ("health", "stackFree"))
_PONG = (("health", "base"), ("health", "elf"), ("health", "sdk"), ("controller", "running"),
         ("controller", "active"), ("controller", "silent"), ("controller", "pinsReady"))
_NETWORK = (("nmt", "state"), ("nmt", "qualified"), ("nmt", "pending"), ("nmt", "observed"),
            ("nmt", "expired"), ("nmt", "producerKnown"), ("nmt", "ms"), ("nmt", "epoch"),
            ("health", "dropped"))
_RECORD_HEALTH = (("health", "failure"), ("health", "lost"), ("health", "tailLost"))
# One fresh state read of a trial route: blocks present, then raw 1001/603F/2100/6041/6061/6064/606C.
_TRIAL_SNAPSHOT = "passed:b blocks:x 1001:x 603f:x 2100:x 6041:x 6061:x 6064:i 606c:i"
_TRIAL_VALUES = (("status", "2100"), ("status", "6041"), ("status", "6061"))

GRAMMAR = (
    # Attended bench routes (examples/s2_bench/BenchRoute.h). The admission row precedes the
    # header row, whose prefix it shares. Summaries sit between the header and the terminals.
    Row("ADMITTED", "TRIAL admitted", "start", "route:s node:u trial:u motion:u case:u"),
    Row("REFUSED", "TRIAL_REFUSED ", "refused", "reason:s node:u? trial:u?"),
    Row("TRIAL_ABORTING", "TRIAL_ABORTING", "response"),
    Row("TRIAL_ABORT_REFUSED", "TRIAL_ABORT refused", "response", "reason:s"),
    # lossCancel: lost evidence withdrew an active enable or move locally (no stop, nothing sent).
    Row("TRIAL", "TRIAL ", "header",
        "id:u node:u route:s failure:u why:s lost:b terminals:u traffic:u tail:u tailLost:b summaries:u "
        "step:u cycles:u motion:u case:u unsettled:b gap:u lossCancel:b?",
        signals=_RECORD_HEALTH + (("health", "why"), ("health", "lossCancel")), per_node=True),
    # pred: a rearm's named predecessor; c6: word67's cycles after 0006; rel and base: a move's relative
    # base (0 absolute) and witness position. Records before 2026-11-04 have none of them. reverse (protocol
    # 12): a velocity's reverse probe, with which its rpm is the magnitude of a negative rate.
    Row("TRIAL_PLAN", "TRIAL_PLAN ", "summary",
        "route:s node:u trial:u attended:b cycles:u? interval:u? start:u? shaft:u? status:x? pt:i? vt:i? "
        "deadline:u? kind:u? be:u? sp:i? target:i? rpm:u? up:u? down:u? after:u? sd:u? si:u? pred:u? c6:u? "
        "rel:u? base:i? code:u? case:u? obs:u? dur:u? method:u? search:u? creep:u? ramp:u? offset:i? value:i? "
        "probe:u? reverse:b? word:x? mode:u? replacement:i? duration:u? stop:u? changes:b? experiment:b? di:u? edit:u?"),
    Row("TRIAL_NMT", "TRIAL_NMT ", "summary",
        "offered:b phase:u failure:u start:u stopEnd:u preopEnd:u resume:u due:u end:u"),
    Row("TRIAL_NMT_STEP", "TRIAL_NMT_STEP ", "summary",
        "which:u attempted:b terminal:b outcome:u possible:b confirmed:b request:u deadline:u completed:u observed:u"),
    Row("TRIAL_NMT_SAMPLE", "TRIAL_NMT_SAMPLE ", "summary",
        "which:u present:b cycle:u status:x monitor:x mode:x position:i velocity:i lo:u hi:u"),
    Row("TRIAL_CHANGE", "TRIAL_CHANGE ", "summary",
        "possible:b started:b writes:u due:u end:u"),
    Row("TRIAL_VELOCITY_CHANGE", "TRIAL_VELOCITY_CHANGE ", "summary",
        "rpm:u after:u attempted:b admitted:b present:b terminal:b exec:u possible:b uncertain:b failure:u"),
    Row("TRIAL_RES", "TRIAL_RES ", "summary",
        "stack0:u stack1:u heap0:u heap1:u heapMin:u largest:u gap:u dropped:u admission:u started:u completed:u "
        "tec0:u? rec0:u? tec1:u? rec1:u?",
        "completed", (("health", "stack1"), ("health", "heapMin")), True),
    # The first of two fresh check reads (released-quick, word67, a relative move); the check judged both.
    # A paired arming (Ta, Te; route protocol 16): the first node's checked read, kept when the route moved on
    # to the other node, whose reads are TRIAL_FIRST, TRIAL_CHECK and TRIAL_LAST, each then with node=.
    Row("TRIAL_PAIR_CHECK", "TRIAL_PAIR_CHECK ", "summary", "node:u " + _TRIAL_SNAPSHOT, signals=_TRIAL_VALUES,
        per_node=True),
    Row("TRIAL_FIRST", "TRIAL_FIRST ", "summary", _TRIAL_SNAPSHOT + " node:u?"),
    Row("TRIAL_CHECK", "TRIAL_CHECK ", "summary", _TRIAL_SNAPSHOT + " node:u?"),
    Row("TRIAL_LAST", "TRIAL_LAST ", "summary", _TRIAL_SNAPSHOT + " node:u?", signals=_TRIAL_VALUES, per_node=True),
    # The history route's 1003, raw: the count, then only the entries it names. Never interpreted.
    Row("TRIAL_HISTORY", "TRIAL_HISTORY ", "summary", "count:u e1:x? e2:x? e3:x? e4:x?"),
    Row("TRIAL_EMCY", "TRIAL_EMCY ", "summary", "data:h", signals=(("health", "data"),), per_node=True),
    Row("TRIAL_STATUS", "TRIAL_STATUS ", "summary", "code:u detail:i"),
    Row("TRIAL_LIMIT_CHECK", "TRIAL_LIMIT_CHECK ", "summary",
        "soft:u guard:u home17:u detail17:i switch17:x home18:u detail18:i switch18:x "
        "home24:u detail24:i switch24:x home29:u detail29:i switch29:x"),
    Row("TRIAL_INPUT_EDIT", "TRIAL_INPUT_EDIT ", "summary", "edited:b restored:b review:b samples:u"),
    # acknowledge-standstill (route protocol 21, backlog S19): the session's possible-motion fences before and
    # after AxisSession::acknowledgeStandstill (bit 0 move, 1 velocity needs-stop, 2 homing needs-stop, 3 the
    # fault fence; ff before the route's standstill check passed) and whether the library acknowledged the pair.
    # fault (2026-12-10, A3) is the line's acknowledgeFault: whether acknowledgeFaultCleared was asked first;
    # records from before it have no fault field.
    Row("TRIAL_STANDSTILL", "TRIAL_STANDSTILL ", "summary", "before:x acknowledged:b after:x fault:b?"),
    # The enable, stop and move summaries publish their results under names of their own: one record can
    # hold a move and its planned stop, and the transition log keys on (category, signal, node).
    Row("TRIAL_ENABLE", "TRIAL_ENABLE ", "summary",
        "own:b state:u outcome:u>enableOutcome exec:u completion:u uncertain:b>enableUncertain effects:b mask:x "
        "cursor:u observations:u op:u pt:i vt:i s0:x m0:x p0:i",
        signals=(("health", "enableOutcome"), ("health", "enableUncertain")), per_node=True),
    Row("TRIAL_GUARD", "TRIAL_GUARD ", "summary", "state:u enableOp:u releaseOp:u code:u detail:i "
        "releaseOutcome:u releaseExec:u uncertain:b experiments:u switchedOn:b", per_node=True),
    Row("TRIAL_ENABLE_FAULT", "TRIAL_ENABLE_FAULT ", "summary", "signal:u>enableFault",
        signals=(("health", "enableFault"),), per_node=True),
    Row("TRIAL_ENABLE_STEP", "TRIAL_ENABLE_STEP ", "summary",
        "word:u present:b status:x monitor:x position:i velocity:i history:b outcome:u ack:b possible:b "
        "uncertain:b"),
    Row("TRIAL_STOP", "TRIAL_STOP ", "summary",
        "kind:u path:u>stopPath final:u own:b state:u outcome:u>stopOutcome exec:u completion:u uncertain:b "
        "effects:b pred:x documented:b basis:u observations:u op:u",
        signals=(("health", "stopPath"), ("health", "stopOutcome")), per_node=True),
    Row("TRIAL_BEST_EFFORT", "TRIAL_BEST_EFFORT ", "summary",
        "which:u own:b state:u outcome:u exec:u admitted:b effects:b op:u"),
    # The predecessor a rearm followed (pword from 2026-11-04 on), and the session's latest word after
    # it: none after a lost 000F.
    Row("TRIAL_REARM", "TRIAL_REARM ", "summary", "pword:x? predop:u predus:u latest:b word:x latestop:u",
        signals=(("health", "latest"), ("status", "word")), per_node=True),
    # released-quick and word67: the session's latest word at admission, which may be none, and after.
    Row("TRIAL_CONTROL", "TRIAL_CONTROL ", "summary", "prior:b pword:x pop:u pus:u latest:b word:x latestop:u",
        signals=(("health", "latest"), ("status", "word")), per_node=True),
    # relative and a relative move: the 607A read before the writes, the firmware's own record of the
    # last 607A it had acknowledged on that node, and a relative move's witness. Never a base measurement.
    Row("TRIAL_BASE", "TRIAL_BASE ", "summary",
        "read:b target:i known:b prev:i prevTrial:u prevRelative:b basis:u witness:i"),
    # The host's move evidence as the firmware received it, then the session's MoveContext and its
    # five kept samples (admission, latest, acceptance, absence, completed), raw.
    # settings-2202, io-di3, subdivision and loop: the transaction's result, its configuration epochs and whether
    # the owner and the session followed; then the group raw, which=0 the prior read and which=1 the matched
    # readback (subdivision: TRIAL_DRIVER below; loop: TRIAL_CONTROL_GROUP).
    Row("TRIAL_SETTINGS", "TRIAL_SETTINGS ", "summary",
        "prepared:b noop:b state:u outcome:u>settingsOutcome changed:x confirmed:x effects:b "
        "uncertain:b>settingsUncertain cfg0:u cfg1:u>configuration followed:b",
        signals=(("health", "settingsOutcome"), ("health", "settingsUncertain"), ("status", "configuration")),
        per_node=True),
    Row("TRIAL_LIMITS", "TRIAL_LIMITS ", "summary", "which:u present:b 2202:x entries:u min:i max:i"),
    Row("TRIAL_TRAVEL", "TRIAL_TRAVEL ", "summary", "case:u min:i max:i qualification:u"),
    Row("TRIAL_IO", "TRIAL_IO ", "summary",
        "which:u present:b entries:u polarity:x di0:x di1:x di2:x di3:x di4:x di5:x di6:x"),
    Row("TRIAL_INPUTS", "TRIAL_INPUTS ", "summary", "present:b 2101:x 60fd:x",
        signals=(("status", "2101"), ("status", "60fd")), per_node=True),
    # A move's observer node: its check, its cycles summarized (recorded, never judged), its check and
    # last reads, then both nodes' copied RX and unaccepted counts and the interface's own counters.
    Row("TRIAL_OBSERVER", "TRIAL_OBSERVER ", "summary",
        "node:u checked:b passed:b why:s cycles:u stopped:b moved:b>observerMoved pmin:i pmax:i vmax:i or2100:x "
        "emcy:b edata:h", signals=(("status", "observerMoved"),), per_node=True),
    Row("TRIAL_OBSERVER_CHECK", "TRIAL_OBSERVER_CHECK ", "summary", _TRIAL_SNAPSHOT),
    Row("TRIAL_OBSERVER_LAST", "TRIAL_OBSERVER_LAST ", "summary", _TRIAL_SNAPSHOT),
    Row("TRIAL_NODES", "TRIAL_NODES ", "summary",
        "gap:u n1rx:u n1unmatched:u n2rx:u n2unmatched:u dropped0:u dropped1:u unmatched0:u unmatched1:u "
        "lost0:u lost1:u n1:u? n2:u?"),
    # counter-zero and clear-alarm: the session's clear context, each write by slot, the alarm incident
    # or the counter baseline, and the extra observation, all raw. method (protocol 10): the context's
    # AlarmClearMethod, 0 for 2301 and 1 for 6040 bit 7; TRIAL_PLAN's method is the line's 1 or 2.
    Row("TRIAL_CLEAR", "TRIAL_CLEAR ", "summary",
        "own:b kind:u state:u outcome:u>clearOutcome exec:u completion:u uncertain:b>clearUncertain effects:b "
        "one:b>valueOneMayRemain coords:b final:b observations:u op:u blocked:b>clearBlocked method:u?",
        signals=(("health", "clearOutcome"), ("health", "clearUncertain"), ("health", "valueOneMayRemain"),
                 ("health", "clearBlocked")), per_node=True),
    Row("TRIAL_CLEAR_STEP", "TRIAL_CLEAR_STEP ", "summary",
        "slot:u present:b object:o value:x outcome:u ack:b possible:b uncertain:b"),
    Row("TRIAL_INCIDENT", "TRIAL_INCIDENT ", "summary",
        "present:b 1001:x 603f:x count:u 2100:x 2101:x 2102:x 6041:x 6061:x"),
    Row("TRIAL_BASELINE", "TRIAL_BASELINE ", "summary", "present:b 6064:i 606c:i"),
    # mode1 and mode3 (prompt 57): the session's typed mode select, raw. start 1 NOT_ENABLED, 2 POWER_UP;
    # requested and from the 6060 written and the 6061 at admission; wout the 6060 terminal's outcome (255
    # when none is held) and ack its acknowledgement; s0/m0/p0 the admission report, s1/m1/mode/p1/v1 the
    # last cycle. Completion is the drive's 6061 report, never the acknowledgement.
    Row("TRIAL_MODE", "TRIAL_MODE ", "summary",
        "own:b start:u requested:u from:u state:u outcome:u>modeOutcome exec:u completion:u>modeCompletion "
        "uncertain:b>modeUncertain effects:b observations:u op:u wout:u ack:b s0:x m0:x p0:i s1:x m1:x mode:u "
        "p1:i v1:i",
        signals=(("health", "modeOutcome"), ("health", "modeCompletion"), ("health", "modeUncertain")),
        per_node=True),
    # release (prompt 57): the session's release, raw. row 1..4 the measured table's (5 REFUSED, 6 EXPERIMENT),
    # refusal its reason, word and send the chosen word and whether one was sent, wout the word's terminal outcome
    # (255 when none is held), s0/m0/v0/loop the admission report (loop -1 without a fresh 2500), s1/m1/v1 the
    # settled report. Never a standstill claim.
    Row("TRIAL_RELEASE", "TRIAL_RELEASE ", "summary",
        "own:b row:u refusal:u word:x send:b experiment:b state:u outcome:u>releaseOutcome exec:u "
        "completion:u>releaseCompletion uncertain:b>releaseUncertain observations:u wout:u ack:b s0:x m0:x v0:i "
        "loop:i s1:x m1:x v1:i running:b alarm:b fault:b",
        signals=(("health", "releaseOutcome"), ("health", "releaseCompletion"), ("health", "releaseUncertain")),
        per_node=True),
    # save (prompt 57): the session's one 2300=2 through prepareSave, raw. prepared whether the library prepared
    # it, state/outcome/exec the persistence context's, guardsOff the guards it ran without, written/wire/ack/abort
    # the 2300 terminal (wire 255 when none is held), cfg0/cfg1 the configuration epochs around it. An
    # acknowledgement claims no durability.
    Row("TRIAL_SAVE", "TRIAL_SAVE ", "summary",
        "prepared:b state:u outcome:u>saveOutcome exec:u attempts:u guardsOff:x uncertain:b>saveUncertain "
        "written:b wire:u ack:b abort:x cfg0:u cfg1:u followed:b r2300a:i? r2300b:i?",
        signals=(("health", "saveOutcome"), ("health", "saveUncertain")), per_node=True),
    # restore (prompt 61): TRIAL_SAVE's fields for the one 2300=1, then the backup record it named.
    Row("TRIAL_RESTORE", "TRIAL_RESTORE ", "summary",
        "prepared:b state:u outcome:u>saveOutcome exec:u attempts:u guardsOff:x uncertain:b>saveUncertain "
        "written:b wire:u ack:b abort:x cfg0:u cfg1:u followed:b r2300a:i r2300b:i",
        signals=(("health", "saveOutcome"), ("health", "saveUncertain")), per_node=True),
    # printed (fix round f2): the backup's typed values were printed before the download, at printedUs.
    Row("TRIAL_BACKUP", "TRIAL_BACKUP ", "summary",
        "record:u fields:u groups:x unknownGroups:x unknown:x complete:b printed:b? printedUs:u?"),
    # Fix round f2: Tf's backup values, printed while the route holds before its download.
    Row("TRIAL_BACKUP_VALUES", "TRIAL_BACKUP_VALUES ", "response", "trial:u node:u record:u fields:u groups:x"),
    Row("BACKUP_FIELD", "BACKUP_FIELD ", "response", "trial:u n:u object:o raw:x write:u"),
    # Tc: the comparison with the node's backup, each backup field and the typed re-apply plan (never written).
    Row("TRIAL_COMPARE", "TRIAL_COMPARE ", "summary",
        "record:u after:u compared:b fields:u unchanged:u reapply:u changed:u notReread:u writes:x "
        "groupsUnknown:x complete:b"),
    Row("COMPARE_FIELD", "COMPARE_FIELD ", "summary", "n:u object:o backup:x now:x reread:b change:u write:u"),
    Row("COMPARE_REAPPLY", "COMPARE_REAPPLY ", "summary",
        "writes:x rpm:u up:u down:u softLimit:u subdivision:u inverted:x di1:u di2:u di3:u di4:u di5:u di6:u "
        "di7:u loop:u"),
    Row("TRIAL_EXTRA", "TRIAL_EXTRA ", "summary", "block:u fields:u 1001:x 603f:x 6064:i 606c:i"),
    Row("TRIAL_EVIDENCE", "TRIAL_EVIDENCE ", "summary",
        "record:u as:u am:x av:x cs:u cm:x cv:x rule:u dt:x hw:x sw:x vid:x pc:x rev:x mc:x fc:x rb:u?"),
    Row("TRIAL_MOVE", "TRIAL_MOVE ", "summary",
        "own:b state:u phase:u phases:x outcome:u>moveOutcome int:u setup:u exec:u completion:u>moveCompletion "
        "rearm:u uncertain:b>moveUncertain readUnc:b effects:b cycles:u op:u target:i mask:x ev:x trigger:b "
        "rearmed:b fenced:b>moveFenced code:u detail:i",
        signals=(("health", "moveOutcome"), ("health", "moveCompletion"), ("health", "moveUncertain"),
                 ("health", "moveFenced")),
        per_node=True),
    Row("TRIAL_MOVE_SAMPLE", "TRIAL_MOVE_SAMPLE ", "summary",
        "which:u present:b cycle:u status:x monitor:x mode:x feedback:b position:i velocity:i lo:u hi:u"),
    # home (protocol 6): the reads requestHome consumed and its refusal; gate is always 0 (CLOSED).
    Row("TRIAL_HOME", "TRIAL_HOME ", "summary",
        "method:u gate:u identity:b io:b state:b driver:b 2101:x 2200:x 2201:x admitted:b"),
    # velocity (protocol 6; protocol 7 adds gate, always 2 ATTENDED_EXPERIMENT, with start and stop 0;
    # protocol 9 adds probe, prompt 59's range probe, also on TRIAL_PLAN; protocol 12 adds reverseProbe,
    # prompt 59's reverse probe, TRIAL_PLAN's reverse, while reverse stays the qualification, always 0): the
    # host's evidence as received, the session's VelocityContext, its preparation-anchored timeline and its
    # admission and latest samples, raw. TRIAL_VELOCITY's rpm is the signed rate. Its stop is TRIAL_STOP.
    Row("TRIAL_VELOCITY_EVIDENCE", "TRIAL_VELOCITY_EVIDENCE ", "summary",
        "record:u layout:u gate:u start:b stop:b kind:u max:u reverse:b modeChange:b dt:x hw:x sw:x vid:x pc:x "
        "rev:x mc:x fc:x probe:b? reverseProbe:b?"),
    Row("TRIAL_VELOCITY", "TRIAL_VELOCITY ", "summary",
        "own:b state:u phase:u outcome:u>velocityOutcome first:u int:u setup:u exec:u completion:u>velocityCompletion "
        "stop:u sexec:u uncertain:b>velocityUncertain effects:b needs:b fenced:b>velocityFenced running:b cycles:u "
        "polls:u op:u sop:u rpm:i code:u detail:i",
        signals=(("health", "velocityOutcome"), ("health", "velocityCompletion"), ("health", "velocityUncertain"),
                 ("health", "velocityFenced")), per_node=True),
    Row("TRIAL_VELOCITY_TIME", "TRIAL_VELOCITY_TIME ", "summary",
        "started:u due:u deadline:u stopAt:u serviced:u smask:x cmask:x"),
    Row("TRIAL_VELOCITY_SAMPLE", "TRIAL_VELOCITY_SAMPLE ", "summary",
        "which:u present:b cycle:u status:x monitor:x mode:x position:i velocity:i lo:u hi:u"),
    # Backlog S17 (records from 2026-11-09 after trial 1310): the run's final-enable report window in
    # microseconds, its most extra cycles, the cycles that still showed word 7's report and word 15's
    # acknowledgement time; TRIAL_VELOCITY_SAMPLE which=2 and 3 are the first and last such cycle, which=4
    # the cycle that reported the enable. Earlier records have neither.
    Row("TRIAL_VELOCITY_WINDOW", "TRIAL_VELOCITY_WINDOW ", "summary",
        "window:u spacing:u cycles:u pending:u ack:u"),
    # velocity-target (protocol 8, ledger gate Q03): the line's value and its four bytes as written, the 60FF
    # download's terminal (outcome 255 while none settled), the upload's raw bytes after an acknowledged
    # download and whether they are the written ones, and the read after it (0 none, 1 the check's
    # standstill, 2 not). Raw: what the bytes mean for the drive's signedness is the reviewer's.
    Row("TRIAL_VELOCITY_TARGET", "TRIAL_VELOCITY_TARGET ", "summary",
        "value:i tx:h written:b outcome:u ack:b uncertain:b abort:x read:b size:u data:h match:b after:u"),
    # subdivision (protocol 9, prompt 59): after TRIAL_SETTINGS, 2200 and 2201 raw (2201 decimal) of the prior
    # read (which=0), the readback uploads as delivered (1) and the DRIVER read after the transaction (2),
    # then the 2201 download's own terminal (outcome 255 while none settled). Raw: the reviewer judges them.
    Row("TRIAL_DRIVER", "TRIAL_DRIVER ", "summary", "which:u present:b 2200:x 2201:u"),
    Row("TRIAL_SUBDIVISION", "TRIAL_SUBDIVISION ", "summary",
        "requested:u written:b outcome:u ack:b uncertain:b abort:x"),
    # loop (protocol 13, backlog S21): after TRIAL_SETTINGS, 2500 and 2501 raw (decimal) of the prior CONTROL read
    # (which=0), the readback uploads as delivered (1) and the CONTROL read after the transaction (2), then the 2500
    # download's own terminal (outcome 255 while none settled). A read-back selector is register acceptance only.
    Row("TRIAL_CONTROL_GROUP", "TRIAL_CONTROL_GROUP ", "summary", "which:u present:b 2500:u 2501:u"),
    Row("TRIAL_LOOP", "TRIAL_LOOP ", "summary", "requested:u written:b outcome:u ack:b uncertain:b abort:x"),
    # controlword (protocol 11): the line's word and its exact request, the one 6040 download's terminal (outcome
    # 255 while none settled), the completed cycles and the read after the word that reported 6041 bit 1 or 2 or
    # 606C nonzero and ended the route (marked: 1..cycles a cycle, cycles + 1 the final read, 0 none; alert repeats
    # it). Then each cycle raw, with the read's completion time and its own mark bits. Never judged as a transition.
    Row("TRIAL_CONTROLWORD", "TRIAL_CONTROLWORD ", "summary",
        "word:x tx:h written:b outcome:u ack:b uncertain:b abort:x cycles:u marked:u enabled:b moving:b alert:b"),
    Row("TRIAL_CONTROLWORD_CYCLE", "TRIAL_CONTROLWORD_CYCLE ", "summary",
        "which:u us:u blocks:x 2100:x 6041:x 6061:x 6064:i 606c:i enabled:b moving:b"),
    Row("END", "END trial ", "end", "terminals:u traffic:u tail:u tailLost:b lost:b node:u? trial:u?"),
    Row("RELEASED", "TRIAL record released", "response"),
    Row("RELEASE_REFUSED", "TRIAL release refused", "response"),
    Row("ADMITTED", "MOTION_READINESS admitted", "start"),
    Row("ADMITTED", "PERSISTENCE_READ admitted", "start"),
    Row("ADMITTED", "IDENTITY admitted", "start"),
    Row("ADMITTED", "HEARTBEAT experiment admitted", "start"),
    Row("ADMITTED", "PDO admitted", "start"),
    Row("ADMITTED", "NMT Pre-operational admitted", "start"),
    Row("REFUSED", "MOTION_READINESS refused", "refused"),
    Row("REFUSED", "PERSISTENCE_READ refused", "refused"),
    Row("REFUSED", "IDENTITY refused", "refused"),
    Row("REFUSED", "HEARTBEAT refused", "refused"),
    Row("REFUSED", "PDO refused", "refused"),
    Row("REFUSED", "NMT refused", "refused"),
    Row("REFUSED", "SOAK_REFUSED ", "refused", "reason:s"),
    Row("SOAK_STOPPING", "SOAK_STOPPING", "response"),
    Row("SOAK_STOP_REFUSED", "SOAK_STOP refused", "response"),
    Row("SOAK_BEGIN", "SOAK_BEGIN ", "soak",
        "n:u t:u trial:u dur:u interval:u summary:u monitors:b identity:b opDeadline:u queue:u resp:u "
        "stack:u heap:u heapMin:u stale:u? nodes:u? markerMs:u? reuse:s? lifetime:u? "
        "resp1Us:u? resp2Us:u? resp3Us:u? base:s", "t"),
    Row("SOAK_TR", "SOAK_TR ", "soak", "n:u t:u node:u sig:s from:x to:x first:b ne:u ce:u", "t",
        _soak_transition),
    Row("SOAK_ANOM", "SOAK_ANOM ", "soak", "n:u t:u id:u kind:s node:u dump:b a:x b:x", "t"),
    Row("SOAK_OP", "SOAK_OP ", "soak",
        "n:u t:u node:u op:u local:b step:u? object:o? outcome:u? reason:u? stages:x? abort:x? "
        "kind:u? cursor:u? read:u? detail:u? admission:s?", "t"),
    Row("SOAK_EMCY", "SOAK_EMCY ", "soak", "n:u t:u node:u dlc:u data:h disposition:u", "t", _soak_emcy),
    Row("SOAK_BOOT", "SOAK_BOOT ", "soak", "n:u t:u node:u dlc:u data:h disposition:u", "t", _soak_boot),
    Row("SOAK_NODE_STOP", "SOAK_NODE_STOP ", "soak", "n:u t:u node:u reason:s lastOp:u", "t", _soak_stop),
    Row("SOAK_T", "SOAK_T ", "soak",
        "n:u a:u i:u k:u p:u id:x ext:b rtr:b dlc:u data:h ok:b ex:b bounds:b dlo:u dhi:u ce:u st:u tr:u tf:u",
        "p"),
    Row("SOAK_TEND", "SOAK_TEND ", "soak", "n:u t:u a:u abandoned:b held:u unprinted:u", "t"),
    Row("SOAK_SUM", "SOAK_SUM ", "soak",
        "n:u t:u trial:u up:u rx:u tx:u txRej:u rxDrop:u rxLost:u unmatched:u qRej:u resFull:u timeouts:u "
        "cancelled:u busOff:u recov:u twaiErr:u twaiFlags:x twaiDrop:u", "t"),
    Row("SOAK_GAP", "SOAK_GAP ", "soak",
        "n:u t:u gapMax:u gapWin:u ownerGap:u qHw:u actHw:u retHw:u trHw:u trOver:u netDrop:u stack:u "
        "heap:u heapMin:u tec:u? rec:u? staleDiag:u? staleSubmit:u?", "t"),
    Row("SOAK_CON", "SOAK_CON ", "soak",
        "n:u t:u lines:u blocked:u conRej:u conHw:u evFull:u evLimit:u evHw:u anomalies:u dumps:u dumpSkip:u "
        "dumpAb:u trLost:u dumpUs:u defDump:u defBusy:u defTx:u defInh:u slips:u sdkDefer:u uartBytes:u? "
        "queued:u?", "t"),
    Row("SOAK_NODE", "SOAK_NODE ", "soak",
        "n:u t:u node:u ops:u opsOk:u opsFail:u refused:u steps:u stepsOk:u min:u mean:u max:u retireMax:u "
        "earlyReply:u hb:u hbGapMax:u stopped:b", "t"),
    Row("SOAK_HIST", "SOAK_HIST ", "soak", "n:u t:u node:u b:s", "t"),
    Row("SOAK_OUT", "SOAK_OUT ", "soak", "n:u t:u node:u sdo:s reason:s read:s", "t"),
    # Prompt 55: one node's route reuse policy, repair steps and presence observations per summary.
    # Images from 2026-12-05 split timeouts= into replyTimeouts= (the request reached the SDK) and
    # localEnds= (ended before it did); SoakChecker requires exactly one of the two forms.
    Row("SOAK_LINK", "SOAK_LINK ", "soak",
        "n:u t:u node:u reuse:s timeouts:u? replyTimeouts:u? localEnds:u? aborts:u markers:u explicit:u "
        "explicitOk:u reopened:u failed:u other:u reuseStopped:u waits:u noResponse:u bootUps:u responded:b "
        "lastResponse:u accepted:b", "t"),
    Row("SOAK_ABORT", "SOAK_ABORT ", "soak", "n:u t:u node:u a0:s a1:s a2:s a3:s other:u", "t"),
    # Prompt 55 bench item (c): the absent node 3's probes and the owner's presence observations of it,
    # after the fixture nodes' lines of a summary, only when the plan names it.
    Row("SOAK_ABSENT", "SOAK_ABSENT ", "soak",
        "n:u t:u node:u probes:u answered:u timeouts:u other:u refused:u explicit:u held:u unresolved:b "
        "noResponse:u responded:b heartbeat:b bootUps:u", "t"),
    Row("SOAK_END", "SOAK_END ", "soak", "n:u t:u trial:u reason:s up:u lines:u settled:b", "t"),
    Row("RAW", "RAW ", "header",
        "id:u node:u failure:u lost:b terminals:u traffic:u tail:u tailLost:b gap:u epoch:u?",
        signals=_RECORD_HEALTH, per_node=True),
    Row("EVIDENCE", "EVIDENCE ", "header",
        "id:u node:u outcome:u uncertain:b lost:b terminals:u traffic:u gap:u admission:s? step:u?",
        signals=(("health", "outcome"), ("health", "uncertain"), ("health", "lost")), per_node=True),
    # The TPDO1 configuration record of m and E. From the image with E (PONG pdo=2): the node, the
    # transition (1 map3-to-map2, 2 event timer), raw: the requested 1800:05 literal, and the core's
    # confirmed, first-effect and failed step numbers (step 1 the first write, 0 none).
    Row("PDO", "PDO failure", "header",
        "failure:u lost:b terminals:u traffic:u tail:u tailLost:b confirmed:b effects:b uncertain:b "
        "ackMask:x cfg:u migrated:b gap:u node:u? transition:u? raw:u? lastStep:u? effectStep:u? "
        "failedStep:u?",
        signals=_RECORD_HEALTH + (("health", "uncertain"), ("status", "confirmed"), ("status", "cfg"))),
    Row("RESULT", "RESULT ", "terminal", _RESULT, "completed", _result_signals),
    Row("TRAFFIC", "TRAFFIC ", "traffic", _FRAME, "p", _frame_signals),
    Row("TRAFFIC", "TRAFFIC ", "traffic", _FRAME_OLD, "p", _frame_signals),
    Row("TAIL", "TAIL ", "tail", _FRAME, "p", _frame_signals),
    Row("TAIL", "TAIL ", "tail", _FRAME_OLD, "p", _frame_signals),
    Row("END", "END raw terminals", "end", "terminals:u traffic:u tail:u tailLost:b lost:b"),
    Row("END", "END raw evidence retained", "end"),
    Row("END", "END evidence retained", "end"),
    Row("END", "END PDO", "end"),
    Row("END_NETWORK", "END network", "response"),
    Row("PONG", "PONG ", "response",
        "target:s base:s elf:s sdk:s running:b active:b silent:b pinsReady:b soak:b? t:u? routes:u? trial:b? "
        "motion:u? pdo:u? watch:b? capture:b? response1Us:u? response2Us:u? baud:u? controlled:s? records:s?", "t", _PONG + (("controller", "trial"), ("health", "motion"))),
    Row("STATS", "STATS ", "response",
        "running:b inhibited:b rx:u tx:u dropped:u errors:u flags:x stackFree:u t:u? txRej:u? rxLost:u? "
        "unmatched:u? traceOver:u? ownerGap:u? conRej:u? benchDiscard:u?", "t", _STATS),
    Row("CAN_READY", "CAN ready ", "response", "bitrate:u reuse:s? lifetime:u?",
        signals=(("controller", "bitrate"),)),
    # Prompt 55 (PONG pdo=8): `L`, the owner's cached link facts, and `U`, the unplug watch
    # (examples/s2_bench/LinkWatch.h). Observations only; the watch's one restart is its own event.
    # The interface state is a bus fact (guide rule C2); offlineSince is 0 while available.
    Row("LINK", "LINK interface ", "response",
        "lifetime:u noListener:b expiredPending:u txExpired:u markers:u reuseStopped:u recoveries:u inhibited:b t:u "
        "state:s? offlineSince:u? receiveLost:b?",
        "t", (("controller", "noListener"), ("controller", "txExpired"), ("controller", "markers"),
              ("controller", "state"))),
    # answered/errors/misses: the node's counts by evidence class (guide rule C3); notObserved: a
    # bus-level fault leaves the row at its last state.
    Row("LINK_NODE", "LINK node=", "response",
        "node:u reuse:s unresolved:b stopped:b pending:b accepted:b responded:b lastResponse:u heartbeat:b "
        "lastHeartbeat:u bootUps:u noResponse:u answered:u? errors:u? misses:u? notObserved:b?",
        signals=(("health", "reuse"), ("health", "unresolved"))),
    # The controller's error counters, read at t: bus evidence that names no node and locates no node
    # or cable segment (guide rule C5). prev, deltas: whether the earlier reading and its status exist.
    Row("LINK_BUS", "LINK bus ", "response",
        "read:b t:u known:b state:s tec:u rec:u busErrors:u arbLost:u prev:b prevT:u dBusErrors:u dArbLost:u "
        "deltas:b prevState:s dTec:i dRec:i", "t"),
    Row("LINK_BUS_UNREAD", "LINK bus ", "response", "read:b"),
    Row("LINK_COUNTERS", "LINK counters ", "response",
        "busOff:u recoveriesStarted:u recoveries:u recoveriesFailed:u rxOverflows:u abortsSent:u "
        "abortsReceived:u resyncs:u"),
    Row("LINK_NODE_UNCONFIGURED", "LINK node=", "response", "node:u configured:b"),
    Row("LINK_WATCH", "LINK_WATCH armed", "response", "seconds:u lifetime:u reuse1:s reuse2:s t:u", "t"),
    Row("LINK_EVENT", "LINK_EVENT ", "response", "t:u kind:s node:u value:x", "t"),
    Row("LINK_WATCH_END", "LINK_WATCH_END ", "response",
        "restarts:u expired:u recovery:i causes:x listenerEnd:b listenerUs:u resynced:s unmatchedAfter:u "
        "refusedAfter:u markers:u explicit:u explicitOk:u noListener:b dropped:u"),
    Row("REFUSED", "LINK_WATCH refused", "refused", "reason:s"),
    Row("MARKER_ADMITTED", "MARKER admitted", "response", "node:u object:o"),
    Row("MARKER", "MARKER node=", "response", "node:u object:o outcome:u possible:b reopened:b t:u", "t"),
    Row("REFUSED", "MARKER refused", "refused", "node:u reason:s"),
    Row("CAN_REFUSED", "CAN start refused", "response"),
    Row("NETWORK", "NETWORK node=", "response",
        "node:u epoch:u state:u qualified:b producerKnown:b ms:u pending:b observed:b expired:b "
        "exact:b bounds:b lo:u hi:u p:u dropped:u", "p", _NETWORK, True),
    Row("NETWORK_UNCONFIGURED", "NETWORK node=", "response", "node:u"),
    Row("EVENT", "EVENT ", "response",
        "id:x dlc:u data:h disposition:u decoded:b kind:u p:u exact:b bounds:b lo:u hi:u", "p",
        _event_signals),
    Row("NMT", "NMT request", "response",
        "request:u target:u cmd:u outcome:u possible:b txConfirmed:b completed:u admitted:u?", "completed",
        (("nmt", "cmd"), ("nmt", "outcome"), ("nmt", "txConfirmed"))),
    Row("RELEASED", "RELEASED record", "response"),
    Row("RELEASED", "PDO record released", "response"),
    Row("RELEASED", "NMT result released", "response"),
    Row("RELEASE_REFUSED", "RELEASE refused", "response"),
    Row("RELEASE_REFUSED", "PDO release refused", "response"),
    Row("RELEASE_REFUSED", "NMT release refused", "response"),
    Row("DUMP_UNAVAILABLE", "DUMP unavailable", "response"),
    # PDO stream sessions (examples/s2_bench/PdoCommand.h, PdoWatch.h, scripts/s2_pdo.py): N, P, R,
    # W and E lines and the watch's numbered lines. A watched frame is a copy, never a PDO sample.
    Row("ADMITTED", "NMT admitted", "start", "node:u cmd:u"),
    Row("ADMITTED", "PDO_READ admitted", "start", "node:u dir:s set:u"),
    Row("ADMITTED", "PDO_WRITE admitted", "start", "node:u set:u sub:u baseline:u value:u"),
    # E lines: the supported TPDO1 event-timer change; its record is the PDO header above.
    Row("ADMITTED", "PDO_CONFIG admitted", "start", "node:u raw:u"),
    Row("REFUSED", "PDO_READ refused", "refused"),
    Row("REFUSED", "PDO_WRITE refused", "refused"),
    Row("REFUSED", "PDO_CONFIG refused", "refused"),
    Row("REFUSED", "PDO_LINE refused", "refused", "reason:s"),
    Row("PDOW_ADMITTED", "PDOW admitted", "response", "seconds:u"),
    Row("REFUSED", "PDOW refused", "refused", "reason:s"),
    Row("PDOW_STOPPING", "PDOW_STOPPING", "response"),
    Row("PDOW_STOP_REFUSED", "PDOW_STOP refused", "response"),
    Row("PDOW_BEGIN", "PDOW_BEGIN ", "watch", "n:u t:u seconds:u ring:u ids:u compact:b? origin:u?", "t"),
    Row("PDOW_F", "PDOW_F ", "watch",
        "n:u t:u id:x ext:b rtr:b dlc:u data:s timed:b exact:b lo:u hi:u gap:u", "t"),
    Row("PDOW_SUM", "PDOW_SUM ", "watch",
        "n:u t:u frames:u printed:u unprinted:u tapDropped:u untimed:u sdo:u idOverflow:u ids:u", "t"),
    Row("PDOW_ID", "PDOW_ID ", "watch",
        "n:u t:u id:x ext:b count:u first:u last:u minGap:u maxGap:u meanGap:u sdGap:u changes:u dlc:u "
        "data:s", "t"),
    Row("PDOW_END", "PDOW_END ", "watch",
        "n:u t:u reason:s frames:u printed:u unprinted:u tapDropped:u untimed:u sdo:u idOverflow:u", "t"),
    # The bounded silent capture (examples/s2_bench/SilentCapture.h, the C line, PONG pdo=3). Its
    # record is printed after the end, one line per turn, and held until r. A CAP_F line is a receive
    # copy; the record shows what the software did, never that the bus saw no ACK or TX.
    Row("ADMITTED", "CAP admitted", "start", "cap:u seconds:u frames:u gpio:u silentHigh:b"),
    Row("REFUSED", "CAP refused", "refused", "reason:s"),
    Row("CAP_STOPPING", "CAP_STOPPING", "response"),
    Row("CAP_STOP_REFUSED", "CAP_STOP refused", "response"),
    Row("RELEASED", "CAP record released", "response"),
    Row("RELEASE_REFUSED", "CAP release refused", "response"),
    Row("CAP_REC", "CAP_REC ", "capture",
        "cap:u reason:s seconds:u capacity:u stored:u overflow:u tapDropped:u pre:u post:u untimed:u "
        "txRefused:u lost:b"),
    Row("CAP_TIME", "CAP_TIME ", "capture", "cap:u begin:u end:u nominal:u gap:u clock:s", "end"),
    Row("CAP_LEVEL", "CAP_LEVEL ", "capture",
        "cap:u gpio:u silentHigh:b begin:b exit:u reopened:b at:u latched:b"),
    Row("CAP_CTRL", "CAP_CTRL ", "capture",
        "cap:u which:u t:u epoch:u counters:b tec:u rec:u inhibited:b adapterInhibited:b twaiDropped:u "
        "twaiErrors:u twaiFlags:x", "t"),
    Row("CAP_OWNER", "CAP_OWNER ", "capture",
        "cap:u which:u rx:u dropped:u lost:u unmatched:u tx:u txRej:u busOff:u refused:u"),
    Row("CAP_IMAGE", "CAP_IMAGE ", "capture", "cap:u base:s elf:s"),
    Row("CAP_F", "CAP_F ", "capture",
        "cap:u i:u id:x ext:b rtr:b dlc:u data:s bounds:b exact:b lo:u hi:u epoch:u pre:b post:b"),
    Row("CAP_END", "END capture", "capture", "cap:u stored:u overflow:u lost:b"),
    # The D, K and H records (PONG pdo=4; examples/s2_bench/DiscoveryBench.h, CommunicationBench.h).
    # Each is held until r and printed after its terminal; its RESULT, TRAFFIC and TAIL lines use the
    # rows above. Typed values are raw observations: no model, route, map, unit or active setting.
    # D: the library's DiscoveryScan over both configured nodes, then host selection (sends nothing).
    Row("ADMITTED", "DISC admitted", "start", "mode:u seconds:u select:u expect:b"),
    Row("REFUSED", "DISC refused", "refused", "reason:s"),
    Row("DISC", "DISC id=", "header",
        "id:u mode:u seconds:u targets:u attempted:u completed:u admitted:u terminals:u occupied:u free:u "
        "unresolved:u drops:u cancelled:b deadline:b changed:b failed:b lost:b gap:u",
        signals=(("health", "failed"), ("health", "unresolved"))),
    # outcome: DiscoveryOutcome (1 PRESENCE, 2 GENERIC_IDENTITY, 3 NO_RESPONSE, 6 CONTRADICTORY_IDENTITY);
    # confidence: DiscoveryConfidence (1 responder only, 2 raw identity, 3 caller expectation matched).
    Row("DISC_T", "DISC_T ", "summary",
        "node:u slot:u outcome:u confidence:u read:u state:u fields:u uncertain:b hb:b hbp:u boot:b bootp:u "
        "pdo:b pdop:u dup:b unresolved:b current:b completed:u admission:s? step:u?",
        signals=(("health", "outcome"), ("health", "confidence")), per_node=True),
    Row("DISC_PROBE", "DISC_PROBE ", "summary", "node:u type:x"),
    Row("DISC_ID", "DISC_ID ", "summary",
        "node:u type:x hw:x hww:u sw:x sww:u entries:u vendor:x product:x revision:x model:x firmware:x"),
    Row("DISC_SELECT", "DISC_SELECT ", "summary", "node:u attempted:b selected:b current:b tx0:u tx1:u"),
    Row("END", "END discovery", "end", "terminals:u targets:u"),
    Row("RELEASED", "DISC record released", "response"),
    Row("RELEASE_REFUSED", "DISC release refused", "response"),
    # K: the eighteen typed communication read groups of one node, 95 uploads.
    Row("ADMITTED", "COMM admitted", "start", "node:u groups:u uploads:u"),
    Row("REFUSED", "COMM refused", "refused", "reason:s"),
    Row("COMM", "COMM id=", "header",
        "id:u node:u failure:u groups:u published:u group:u outcome:u uncertain:b status:u detail:i "
        "terminals:u grants:u admission:u gap:u",
        signals=(("health", "failure"), ("health", "uncertain")), per_node=True),
    Row("COMM_NETWORK", "COMM_NETWORK ", "summary",
        "node:u sync:x emcy:x producer:u sdo:u cs:x sc:x lo:u hi:u skew:u",
        signals=(("status", "producer"),), per_node=True),
    Row("COMM_NODE", "COMM_NODE ", "summary", "node:u raw:u lo:u hi:u skew:u"),
    Row("COMM_PDO", "COMM_PDO ", "summary",
        "node:u dir:s pdo:u entries:u cob:x type:u inhibit:u compat:u event:u lo:u hi:u skew:u"),
    Row("COMM_MAP", "COMM_MAP ", "summary",
        "node:u dir:s pdo:u count:u w1:x w2:x w3:x w4:x lo:u hi:u skew:u"),
    Row("END", "END comm", "end", "terminals:u groups:u"),
    Row("RELEASED", "COMM record released", "response"),
    Row("RELEASE_REFUSED", "COMM release refused", "response"),
    # H: the reviewed 1017:00 raw 0 to raw 1000 commissioning. state: CommunicationState (4 SUCCEEDED,
    # 5 FAILED); write and outcome: ReadOutcome; restart and persistence stay 0, unknown.
    Row("ADMITTED", "HB admitted", "start", "node:u raw:u"),
    Row("REFUSED", "HB refused", "refused", "reason:s"),
    Row("HB", "HB id=", "header",
        "id:u node:u failure:u lost:b state:u outcome:u write:u ack:b effects:b uncertain:b known:b "
        "readback:u matched:b published:b raw:u terminals:u gap:u",
        signals=(("health", "failure"), ("health", "uncertain"), ("status", "readback")), per_node=True),
    # The NMT observation given to the profile (nmtState NmtState when nmt=1), the epoch migration, the
    # review scope (1 ISOLATED_EXPERIMENT) and the last refused profile call (Err code, ReadError detail).
    Row("HB_PREP", "HB_PREP ", "summary",
        "node:u nmt:b nmtState:u prepared:b migrated:b cfg:u scope:u restart:u persistence:u status:u "
        "detail:i"),
    Row("END", "END heartbeat", "end", "terminals:u traffic:u tail:u tailLost:b lost:b"),
    Row("RELEASED", "HB record released", "response"),
    Row("RELEASE_REFUSED", "HB release refused", "response"),
    # M (pdo=4): internal heap totals, each region as start:size:free:largest-free-block in the SDK's
    # allocation order, the boot reservation mask (bits: route, session 1, session 2, arena; images before
    # 2026-12-05 had a fifth, RouteWork), the shared arena's occupant (0 none, 1 raw, 2 PDO, 3 D, 4 K,
    # 5 H, 6 typed acquisition, 7 route, 8 soak since 2026-12-07) and work, the RouteWork bytes held at that moment (0 none; images before its release on
    # 2026-12-05 omit it). A heap reading, not a budget.
    Row("HEAP", "HEAP ", "response",
        "free:u largest:u minimum:u regions:u r0:s? r1:s? r2:s? r3:s? reserved:x arena:u arenaBytes:u work:u?",
        signals=(("health", "free"), ("health", "largest"))),
    # x (backlog S15): the idle route sessions closed, or a refusal with nothing changed (reason record,
    # state, busy, configuration, owner or none). Nothing is sent either way. kept1/kept2 are BenchRoute
    # SessionKept bits, the facts that still refuse later work: 1 move fence, 2 clear block, 4 fault
    # block, 8 velocity needs a stop, 16 home needs a stop, 32 motion written. Bit 64, a 6060 write
    # admitted, was retired with prompt 57's typed mode select; older records may still show it.
    Row("SESSIONS_CLOSED", "SESSIONS closed", "response", "node1:b node2:b kept1:x kept2:x motion:u"),
    Row("SESSIONS_REFUSED", "SESSIONS refused", "response", "reason:s node1:b node2:b"),
    # 2026-12-10, `u`: freed, none or the reason each table node's console axis stayed, then closed or
    # kept:REASON for the console's own blocks (BenchConsole::close; absent on images before the close), then
    # the heap after both.
    Row("DISARM_FREED", "DISARM freed", "response", "node1:s? node2:s? console:s? free:u largest:u routeWork:u"),
    Row("DISARM_KEPT", "DISARM kept", "response", "node1:s? node2:s? console:s? free:u largest:u routeWork:u"),
    Row("DISARM_REFUSED", "DISARM refused", "response", "reason:s"),
    # f (prompt 63 item 6, examples/s2_bench/MixedFrames.h): five reviewed non-CANopen frames, each sent
    # once through one shared raw domain on the CANopen fixture. at is before or after the run: owner
    # counters, the controller's error counters (read=0: not read) and each node's cached facts. A frame
    # line is its admission (skipped: never attempted) and the owner's raw result; transmitted is a local
    # TX report, not a receiver's acknowledgement or any drive action. A window line counts what arrived
    # from the previous window's end (the run's start for frame 0) until 200 ms after that frame's
    # terminal; an rx line lists one of those frames, why being sdo1, sdo2, emcy1, emcy2, boot1, boot2 or
    # plan. verdict is observed or incomplete, never a qualification; quiet: no SDO reply, EMCY, boot-up
    # or plan frame in any window.
    Row("MIXED_BEGIN", "MIXED begin ", "response",
        "frames:u plan:s ranges:u review:x reviewed:u windowUs:u deadlineUs:u t:u", "t"),
    Row("MIXED_COUNTERS", "MIXED counters ", "response",
        "at:s t:u rx:u tx:u txRej:u dropped:u rxLost:u unmatched:u busOff:u txExpired:u reuseStopped:u "
        "abortsReceived:u resyncs:u", "t"),
    Row("MIXED_BUS", "MIXED bus ", "response",
        "at:s read:b t:u known:b state:s tec:u rec:u busErrors:u arbLost:u", "t"),
    Row("MIXED_BUS_UNREAD", "MIXED bus ", "response", "at:s read:b"),
    Row("MIXED_NODE", "MIXED node=", "response",
        "node:u at:s configured:b nmt:u nmtSeen:b heartbeat:b lastHeartbeat:u bootUps:u emcy:u sessions:u "
        "unresolved:b stopped:b"),
    Row("MIXED_NODE_UNCONFIGURED", "MIXED node=", "response", "node:u at:s configured:b"),
    Row("MIXED_FRAME", "MIXED frame=", "response",
        "frame:u id:x ext:b dlc:u data:h admission:s admitted:u outcome:s terminal:u handed:b enqueued:b "
        "handoff:u retired:b retiredAt:u unsent:b report:b transmitted:b earliest:u latest:u sdk:s serial:u "
        "released:b"),
    Row("MIXED_FRAME_UNSENT", "MIXED frame=", "response", "frame:u id:x ext:b dlc:u data:h admission:s"),
    Row("MIXED_WINDOW", "MIXED window ", "response",
        "frame:u from:u end:u sdo1:u sdo2:u emcy1:u emcy2:u boot:u heartbeats:u raw:u other:u"),
    Row("MIXED_RX", "MIXED rx ", "response",
        "frame:u why:s id:x ext:b rtr:b dlc:u data:h? exact:b t:u bounds:b lo:u hi:u epoch:u"),
    Row("MIXED_END", "MIXED end ", "response",
        "verdict:s frames:u sent:u transmitted:u released:u deactivated:b replies:u emcy:u bootUps:u raw:u "
        "seen:u seenLost:u ringDropped:u controller:u stale:u otherTx:u quiet:b t:u", "t"),
    Row("MIXED_RELEASED", "MIXED released ", "response", "t:u", "t"),
    Row("REFUSED", "MIXED refused ", "refused", "reason:s id:x?"),
    Row("REFUSED", "MIXED_ACTIVE refused", "refused"),
    # n while a discovery scan runs: its passive evidence is the history the listing would drain.
    Row("REFUSED", "NETWORK refused", "refused", "reason:s"),
    Row("UNKNOWN_COMMAND", "UNKNOWN command", "response"),
    Row("FORMAT_ERROR", "OUTPUT_FORMAT_ERROR", "error"),
    Row("BOOT_READY", "S2_BENCH ready", "boot", signals=_boot_signals),
    Row("BOOT_ROM", "ESP-ROM:", "boot", signals=_boot_signals),
    Row("BOOT_ROM", "rst:0x", "boot", signals=_boot_signals),
    Row("BOOT_ROM", "Build:", "boot"),
    Row("BOOT_ROM", "Saved PC:", "boot"),
    Row("BOOT_ROM", "SPIWP:", "boot"),
    Row("BOOT_ROM", "mode:", "boot"),
    Row("BOOT_ROM", "load:0x", "boot"),
    Row("BOOT_ROM", "entry 0x", "boot"),
)


class Expect(NamedTuple):
    """What one s2_bench.py command may legitimately produce."""
    family: str = ""  # Header kind of an SDO record, if the command creates one.
    start: str = ""  # Required admission line prefix.
    node: int = 0
    inventory: str = ""
    responses: tuple = ()  # Allowed response kinds; any of them satisfies the request.


_RELEASES = ("RELEASED", "RELEASE_REFUSED")
EXPECTED = {
    "ping": Expect(responses=("PONG",)),
    "start": Expect(responses=("CAN_READY", "CAN_REFUSED")),
    "stats": Expect(responses=("STATS",)),
    "release": Expect(responses=_RELEASES),
    "network": Expect(responses=("NETWORK", "NETWORK_UNCONFIGURED", "EVENT", "END_NETWORK")),
    "dump": Expect(family="any", responses=("DUMP_UNAVAILABLE",)),
    "identity1": Expect("EVIDENCE", "IDENTITY admitted", 1, "identity"),
    "identity2": Expect("EVIDENCE", "IDENTITY admitted", 2, "identity"),
    "raw1": Expect("RAW", "IDENTITY admitted", 1, "identity_network"),
    "raw2": Expect("RAW", "IDENTITY admitted", 2, "identity_network"),
    "motion-readiness1": Expect("RAW", "MOTION_READINESS admitted", 1, "motion_readiness"),
    "motion-readiness2": Expect("RAW", "MOTION_READINESS admitted", 2, "motion_readiness"),
    "persistence-read1": Expect("RAW", "PERSISTENCE_READ admitted", 1, "persistence_read"),
    "persistence-read2": Expect("RAW", "PERSISTENCE_READ admitted", 2, "persistence_read"),
    "heartbeat1": Expect("RAW", "HEARTBEAT experiment admitted", 1, "heartbeat"),
    "heartbeat2": Expect("RAW", "HEARTBEAT experiment admitted", 2, "heartbeat"),
    "tpdo1": Expect("PDO", "PDO admitted", 1),
    "soak-stop": Expect(responses=("SOAK_STOPPING", "SOAK_STOP_REFUSED")),
    "preop1": Expect("", "NMT Pre-operational admitted", 1, responses=("NMT",)),
    "preop2": Expect("", "NMT Pre-operational admitted", 2, responses=("NMT",)),
    "trial-abort": Expect(responses=("TRIAL_ABORTING", "TRIAL_ABORT_REFUSED")),
    "close-sessions": Expect(responses=("SESSIONS_CLOSED", "SESSIONS_REFUSED")),
    "disarm": Expect(responses=("DISARM_FREED", "DISARM_KEPT", "DISARM_REFUSED")),
    # Prompt 55 (PONG pdo=8): the link lines and one explicit marker on node 1 or 2.
    "link": Expect(responses=("LINK", "LINK_NODE", "LINK_NODE_UNCONFIGURED", "LINK_BUS", "LINK_BUS_UNREAD",
                              "LINK_COUNTERS")),
    "marker1": Expect(responses=("MARKER_ADMITTED", "MARKER", "REFUSED")),
    "marker2": Expect(responses=("MARKER_ADMITTED", "MARKER", "REFUSED")),
    # Prompt 63 item 6: the mixed-frame run's lines; a refusal is its only other answer.
    "mixed-frames": Expect(responses=("MIXED_BEGIN", "MIXED_COUNTERS", "MIXED_BUS", "MIXED_BUS_UNREAD",
                                      "MIXED_NODE", "MIXED_NODE_UNCONFIGURED", "MIXED_FRAME",
                                      "MIXED_FRAME_UNSENT", "MIXED_WINDOW", "MIXED_RX", "MIXED_END",
                                      "MIXED_RELEASED")),
}
# Trial route commands: s2_bench.py sends a ping, then one T line; the node comes from request.json.
# Ctrl-C during the route sends one local abort, so its response may appear too.
_TRIAL_RESPONSES = ("PONG", "TRIAL_ABORTING", "TRIAL_ABORT_REFUSED")
TRIAL_ROUTES = {"readiness-actions": "actions", "readiness-io": "io", "readiness-tuning": "tuning",
                "mode1": "mode1", "enable": "enable", "stop": "stop", "position": "position",
                "rearm": "rearm", "move": "move", "readiness-history": "history",
                "released-quick": "released-quick", "word67": "word67", "relative": "relative",
                "settings-2202": "settings-2202", "io-di3": "io-di3", "counter-zero": "counter-zero",
                "clear-alarm": "clear-alarm", "mode3": "mode3", "velocity": "velocity", "home": "home",
                "velocity-target": "velocity-target", "subdivision": "subdivision", "controlword": "controlword",
                "loop": "loop", "mode-probe": "mode-probe", "position-change": "position-change",
                "velocity-change": "velocity-change", "velocity-nmt": "velocity-nmt", "motor-release": "release",
                "save": "save", "restore": "restore",
                "backup-compare": "backup-compare", "limits-snapshot": "limits-snapshot",
                "input-trial": "input-trial", "acknowledge-standstill": "acknowledge-standstill"}
# restore (Tf, fix round f2) prints the backup's typed values while it holds before the 2300 download.
_BACKUP_VALUES = ("TRIAL_BACKUP_VALUES", "BACKUP_FIELD")
for _command, _route in TRIAL_ROUTES.items():
    EXPECTED[_command] = Expect("TRIAL", "TRIAL admitted", 0, "trial_" + _route,
                                _TRIAL_RESPONSES + (_BACKUP_VALUES if _command == "restore" else ()))

# Fixed firmware inventories: (index, subindex, EDS width in bytes). Tests compare
# them with examples/s2_bench/RawEvidence.cpp and the retained EDS. A disagreement
# between a width here and actual bytes is an observation, never a correction.
_IDENTITY = ((0x1000, 0, 4), (0x1009, 0, 2), (0x100A, 0, 2), (0x1018, 0, 1), (0x1018, 1, 4),
             (0x1018, 2, 4), (0x1018, 3, 4), (0x2000, 0, 2), (0x2001, 0, 2))
_NETWORK_FIELDS = _IDENTITY + (
    (0x1800, 1, 4), (0x1800, 2, 1), (0x1800, 3, 2), (0x1800, 5, 2), (0x1A00, 0, 1), (0x1A00, 1, 4),
    (0x1A00, 2, 4), (0x1A00, 3, 4), (0x1A00, 4, 4), (0x6041, 0, 2), (0x6061, 0, 1), (0x1017, 0, 2),
    (0x2100, 0, 2), (0x603F, 0, 2), (0x6064, 0, 4), (0x2201, 0, 2), (0x606C, 0, 4))
_MOTION = (
    (0x1001, 0, 1), (0x603F, 0, 2), (0x6041, 0, 2), (0x6061, 0, 1), (0x2100, 0, 2), (0x2101, 0, 2),
    (0x6064, 0, 4), (0x606C, 0, 4), (0x607A, 0, 4), (0x6081, 0, 4), (0x6083, 0, 4), (0x6084, 0, 4),
    (0x605D, 0, 2), (0x60FF, 0, 4), (0x2200, 0, 2), (0x2201, 0, 2), (0x2202, 0, 2), (0x607D, 1, 4),
    (0x607D, 2, 4), (0x2500, 0, 2), (0x2501, 0, 2), (0x2400, 1, 2), (0x2400, 2, 2), (0x2400, 3, 2),
    (0x2400, 4, 2), (0x2400, 5, 2), (0x2400, 6, 2), (0x2400, 7, 2), (0x2400, 8, 2), (0x60FD, 0, 4))
# Fixed trial read routes, from examples/s2_bench/BenchRoute.cpp and the typed read plans.
_IMAGE = ((0x2100, 0, 2), (0x2101, 0, 2), (0x2102, 0, 2), (0x6041, 0, 2), (0x6061, 0, 1), (0x6064, 0, 4),
          (0x606C, 0, 4))
_FULL = ((0x1001, 0, 1), (0x603F, 0, 2)) + _IMAGE
_TRIAL_ACTIONS = _FULL + ((0x6081, 0, 4), (0x6083, 0, 4), (0x6084, 0, 4), (0x1017, 0, 2), (0x607A, 0, 4),
                          (0x60FF, 0, 4)) + _IMAGE
_TRIAL_IO = (_IMAGE + tuple((0x2400, sub, 2) for sub in range(9)) +
             tuple((0x2400, sub, 2) for sub in range(0x0C, 0x10)) +
             tuple((index, 0, 2) for index in range(0x2401, 0x2408)) +
             ((0x60FE, 0, 1), (0x60FE, 1, 4), (0x60FE, 2, 4)) + _IMAGE)
_TRIAL_TUNING = _IMAGE + tuple((index, 0, 2) for index in range(0x2502, 0x2521)) + _IMAGE
_TRIAL_LIMITS_SNAPSHOT = (
    (_IDENTITY[0], (0x1009, 0, 1), (0x100A, 0, 1)) + _IDENTITY[3:] +
    tuple((0x2400, sub, 2) for sub in range(9)) + _FULL + ((0x60FD, 0, 4),) +
    ((0x607C, 0, 4), (0x6098, 0, 1), (0x6099, 0, 2), (0x6099, 1, 4), (0x6099, 2, 4), (0x609A, 0, 4),
     (0x2202, 0, 2), (0x607D, 0, 2), (0x607D, 1, 4), (0x607D, 2, 4)))
_INPUT_IDENTITY = _TRIAL_LIMITS_SNAPSHOT[:9]
_INPUT_CONFIG = tuple((0x2400, sub, 2) for sub in range(9))
_INPUT_STATE = _FULL + ((0x60FD, 0, 4),)
_INPUT_WRITES = (28, 87)
_ERRORS = ((0x1001, 0, 1), (0x603F, 0, 2))
_HISTORY_ENTRIES = tuple((0x1003, subindex, 4) for subindex in range(1, 5))
# velocity-target: two full reads, the 60FF download and, only after its acknowledgement, its upload and one
# more full read. 60FF is four bytes under both of its claims (EDS I32, EN86/ZH86 p13 U32).
_TRIAL_VELOCITY_TARGET = _FULL + _FULL + ((0x60FF, 0, 4), (0x60FF, 0, 4)) + _FULL
# controlword (protocol 11): the full read, the one 6040 download, at most ten image cycles, one more full read.
CONTROLWORD_CYCLES = 10


def _trial_history(results):
    """The history route's plan: the full read, 1003:00, only the entries its own count names, then
    1001 and 603F again. The count is the record's own successful 1003:00 terminal at that step; one
    the record never read, or above four (the typed read fails then), names no entry."""
    count = 0
    if len(results) > len(_FULL):
        values = results[len(_FULL)].values
        if tuple(values["object"]) == (0x1003, 0) and values["outcome"] == 0 and values["size"] == 1:
            count = bytes.fromhex(values["data"])[0]
    rows = _FULL + ((0x1003, 0, 1),) + (_HISTORY_ENTRIES[:count] if count <= 4 else ()) + _ERRORS
    return rows, (len(rows),)


def _trial_controlword(results):
    """The controlword route's plan: the full read, the 6040 download, then as many image cycles as the record's
    own terminals begin (a 2100 upload where the next cycle would start, at most ten), then the full read. A
    successful record holds at least one cycle and the final read; a marked or failed one may end sooner."""
    cycles = 0
    start = len(_FULL) + 1
    while cycles < CONTROLWORD_CYCLES and len(results) > start + len(_IMAGE) * cycles and             tuple(results[start + len(_IMAGE) * cycles].values["object"]) == (0x2100, 0):
        cycles += 1
    rows = _FULL + ((0x6040, 0, 2),) + _IMAGE * cycles + _FULL
    return rows, ((len(rows),) if cycles else ())


# name: (rows, plan sizes a successful record may have), or a function of the record's terminals
# returning them, for a plan whose length its own replies decide.
INVENTORIES = {
    "identity": (_IDENTITY, (9,)),
    "identity_network": (_NETWORK_FIELDS, (18, 20, 26)),
    "motion_readiness": (_MOTION, (30,)),
    "persistence_read": (((0x2300, 0, 2),), (1,)),
    "heartbeat": (((0x1017, 0, 2),) * 3, (3,)),
    "trial_actions": (_TRIAL_ACTIONS, (22,)),
    "trial_io": (_TRIAL_IO, (37,)),
    "trial_tuning": (_TRIAL_TUNING, (45,)),
    "trial_limits-snapshot": (_TRIAL_LIMITS_SNAPSHOT, (38,)),
    "trial_history": _trial_history,
    "trial_velocity-target": (_TRIAL_VELOCITY_TARGET, (29,)),
    # acknowledge-standstill: two full reads; the acknowledgment itself sends nothing.
    "trial_acknowledge-standstill": (_FULL + _FULL, (18,)),
    "trial_controlword": _trial_controlword,
}


# ---------------------------------------------------------------- line parsing
def _uint(text):
    if not text.isdigit():
        raise ValueError(text)
    return int(text)


def _hex(text):
    return int(text, 16)


def _flag(text):
    if text not in ("0", "1"):
        raise ValueError(text)
    return int(text)


def _int(text):
    if not (text[1:] if text.startswith("-") else text).isdigit():
        raise ValueError(text)
    return int(text)


def _bytes(text):
    bytes.fromhex(text)
    if len(text) % 2 or not text:
        raise ValueError(text)
    return text.lower()


def _object(text):
    index, subindex = text.split(":")
    if len(index) != 4 or len(subindex) != 2:
        raise ValueError(text)
    return [int(index, 16), int(subindex, 16)]


TYPES = {"u": _uint, "x": _hex, "b": _flag, "h": _bytes, "o": _object, "s": str, "i": _int}


@lru_cache(maxsize=None)
def _compile(spec):
    """Return {wire name: (canonical name, converter, required)}."""
    out = {}
    for token in spec.split():
        optional = token.endswith("?")
        name, _, kind = token.rstrip("?").partition(":")
        kind, _, canonical = kind.partition(">")
        out[name] = (canonical or name, TYPES[kind], not optional)
    return out



@dataclass
class Record:
    """One preserved line. status is parsed, malformed or unknown; raw always survives."""
    number: int
    raw: str
    kind: str = "UNKNOWN"
    role: str = ""
    status: str = "unknown"
    reason: str = ""
    row: object = None
    values: dict = field(default_factory=dict)
    extra: dict = field(default_factory=dict)


def _fit(row, text):
    """Fit one row, returning (values, extra, reason). A fixed row ignores its free text."""
    if not row.fields:
        return {}, {}, ""
    specification = _compile(row.fields)
    # Prose after the first ';' is not a field ("...lost=0; r=release").
    words = text.partition(";")[0].split()
    pairs = {}
    for word in words:
        key, separator, value = word.partition("=")
        if not separator:
            continue
        if key in pairs:
            return None, None, "duplicate field " + key
        pairs[key] = value
    values, extra = {}, {}
    for key, value in pairs.items():
        if key not in specification:
            extra[key] = value
            continue
        canonical, convert, _ = specification[key]
        try:
            values[canonical] = convert(value)
        except ValueError:
            return None, None, "bad value %s=%s" % (key, value)
    missing = [key for key, (_, _, required) in specification.items() if required and key not in pairs]
    if missing:
        return None, None, "missing " + ",".join(missing)
    if row.kind in READ_PROGRESS:
        # A nonlocal SOAK_OP already has an SDO step, independent of read admission.
        local_step = values.get("local", True) and "step" in values
        if ("admission" in values) != local_step:
            return None, None, "incomplete or misplaced read refusal"
        if local_step:
            if values["admission"] not in ("INVALID", "INHIBITED", "NO_LISTENER", "IDS_EXHAUSTED"):
                return None, None, "unexpected read admission"
            count, outcome = READ_PROGRESS[row.kind]
            if (count not in values or values["step"] != values[count] + 1 or
                    values.get(outcome) != READ_OUTCOMES.index("INVALIDATED")):
                return None, None, "read refusal disagrees with previous fields or outcome"
    return values, extra, ""


def parse_line(number, text, compact_origin=None):
    """Classify bench text or shared-console JSONL without dropping raw text."""
    record = Record(number, text)
    if text.startswith("PC "):
        # A compact frame is independently reconstructible from its BEGIN origin,
        # never from the previous frame. Keep corrupt/missing-origin rows visible.
        from sync_watch import decode_compact
        record.kind, record.role = "PDOW_F", "watch"
        try:
            record.values = decode_compact(text, compact_origin)
            record.status = "parsed"
        except (ValueError, UnicodeError) as exc:
            record.status, record.reason = "malformed", str(exc)
        return record
    if text.lstrip().startswith("{"):
        # The common envelope is validated here, not command completion or device
        # evidence. A console terminal is never a bench SDO terminal/typed success.
        values, problems = record_problems((text + "\n").encode("utf-8"))
        record.kind, record.role = "CONSOLE", "console"
        record.status = "malformed" if problems else "parsed"
        record.reason = "; ".join(problems)
        record.values = values or {}
        return record
    if "�" in text or any(ord(c) < 32 and c != "\t" for c in text):
        record.status, record.reason = "malformed", "undecodable or control byte"
        record.kind = "CORRUPT"
        return record
    reason = ""
    matched = None
    for row in GRAMMAR:
        if not text.startswith(row.head):
            continue
        matched = row
        values, extra, reason = _fit(row, text)
        if values is None:
            continue
        if row.role in ("soak", "watch") and values.get("n", 0) > 0xffffffff:
            reason = "sequence exceeds uint32"
            continue
        record.kind, record.role, record.row = row.kind, row.role, row
        record.status, record.values, record.extra = "parsed", values, extra
        return record
    if matched:
        record.kind, record.role = matched.kind, matched.role
        record.status, record.reason = "malformed", reason
    return record


def _boot_after_reset_noise(number, text):
    """A capture's first line may carry a stray byte or two that the S2's UART emits at reset
    (2026-11-03: one 0xB8 before the boot banner after a reflash). Only then, and only when the
    rest parses as a boot line, is it accepted; the raw line is kept and the noise noted."""
    rest = text.lstrip("�")
    if not 1 <= len(text) - len(rest) <= 2 or not rest.startswith(("S2_BENCH ready", "rst:0x")):
        return None
    record = parse_line(number, rest)
    if record.status != "parsed" or record.role != "boot":
        return None
    record.raw = text
    record.reason = "%d undecodable byte(s) of reset noise before the boot line" % (len(text) - len(rest))
    return record


def parse_bytes(data):
    """Split on LF; only bench text tolerates CRLF. Return records and any partial tail."""
    lines = data.split(b"\n")
    tail = lines.pop()
    unterminated = tail.decode("utf-8", errors="replace") if tail else None
    return list(iter_capture_records(lines, unterminated)), unterminated


def iter_capture_records(lines, unterminated=None):
    """Yield records from complete LF-split byte lines and optional partial text."""
    compact_origin = None
    number = 0
    for number, line in enumerate(lines, 1):
        # Do not normalize away a shared-console framing violation before checking it.
        body = line if line.lstrip().startswith(b"{") else line.rstrip(b"\r")
        text = body.decode("utf-8", errors="replace")
        if text:
            record = parse_line(number, text, compact_origin)
            if number == 1 and record.status == "malformed":
                record = _boot_after_reset_noise(number, text) or record
            if record.kind == "PDOW_BEGIN":
                compact_origin = None
                if record.status == "parsed" and record.values.get("compact") == 1:
                    compact_origin = record.values.get("origin")
                    if compact_origin is None:
                        record.status, record.reason = "malformed", "compact watch lacks origin"
            elif record.kind == "PDOW_END" or record.role == "boot":
                compact_origin = None
            yield record
    if unterminated is not None:
        # A partial line can look complete; keep it visible and never believe it.
        record = parse_line(number + 1, unterminated)
        record.status, record.reason = "malformed", "no line terminator"
        yield record


# ---------------------------------------------------------------- SDO correlation
def sdo_mux(payload):
    return [payload[1] | payload[2] << 8, payload[3]]


def sdo_reply(payload):
    """Return (form, indicated width). Width is None when the reply does not state one."""
    command = payload[0]
    if command == 0x80:
        return "abort", None
    if command == 0x60:
        return "download_ack", 0
    if command & 0xE0 == 0x40:
        if command & 2 and command & 1:
            return "upload", 4 - (command >> 2 & 3)
        if command & 2:
            return "upload_unsized", 4
        return "upload_segmented", None
    return "other", None


# ReadOutcome order, which an EVIDENCE header reports. SDO terminals use OUTCOMES.
READ_OUTCOMES = ("NONE", "SUCCESS", "REPLY_ERROR", "PROTOCOL_REJECTED", "TRANSPORT_ERROR", "CANCELLED",
                 "DEADLINE", "INVALIDATED", "SERVICE_TIMEOUT")
READ_PROGRESS = {"EVIDENCE": ("terminals", "outcome"), "DISC_T": ("fields", "read"), "SOAK_OP": ("cursor", "read")}

# Incomplete: output is missing or damaged. Positional: wire correlation that a lost
# line also shifts, so it cannot accuse the record once output is known damaged.
# Everything else (identity, duplicates, contradictions) is always inconsistent.
INCOMPLETE = {"capture_failed", "empty_capture", "malformed_line", "truncated_line",
              "format_error", "missing_header", "missing_end", "count_short", "missing_start",
              "missing_response", "reboot_in_capture", "soak_no_begin", "soak_no_end", "soak_line_gap",
              "soak_dump_missing", "soak_final_summary_missing"}
POSITIONAL = {"soak_dump_unannounced", "step_sequence", "wrong_object_for_step", "wrong_request_object", "stale_reply",
              "success_without_request", "success_without_reply", "unmatched_request",
              "unmatched_tx_report", "tx_report_not_copied", "reply_form_mismatch",
              "terminal_width_differs_from_wire", "terminal_bytes_differ_from_wire",
              "abort_differs_from_wire", "traffic_time_reversed", "record_order", "terminal_overlap",
              "end_differs_from_header", "failure_differs_from_terminal", "plan_size_not_in_inventory",
              "tx_before_admission", "reply_after_terminal", "wrong_direction", "history_differs_from_terminals",
              "cleanup_differs_from_terminal", "velocity_target_differs_from_record"}
# Matching terminals to copied traffic. A record that itself reports lost=1 has an incomplete trace,
# so these findings cannot accuse it: they stay listed as warnings. Its failure stays its own.
TRACE_MATCHING = {"wrong_request_object", "stale_reply", "success_without_request", "success_without_reply",
                  "unmatched_request", "unmatched_tx_report", "tx_report_not_copied", "reply_form_mismatch",
                  "terminal_width_differs_from_wire", "terminal_bytes_differ_from_wire", "abort_differs_from_wire",
                  "tx_before_admission", "reply_after_terminal", "wrong_direction", "cleanup_differs_from_terminal"}
assert TRACE_MATCHING <= POSITIONAL


@dataclass
class Report:
    """All replay output for one capture; every list element names its source line."""
    path: str
    command: str = ""
    started_utc: str = ""
    serial: str = ""
    bytes: int = 0
    sha256: str = ""
    rx_txt: str = "absent"
    manifest: str = "absent"
    verdict: str = ""
    kinds: Counter = field(default_factory=Counter)
    unknown: list = field(default_factory=list)
    unknown_fields: list = field(default_factory=list)
    malformed: list = field(default_factory=list)
    errors: list = field(default_factory=list)
    warnings: list = field(default_factory=list)
    family: str = ""
    operation: int | None = None
    node: int | None = None
    failure: int | None = None
    failure_name: str = ""
    read_refusal: dict = field(default_factory=dict)
    terminals: int = 0
    traffic: int = 0
    tail: int = 0
    started: bool = False
    ended: bool = False
    gap_us: int | None = None
    raw_uploads_successful: int = 0
    typed_successes: int = 0
    failed: list = field(default_factory=list)
    uncertain: list = field(default_factory=list)
    widths: list = field(default_factory=list)
    width_discrepancies: list = field(default_factory=list)
    typed_width_failures: list = field(default_factory=list)
    epochs: object = "not_emitted"
    trace_lost: bool = False
    tail_lost: bool = False
    inventory_checked: bool = False
    node_epochs: object = "not_emitted"
    soak: dict = field(default_factory=dict)
    records: list = field(default_factory=list, repr=False)

    def error(self, code, line=None, detail=""):
        self.errors.append({"code": code, "line": line, "detail": detail})

    def warn(self, code, line=None, detail=""):
        self.warnings.append({"code": code, "line": line, "detail": detail})

    def public(self):
        out = {key: value for key, value in vars(self).items() if key != "records"}
        out["kinds"] = dict(self.kinds)
        return out


def _tx_identity(record):
    """The local TX identity a frame or report prints (from the soak image on), or None."""
    values = record.values
    return (values.get("txk", 0), values["txr"], values["txf"], values.get("txc"), values.get("epoch")) if "txr" in values and "txf" in values else None


def _windows(report, frames, node):
    """Split copied frames at each client request. Leading SDO replies have no request. A client
    abort after a request is that request's cleanup frame, its own second TX: its final report is the
    cleanup's, matched by local TX identity where the record prints one, else taken as the report that
    follows the request's own."""
    windows, current, foreign = [], None, []
    server, client = 0x580 + node, 0x600 + node
    for record in frames:
        values = record.values
        identifier, kind = values["id"], values["k"]
        other = _frame_node(record)
        if other is not None and other != node and (current is None or current["reply"]):
            # A record copies every frame on the interface (BenchRoute::capture). Another channel's SDO exchange
            # while none of this node's requests waits for its reply is other work, such as the console's
            # supervision reads of an absent node (S2 soak, 2026-12-11), not this record's.
            foreign.append(record)
            continue
        if kind == TX and 0x600 < identifier <= 0x67F:
            if identifier != client:
                report.error("wrong_channel", record.number, "request id %x" % identifier)
            if bytes.fromhex(values["data"])[0] == 0x80 and current is not None:
                current["cleanup"].append(record)  # Client abort belongs to the failed step.
                continue
            current = {"tx": record, "reply": [], "report": [], "cleanup": [], "cleanup_report": []}
            windows.append(current)
        elif kind == TX_REPORT:
            if values.get("txk", 0) != 0:
                # NMT/SYNC have independent local identity domains. Their reports
                # remain in raw traffic but cannot acknowledge an SDO window.
                continue
            if current is None:
                report.error("unmatched_tx_report", record.number)
                continue
            identity = _tx_identity(record)
            cleanups = {_tx_identity(frame) for frame in current["cleanup"]}
            if current["cleanup"] and (identity in cleanups if identity is not None else bool(current["report"])):
                current["cleanup_report"].append(record)
            else:
                current["report"].append(record)
        elif kind == RX and 0x580 < identifier <= 0x5FF:
            if identifier != server:
                report.error("wrong_channel", record.number, "reply id %x" % identifier)
            elif current is None:
                report.error("stale_reply", record.number, "SDO reply before any request")
            else:
                current["reply"].append(record)
    if foreign:
        nodes = sorted({_frame_node(record) for record in foreign})
        report.warn("foreign_channel_traffic", foreign[0].number,
                    "%d SDO frames of node %s between this node's exchanges" % (len(foreign), nodes))
    return windows


def _check_window(report, result, window, documented):
    """Compare one terminal with its own wire frames, returning the actual wire width."""
    values = result.values
    index, tx = values["object"], window["tx"]
    payload = bytes.fromhex(tx.values["data"])
    if sdo_mux(payload) != index:
        report.error("wrong_request_object", tx.number, "terminal %04x:%02x" % tuple(index))
    if tx.values.get("dlc") != 8 or tx.values.get("ext") or tx.values.get("rtr"):
        report.error("bad_sdo_frame", tx.number)
    if tx.values["p"] < values["admitted"]:
        report.error("tx_before_admission", tx.number)
    expected_direction = values.get("dir")
    is_upload = payload[0] == 0x40
    if report.command in ("persistence-read1", "persistence-read2"):
        # A raw RESULT need not carry dir. Only an exact U16 upload can succeed on this route.
        if not is_upload:
            report.error("wrong_direction", tx.number, "2300 read requires an upload")
        if values["outcome"] == 0 and values["size"] != 2:
            report.error("persistence_read_width", result.number, "2300 read requires two bytes")
    if expected_direction is not None and bool(expected_direction) == is_upload:
        report.error("wrong_direction", tx.number, "dir=%d" % expected_direction)
    matching, stale = [], []
    for frame in window["reply"]:
        (matching if sdo_mux(bytes.fromhex(frame.values["data"])) == index else stale).append(frame)
    for frame in stale:
        report.error("stale_reply", frame.number, "object differs from step %d" % values["step"])
    if len(matching) > 1:
        report.error("duplicate_reply", matching[1].number)
    width = None
    reply = matching[0] if matching else None
    if reply:
        data = reply.values
        if data.get("dlc") != 8 or data.get("ext") or data.get("rtr"):
            report.error("bad_sdo_frame", reply.number)
        if data["p"] > values["completed"]:
            report.error("reply_after_terminal", reply.number)
        if data.get("bounds"):
            if data["lo"] > data["hi"] or data["hi"] > data["p"]:
                report.error("receive_bounds_invalid", reply.number)
            if data["hi"] < tx.values["p"]:
                report.error("stale_reply", reply.number, "received before this request was processed")
        _, width = sdo_reply(bytes.fromhex(data["data"]))
    if len(window["report"]) > 1:
        report.error("duplicate_tx_report", window["report"][1].number)
    if len(window["cleanup_report"]) > len(window["cleanup"]):
        report.error("duplicate_tx_report", window["cleanup_report"][len(window["cleanup"])].number)
    for frame in window["cleanup"]:
        # The cleanup abort names the step's own object and, for a client abort, the terminal's code.
        data = bytes.fromhex(frame.values["data"])
        if sdo_mux(data) != index or (values["outcome"] == 2 and
                                      int.from_bytes(data[4:8], "little") != values["abort"]):
            report.error("cleanup_differs_from_terminal", frame.number,
                         "terminal %04x:%02x abort %08x" % (index[0], index[1], values["abort"]))
    outcome = values["outcome"]
    if outcome == 0:
        _check_success(report, result, tx, reply, window, width, documented)
    else:
        _check_failure(report, result, reply, width)
    return width


def _check_success(report, result, tx, reply, window, width, documented):
    values = result.values
    if not tx.values.get("ok"):
        report.error("success_without_enqueue", tx.number)
    if reply is None:
        report.error("success_without_reply", result.number)
        return
    data = bytes.fromhex(reply.values["data"])
    form, _ = sdo_reply(data)
    upload = bytes.fromhex(tx.values["data"])[0] == 0x40
    if form not in (("upload", "upload_unsized") if upload else ("download_ack",)):
        report.error("reply_form_mismatch", reply.number, form)
    elif width != values["size"]:
        report.error("terminal_width_differs_from_wire", result.number,
                     "terminal %d wire %s" % (values["size"], width))
    elif upload:
        retained = bytes.fromhex(values["data"])
        if retained[:width] != data[4:4 + width]:
            report.error("terminal_bytes_differ_from_wire", result.number)
        if any(retained[width:]):
            report.error("bytes_beyond_actual_width", result.number)
    if window["report"]:
        if not window["report"][0].values.get("ok"):
            report.error("success_with_failed_tx_report", window["report"][0].number)
    if upload:
        if report.family == "EVIDENCE":
            report.typed_successes += 1
        else:
            report.raw_uploads_successful += 1
        row = {"line": result.number, "object": "%04x:%02x" % tuple(values["object"]),
               "actual": values["size"], "documented": documented,
               "wire": reply.values["data"],
               "evidence": "typed terminal" if report.family == "EVIDENCE" else "raw upload"}
        report.widths.append(row)
        if documented is not None and documented != values["size"]:
            report.width_discrepancies.append(row)


def _check_failure(report, result, reply, width):
    values = result.values
    if reply is None:
        return
    data = bytes.fromhex(reply.values["data"])
    form, _ = sdo_reply(data)
    if values["outcome"] == 1:
        code = int.from_bytes(data[4:8], "little")
        if form != "abort" or code != values["abort"]:
            report.error("abort_differs_from_wire", result.number,
                         "terminal %08x wire %s" % (values["abort"], reply.values["data"]))
    elif values["outcome"] == 3:
        report.warn("reply_retained_with_timeout", reply.number)
    if values["outcome"] == 2 and width is not None:
        # A typed width rejection: wire size is the observation, there is no value.
        report.typed_width_failures.append(
            {"line": result.number, "object": "%04x:%02x" % tuple(values["object"]),
             "actual_wire_width": width, "abort": "%08x" % values["abort"],
             "wire": reply.values["data"]})


def _check_terminal(report, result, position, rows, previous):
    """Coherence of one terminal, independent of its frames."""
    values, line = result.values, result.number
    outcome = values["outcome"]
    if outcome == 0 and (not values["ack"] or values["abort"] or values["uncertain"]):
        report.error("terminal_incoherent", line, "success with ack=0, abort or uncertainty")
    if outcome != 0 and (values["ack"] or values["size"] or int(values["data"], 16)):
        report.error("terminal_incoherent", line, "failure publishing a value or acknowledgement")
    if values["uncertain"] and not values["possible"]:
        report.error("terminal_incoherent", line, "uncertain effect that was not possible")
    if values["completed"] < values["admitted"]:
        report.error("terminal_time_reversed", line)
    if previous and values["admitted"] < previous.values["completed"]:
        report.error("terminal_overlap", line)
    if len(values["data"]) != 8 or values["size"] > 4:
        report.warn("terminal_data_exceeds_print_width", line)
    if rows is not None:
        if position >= len(rows):
            report.error("step_outside_inventory", line, "step %d" % values["step"])
            return None
        if tuple(values["object"]) != rows[position][:2]:
            report.error("wrong_object_for_step", line,
                         "step %d expected %04x:%02x" % ((values["step"],) + rows[position][:2]))
        return rows[position][2]
    return None


# Routes whose terminals carry the library's slot identities: a settings transaction writes its changed
# field at that field's slot and reads back from slot 10, and a state read that includes 1003 skips the
# entry slots its count leaves unread. Their steps rise with gaps; the header's terminal count still
# shows a missing RESULT line.
SLOT_STEP_ROUTES = frozenset(("settings-2202", "io-di3", "clear-alarm", "subdivision", "loop", "input-trial"))
# Backlog S16: a velocity record may hold stop work after its first failed terminal, the run's own stop
# after a failure or the route's fallback QUICK_STOP after a run that ended needing a stop with none sent
# (BenchRoute::serviceAction). Only a 6040 download of 010F or 000B and the stop cycle's MONITORS, STATUS
# and FEEDBACK reads may follow it; anything else after a failure stays result_after_failure.
STOP_AFTER_FAILURE_ROUTES = frozenset(("velocity", "velocity-change", "position-change"))
# The same for a released-start enable (TRIAL_PLAN start=2, 2026-11-10): the route's own QUICK_STOP after the
# enable failed once word 15 may have reached the drive, word 15's own failed terminal included.
STOP_AFTER_FAILURE_STARTS = {"enable": 2}
_STOP_READS = frozenset(((0x2100, 0), (0x2101, 0), (0x2102, 0), (0x6041, 0), (0x6061, 0), (0x6064, 0),
                         (0x606C, 0)))
_STOP_WORDS = (bytes.fromhex("2b4060000f010000"), bytes.fromhex("2b4060000b000000"))


def _stop_work(result, window):
    """True for a stop word or a stop cycle read; a word that left must be 010F or 000B on the wire."""
    values = result.values
    target = tuple(values["object"])
    if target == (0x6040, 0) and values.get("dir") == 1:
        return window is None or bytes.fromhex(window["tx"].values["data"]) in _STOP_WORDS
    return target in _STOP_READS and values.get("dir") == 0


# An enable/velocity word-seven cycle, in the order of the native state read.
_GUARD_CYCLE = ((0x2100, 2), (0x2101, 2), (0x2102, 2), (0x6041, 2),
                (0x6061, 1), (0x6064, 4), (0x606c, 4))
_GUARD_SUPPLEMENT = ((0x1001, 1), (0x603f, 2), (0x2500, 2))


def _guard_upload(result, field):
    v = result.values
    index, width = field
    return (v.get("dir") == 0 and tuple(v["object"]) == (index, 0) and
            (v["outcome"] or (v["ack"] and v["possible"] and v["size"] == width)))


def _guard_word(result, wire):
    v = result.values
    if v.get("dir") != 1 or tuple(v["object"]) != (0x6040, 0) or not wire:
        return None
    data = bytes.fromhex(wire["tx"].values["data"])
    if len(data) != 8 or data[:4] != b"\x2b\x40\x60\x00" or data[6:] != b"\x00\x00":
        return None
    return int.from_bytes(data[4:6], "little")


def _guard_after_failure(report, records, route, results, windows):
    """Prove the narrow post-failure exception from the original prefix, both identities and raw wire.
    A local word-seven refusal may have no failed SDO. Ordinary wire checks run in both cases.
    """
    guards = [r for r in records if r.kind == "TRIAL_GUARD" and r.status == "parsed"]
    if not guards or not any(r.values["enableOp"] for r in guards):
        return set()

    def invalid(reason):
        report.error("guard_evidence", guards[0].number, reason)
        return set()

    if len(guards) != 1 or route not in ("enable", "velocity", "velocity-change", "velocity-nmt"):
        return invalid("guard scope")
    guard = guards[0].values
    parent, release = guard["enableOp"], guard["releaseOp"]
    cancellation = route == "enable" and guard["experiments"] == 6
    if (guard["experiments"] > 3 and not cancellation) or (guard["experiments"] and not any(
            r.kind == "TRIAL_PLAN" and r.status == "parsed" and r.values.get("attended") for r in records)):
        return invalid("guard experiment requires an attended plan")
    parents = [r for r in records if r.kind in ("TRIAL_ENABLE", "TRIAL_VELOCITY") and
               r.status == "parsed" and r.values.get("own") and r.values["op"] == parent]
    if len(parents) != 1 or guard["state"] not in (2, 4):
        return invalid("missing parent or terminal guard state")
    positions = [i for i, result in enumerate(results) if result.values.get("op") == parent]
    if not positions:
        return invalid("missing parent transfers")
    if any(r.values["outcome"] for r in results[:positions[0]]):
        return set()  # A failed earlier operation cannot authorize this enable.
    end = positions[-1] + 1
    if end == len(results) and not release and guard["state"] == 2:
        return set()  # Expired, interrupted or incomplete original cycle; no follow-up was sent.
    final = results[end - 1].values
    attempted = tuple(final["object"]) == (0x6040, 0) and final.get("dir") == 1
    first = end - int(attempted)
    if attempted and (not final["outcome"] or final["possible"] or final["ack"] or final["uncertain"]):
        return invalid("final enable word not proved unsent")
    expected_mask = 7 if attempted else 3
    if parents[0].kind == "TRIAL_ENABLE":
        steps = [r.values for r in records if r.kind == "TRIAL_ENABLE_STEP" and r.status == "parsed"
                 and r.values["word"] == 15]
        if (parents[0].values["mask"] != expected_mask or len(steps) != 1 or steps[0]["history"] != attempted or
                steps[0]["possible"] or steps[0]["ack"] or steps[0]["uncertain"] or
                (attempted and steps[0]["outcome"] != final["outcome"])):
            return invalid("000F history does not match the enable terminal")
    else:
        times = [r.values for r in records if r.kind == "TRIAL_VELOCITY_TIME" and r.status == "parsed"]
        if len(times) != 1 or times[0]["cmask"] != expected_mask or parents[0].values["exec"] != 0:
            return invalid("final velocity enable execution not proved unsent")

    # A possible transfer consumes one window. The general checker verifies each window's mux,
    # timing, response bytes and terminal flags, and rejects any unmatched wire request.
    wires = iter(windows)
    wire = [next(wires, None) if r.values["possible"] else None for r in results]
    words = [(n, _guard_word(r, wire[n])) for n, r in enumerate(results[:first])
             if r.values.get("op") == parent and r.values.get("dir") == 1 and
             tuple(r.values["object"]) == (0x6040, 0)]
    if [w for _, w in words] != [6, 7] or not results[words[-1][0]].values["ack"]:
        return invalid("missing acknowledged 0007 prefix or an intervening word")
    observations = results[words[-1][0] + 1:first]
    has_errors = bool(observations and tuple(observations[0].values["object"]) == (0x1001, 0))
    fields = _GUARD_SUPPLEMENT[:2] + _GUARD_CYCLE if has_errors else _GUARD_CYCLE
    supplement = _GUARD_SUPPLEMENT[2:] if has_errors else _GUARD_SUPPLEMENT
    if (not observations or len(observations) % len(fields) or
            any(r.values.get("op") != parent or r.values["outcome"] or
                not _guard_upload(r, fields[i % len(fields)]) for i, r in enumerate(observations))):
        return invalid("missing complete word-seven cycle")
    cycle = observations[-len(_GUARD_CYCLE):]
    def raw(r):
        return int.from_bytes(bytes.fromhex(r.values["data"]), "little")
    monitor, status, mode, velocity = (raw(cycle[i]) for i in (0, 3, 4, 6))
    low = status & 7
    if guard["switchedOn"] != (low == 3 and not monitor & 16):
        return invalid("switched-on summary differs from refusing cycle")
    suffix = results[end:]
    probe = [r for r in suffix if r.values.get("op") == parent + 1]
    if (not probe or probe != suffix[:len(probe)] or len(probe) > len(supplement) or
            any(not _guard_upload(r, field) for r, field in zip(probe, supplement)) or
            any(r.values["outcome"] for r in probe[:-1])):
        return invalid("unexpected guard reads")
    later = suffix[len(probe):]
    if not release:
        if guard["state"] != 2 or not guard["code"] or later:
            return invalid("unexpected work after guard refusal")
        return {r.number for r in probe}
    if (guard["state"] != 4 or release != parent + 2 or len(probe) != len(supplement) or
            probe[-1].values["outcome"] or any(r.values.get("op") != release for r in later)):
        return invalid("separate release lacks its own complete prerequisites")
    if (monitor & 16) and low <= 1:
        if later or guard["releaseOutcome"] != 1 or guard["releaseExec"]:
            return invalid("already released row may send nothing")
        return {r.number for r in probe}
    if attempted and velocity:
        return invalid("attempted 000F after speed was reported at 0007")
    faults = observations[-len(fields):][:2] if has_errors else probe[:2]
    if any(raw(r) for r in faults) or monitor & (4 | 8 | 16) or status & (8 | 128):
        return invalid("release despite alarm, running or released report")
    if cancellation and (status, monitor, mode, velocity) != (0x8033, 1, 1, 0):
        return invalid("isolated cancellation requires the exact stationary mode-one row")
    expected = None
    if monitor == 1 and not velocity:
        if mode == 1 and low == 7:
            expected = 6
        elif mode == 3 and low == 3 and raw(probe[-1]) == 1:
            expected = 0
        elif mode == 3 and low == 0:
            expected = 0x80
    if expected is None and guard["experiments"] & 2:  # The bench fallback specifies precisely 0000.
        expected = 0
    if expected is None:
        return invalid("no measured or requested experimental release word")
    if later:
        write = later[0].values
        sent = _guard_word(later[0], wire[end + len(probe)])
        if (write.get("dir") != 1 or tuple(write["object"]) != (0x6040, 0) or
                (write["possible"] and sent != expected) or
                guard["releaseExec"] != (1 if write["ack"] else 2 if write["outcome"] == 1
                                          else 3 if write["possible"] else 0)):
            return invalid("release word or execution differs from wire")
        if any(r.values["uncertain"] for r in later) and not guard["uncertain"]:
            return invalid("release uncertainty missing from summary")
        if write["outcome"] and len(later) != 1:
            return invalid("work after failed release write")
    elif guard["releaseExec"] or guard["releaseOutcome"] == 1:
        return invalid("missing release transfer")
    for i, r in enumerate(later[1:]):
        if (not _guard_upload(r, _GUARD_CYCLE[i % len(_GUARD_CYCLE)]) or
                (r.values["outcome"] and r is not later[-1])):
            return invalid("unexpected release observation or work after its failure")
    for start in range(1, len(later) - len(_GUARD_CYCLE), len(_GUARD_CYCLE)):
        if not later[start + 6].values["outcome"] and raw(later[start]) & 16 and (raw(later[start + 3]) & 7) == (1 if expected == 6 else 0):
            return invalid("extra work after the release was observed")
    if guard["releaseOutcome"] == 1:
        if (len(later) < 8 or (len(later) - 1) % len(_GUARD_CYCLE) or later[-1].values["outcome"] or
                not raw(later[-7]) & 16 or (raw(later[-4]) & 7) != (1 if expected == 6 else 0)):
            return invalid("observed release lacks its settlement cycle")
    return {r.number for r in suffix}


def _check_steps(report, results, gaps=False):
    """Identities step 1..N, restarting per operation in a multi-operation record; with gaps, rising
    from at least 1 instead."""
    seen = set()
    last_operation, expected = None, 1
    for result in results:
        values = result.values
        operation = values.get("op")
        identity = (operation, values["step"])
        if identity in seen:
            report.error("duplicate_result", result.number, "op %s step %d" % identity)
            continue
        seen.add(identity)
        if operation != last_operation:
            last_operation, expected = operation, 1
        if values["step"] < expected if gaps else values["step"] != expected:
            report.error("step_sequence", result.number,
                         "expected %d found %d" % (expected, values["step"]))
        expected = values["step"] + 1


def _check_frames_order(report, frames):
    """Copied traffic is appended in processing order; a reversal is damaged output."""
    last = None
    for frame in frames:
        if last is not None and frame.values["p"] < last:
            report.error("traffic_time_reversed", frame.number)
        last = frame.values["p"]


def _check_duplicates(report, records):
    seen = {}
    for record in records:
        if record.role in ("terminal", "traffic", "tail"):
            if record.raw in seen:
                report.error("duplicate_record", record.number, "same as line %d" % seen[record.raw])
            seen.setdefault(record.raw, record.number)


def _check_epochs(report, records):
    """Controller/node epochs are checked only where a record actually carries them."""
    observed = {}
    nodes = {}
    for record in records:
        if "epoch" in record.values and record.role in ("header", "terminal", "traffic", "tail"):
            observed.setdefault(record.values["epoch"], record.number)
        if "ne" in record.values and record.role == "terminal":
            nodes.setdefault(record.values["ne"], record.number)
    if observed:
        report.epochs = sorted(observed)
    if nodes:
        report.node_epochs = sorted(nodes)
    if len(observed) > 1:
        report.error("epoch_changed", max(observed.values()), str(sorted(observed)))
    # One operation's terminals are admitted in one node epoch; a later one is a new record.
    if len(nodes) > 1:
        report.error("node_epoch_changed", max(nodes.values()), str(sorted(nodes)))


# ConfigurationRestore.cpp groupFields and BenchRoute::formatBackupLine. Values are
# (upload bytes, BackupWrite class). NONE is also possible for unsupported values.
_RESTORE_FIELDS = {
    (0x2200, 0): (2, 0), (0x2201, 0): (2, 3), (0x2202, 0): (2, 2),
    (0x607D, 0): (2, 0), (0x607D, 1): (4, 0), (0x607D, 2): (4, 0),
    (0x2400, 0): (2, 0), **{(0x2400, sub): (2, 4) for sub in range(1, 9)},
    (0x2500, 0): (2, 5), (0x2501, 0): (2, 0),
    (0x6081, 0): (4, 1), (0x6083, 0): (4, 1), (0x6084, 0): (4, 1),
}


def _check_persistence(report, header, records, results):
    """Bind the runner's one attempt to this node's terminal, including aborts and lost replies."""
    route = header.values["route"]
    kind = "TRIAL_RESTORE" if route == "restore" else "TRIAL_SAVE"
    summaries = [r for r in records if r.kind in ("TRIAL_SAVE", "TRIAL_RESTORE") and r.status == "parsed"]
    if len(summaries) != 1 or summaries[0].kind != kind:
        report.error("persistence_summary", header.number, "expected one " + kind)
        return
    summary = summaries[0]
    values = summary.values
    writes = [r.values for r in results if r.values.get("dir")]
    if any(r.values.get("dir") not in (0, 1) for r in results):
        report.error("wrong_direction", header.number, "missing or invalid persistence direction")
    if (len(writes) != values["written"] or values["attempts"] > 1 or
            (values["ack"] and (not writes or values["attempts"] != 1)) or
            (not header.values["failure"] and not values["ack"])):
        report.error("persistence_attempt", summary.number, "write count or acknowledgement differs")
    if writes:
        write = writes[0]
        if (not values["prepared"] or write["object"] != [0x2300, 0] or
                (write["ack"] and not write["possible"]) or
                (values["wire"], values["ack"], values["abort"]) !=
                (write["outcome"], write["ack"], write["abort"]) or
                (write["uncertain"] and not values["saveUncertain"])):
            report.error("persistence_terminal", summary.number, "summary differs from the 2300 download")
    if route == "restore":
        _check_backup_values(report, header, records, results, summary)


def _check_prepared_backup(report, results, restore, head, fields):
    """A count alone cannot show which settings would be available after a restore."""
    if restore.values["guardsOff"] & 0x10 or head.values["groups"] != 0x008F:
        report.error("backup_guard", restore.number, "backup guard off or supported groups missing")
    keys = [tuple(row.values["object"]) for row in fields]
    if keys != list(_RESTORE_FIELDS):
        report.error("backup_inventory", head.number, "expected the five typed groups in capture order")
        return
    uploads = []
    for row in results:
        if row.values.get("dir") != 0:
            break
        if tuple(row.values["object"]) in _RESTORE_FIELDS:
            uploads.append(row.values)
    if len(uploads) != len(fields):
        report.error("backup_uploads", head.number, "missing or extra pre-write uploads")
        return
    for key, field, upload in zip(keys, fields, uploads):
        width, write = _RESTORE_FIELDS[key]
        if (tuple(upload["object"]) != key or upload["outcome"] or not upload["possible"] or
                not upload["ack"] or upload["size"] != width or len(upload["data"]) != 8 or
                int.from_bytes(bytes.fromhex(upload["data"])[:width], "little") != field.values["raw"]):
            report.error("backup_uploads", field.number, "field differs from its pre-write upload")
        if field.values["write"] not in (0, write) or not re.search(r"\braw=[0-9a-fA-F]{8}(?: |$)", field.raw):
            report.error("backup_field", field.number, "invalid write class or raw bits")


def _check_backup_values(report, header, records, results, restore):
    """restore's printed backup: one TRIAL_BACKUP_VALUES, then BACKUP_FIELD n=0.. for its fields, all of the
    record's trial and node, and the same record, field count and groups as the TRIAL_BACKUP summary's printed
    copy. The firmware prints them before the 2300 download (BenchRoute::formatBackupLine)."""
    heads = [r for r in records if r.kind == "TRIAL_BACKUP_VALUES" and r.status == "parsed"]
    fields = [r for r in records if r.kind == "BACKUP_FIELD" and r.status == "parsed"]
    summaries = [r for r in records if r.kind == "TRIAL_BACKUP" and r.status == "parsed"]
    if len(summaries) != 1:
        report.error("backup_summaries", header.number, "expected one backup summary")
    summary = summaries[0] if summaries else None
    prepared = restore.values["prepared"]
    printed = bool(summary and summary.values.get("printed"))
    if not heads:
        if fields:
            report.error("backup_values_order", fields[0].number, "BACKUP_FIELD without TRIAL_BACKUP_VALUES")
        elif prepared:
            report.error("backup_values_missing", restore.number, "restore prepared without printed values")
        elif printed:
            report.error("backup_values_missing", summary.number, "TRIAL_BACKUP printed=1 with no values")
        return
    if len(heads) > 1:
        report.error("backup_values_duplicate", heads[1].number)
    head = heads[0]
    values = head.values
    if values["record"] != values["trial"] or values["trial"] != report.operation:
        report.error("backup_values_trial", head.number, "backup %d, values trial %d, record %s" %
                     (values["record"], values["trial"], report.operation))
    if report.node and values["node"] != report.node:
        report.error("backup_values_node", head.number, "values node %d, record %s" % (values["node"], report.node))
    if any(row.number >= header.number for row in [head, *fields]):
        report.error("backup_values_order", head.number, "backup must precede the trial dump")
    if prepared:
        _check_prepared_backup(report, results, restore, head, fields)
    for expected_n, field in enumerate(fields):
        if field.number < head.number:
            report.error("backup_values_order", field.number, "BACKUP_FIELD before TRIAL_BACKUP_VALUES")
        if field.values["trial"] != values["trial"]:
            report.error("backup_values_trial", field.number, "field trial %d" % field.values["trial"])
        if field.values["n"] != expected_n:
            report.error("backup_values_count", field.number, "n=%d, expected %d" % (field.values["n"], expected_n))
    if len(fields) != values["fields"]:
        report.error("backup_values_count", head.number, "%d fields printed of %d" % (len(fields), values["fields"]))
    if not printed:
        report.error("backup_values_differ", head.number, "values printed but TRIAL_BACKUP does not say printed=1")
    elif any(summary.values[key] != values[key] for key in ("record", "fields", "groups")):
        report.error("backup_values_differ", summary.number, "TRIAL_BACKUP names another record, count or groups")


def _check_record(report, records, expect):
    """Validate an admitted SDO record: identity, counts, wire correlation, terminal."""
    headers = [r for r in records if r.role == "header" and r.status == "parsed"]
    results = [r for r in records if r.role == "terminal" and r.status == "parsed"]
    traffic = [r for r in records if r.role == "traffic" and r.status == "parsed"]
    tail = [r for r in records if r.role == "tail" and r.status == "parsed"]
    ends = [r for r in records if r.role == "end" and r.status == "parsed"]
    report.terminals, report.traffic, report.tail = len(results), len(traffic), len(tail)
    if not headers:
        if results or traffic:
            report.error("missing_header")
        return
    if len(headers) > 1:
        report.error("duplicate_header", headers[1].number)
    header = headers[0]
    values = header.values
    report.family = header.kind
    report.operation = values.get("id", results[0].values.get("op") if results else None)
    report.node = values.get("node", expect.node or None)
    report.gap_us = values.get("gap")
    report.failure = values.get("failure", values.get("outcome"))
    if header.kind == "EVIDENCE" and report.failure == 1:
        report.failure = 0  # ReadOutcome::SUCCESS.
    report.trace_lost = bool(values.get("lost"))
    report.tail_lost = bool(values.get("tailLost"))
    names = (READ_OUTCOMES if header.kind == "EVIDENCE" else TRIAL_FAILURES if header.kind == "TRIAL"
             else FAILURES)
    if report.failure is not None and report.failure < len(names):
        report.failure_name = names[report.failure]
    if expect.family and expect.family != "any" and header.kind != expect.family:
        report.error("wrong_record_family", header.number, header.kind)
    if expect.node and report.node != expect.node:
        report.error("wrong_node", header.number,
                     "request names node %d, record node %s" % (expect.node, report.node))
    node = report.node
    if not node:
        report.error("node_unknown", header.number)
        return
    # Section order: header, terminals, traffic, tail, end. Duplicates surface below.
    ordered = [r.number for r in results + traffic + tail + ends]
    if ordered != sorted(ordered) or (ordered and header.number > ordered[0]):
        report.error("record_order", header.number)
    report.ended = bool(ends)
    if not ends:
        report.error("missing_end")
    elif len(ends) > 1:
        report.error("duplicate_end", ends[1].number)
    for name, count in (("terminals", len(results)), ("traffic", len(traffic))):
        if name in values and values[name] != count:
            code = "count_short" if count < values[name] else "count_excess"
            report.error(code, header.number, "%s header %d found %d" % (name, values[name], count))
    # The header is printed first and terminal fields are frozen, but the tail keeps
    # growing until release: its header count is a lower bound and END is the total.
    end = ends[0].values if ends and ends[0].values else {}
    if "tail" in values and len(tail) < values["tail"]:
        report.error("count_short", header.number, "tail header %d found %d" % (values["tail"], len(tail)))
    elif "tail" in values and len(tail) > values["tail"]:
        report.warn("tail_grew_during_dump", header.number,
                    "tail header %d found %d" % (values["tail"], len(tail)))
    # END comm and END discovery carry no tail, traffic or loss counts (backlog S68): compare
    # only the counts an END line prints.
    if end and "tail" in end:
        if end["tail"] != len(tail):
            code = "count_short" if len(tail) < end["tail"] else "count_excess"
            report.error(code, ends[0].number, "tail END %d found %d" % (end["tail"], len(tail)))
        if end["tail"] < values.get("tail", 0) or end["tailLost"] < values.get("tailLost", 0):
            report.error("end_differs_from_header", ends[0].number, "tail count or loss went backwards")
        report.tail_lost = report.tail_lost or bool(end["tailLost"])
    for name in ("terminals", "traffic", "lost"):
        if name in end and end[name] != values.get(name, 0):
            report.error("end_differs_from_header", ends[0].number, name)
    _check_duplicates(report, records)
    _check_frames_order(report, traffic)
    _check_frames_order(report, tail)

    # A move with an observer node holds both nodes' terminals, each RESULT naming its node: each node's
    # terminals are matched to that node's own frames, steps and epochs. The record's outcome follows
    # its own node; the observer's failures stay listed.
    nodes = sorted({result.values.get("node", node) for result in results} | {node})
    plan = next((r for r in records if r.kind == "TRIAL_PLAN" and r.status == "parsed"), None)
    # The record's participants are its own node, a move's observer and any node its own summaries name (a
    # paired arming's other node). BenchRoute::capture copies every terminal on the interface until the
    # record's own end, so another node's terminals are other work: in the image R soak (2026-12-11,
    # c001/0083-enable-n1) a supervision read of absent node 3 completed inside an enable route and the
    # next ones fell in the tail. That work is checked for coherent copies but never judges the record.
    participants = {node} | {r.values["node"] for r in records if r.status == "parsed" and "node" in r.values
                             and r.role not in ("terminal", "traffic", "tail")}
    if plan is not None and plan.values.get("obs"):
        participants.add(plan.values["obs"])
    other = {each for each in nodes if each not in participants}
    own_results = [r for r in results if r.values.get("node", node) not in other]
    single = len(nodes) - len(other) == 1

    inventory = INVENTORIES.get(expect.inventory)
    if callable(inventory):
        inventory = inventory(own_results)
    rows = inventory[0] if inventory else None
    report.inventory_checked = rows is not None
    route = values.get("route")
    if route in ("save", "restore") and header.kind == "TRIAL":
        _check_persistence(report, header, records, [r for r in results if r.values.get("node", node) == node])
    if route == "limits-snapshot":
        if nodes != [node]:
            report.error("wrong_node", header.number, "limits-snapshot accepts only its selected node")
        summaries = [r for r in records if r.kind == "TRIAL_LIMIT_CHECK" and r.status == "parsed"]
        if len(summaries) > 1 or (not values["failure"] and len(summaries) != 1):
            report.error("limits_summary_count", header.number, "expected one local admission summary on success")
    if route == "input-trial":
        rows = _check_input_trial(report, header, plan, records, results, traffic + tail, node, nodes)
        inventory = (rows, (107,)) if rows else None
        report.inventory_checked = rows is not None
    stop_after_failure = header.kind == "TRIAL" and (
        route in STOP_AFTER_FAILURE_ROUTES or
        (route in STOP_AFTER_FAILURE_STARTS and plan is not None and
         plan.values.get("start") == STOP_AFTER_FAILURE_STARTS[route]))
    terminal_failure = None
    for each in nodes:
        own = [result for result in results if result.values.get("node", node) == each]
        frames = traffic + tail if len(nodes) == 1 else [f for f in traffic + tail if _frame_node(f) == each]
        if each not in other:  # Other work's operations and steps are not this record's to number.
            _check_steps(report, own, header.kind == "TRIAL" and values.get("route") in SLOT_STEP_ROUTES)
        _check_epochs(report, records if len(nodes) == 1 else
                      [r for r in records if r.role != "terminal" or r.values.get("node", node) == each])
        failure = _check_node_terminals(report, own, frames, each, rows if single else None,
                                        stop_after_failure, records if each == node and header.kind == "TRIAL" else (),
                                        route, other_work=each in other)
        if each == node:
            terminal_failure = failure
    if report.trace_lost:
        report.warn("trace_saturated", header.number, "lost=1: copied traffic is not complete")
    if report.tail_lost:
        report.warn("tail_saturated", header.number, "tailLost=1: post-terminal traffic is not complete")
    _check_record_outcome(report, header, own_results, terminal_failure, inventory)


def _frame_node(record):
    """The node an SDO frame or TX report belongs to: its identifier, or a report's TX channel (`txc`,
    the firmware's slot node - 1). None for other frames and for a report that names no channel."""
    values = record.values
    identifier, kind = values["id"], values["k"]
    if kind == TX and 0x600 < identifier <= 0x67F:
        return identifier - 0x600
    if kind == RX and 0x580 < identifier <= 0x5FF:
        return identifier - 0x580
    if kind == TX_REPORT and "txc" in values:
        return values["txc"] + 1
    return None


def _check_node_terminals(report, results, frames, node, rows, stop_after_failure=False, records=(), route=None,
                          other_work=False):
    """One node's terminals against that node's own copied frames; returns its first failed terminal.
    stop_after_failure: the route may send stop work after a failed terminal (STOP_AFTER_FAILURE_ROUTES).
    other_work: a node outside the record's participants. Its copies must still be coherent, but its
    failures are warnings and its requests may outlive the record's copied terminals."""
    windows = _windows(report, frames, node)
    guard_work = _guard_after_failure(report, records, route, results, windows) if records else set()
    cursor = 0
    previous = None
    terminal_failure = None
    for position, result in enumerate(results):
        documented = _check_terminal(report, result, position, rows, previous)
        previous = result
        data = result.values
        if route in ("limits-snapshot", "input-trial"):
            direction = int(route == "input-trial" and position in _INPUT_WRITES)
            if data.get("dir") != direction:
                report.error("wrong_direction", result.number, "direction differs from the fixed input route")
            if not data["outcome"] and not data["possible"]:
                report.error("terminal_incoherent", result.number, "input transfer succeeded without a possible transmission")
        if route in ("limits-snapshot", "input-trial") and documented is not None and not data.get("dir") and not data["outcome"] and data["size"] != documented:
            report.error("wrong_typed_width", result.number, "input route width differs from its fixed read")
        if terminal_failure is not None and not other_work and result.number not in guard_work and not (
                stop_after_failure and
                _stop_work(result, windows[cursor] if data["possible"] and cursor < len(windows) else None)):
            report.error("result_after_failure", result.number)
        if data["outcome"] != 0 and other_work:
            report.warn("other_work_failed", result.number, "node %d %04x:%02x outcome %d uncertain %d" % (
                node, data["object"][0], data["object"][1], data["outcome"], data["uncertain"]))
        elif data["outcome"] != 0:
            terminal_failure = result
            report.failed.append({
                "line": result.number, "step": data["step"],
                "object": "%04x:%02x" % tuple(data["object"]), "outcome": data["outcome"],
                "outcome_name": OUTCOMES[data["outcome"]] if data["outcome"] < len(OUTCOMES) else "",
                "abort": "%08x" % data["abort"], "possible": data["possible"],
                "uncertain": data["uncertain"], "cleanup": data.get("cleanup")})
        if data["uncertain"] and not other_work:
            report.uncertain.append({"line": result.number, "step": data["step"],
                                     "object": "%04x:%02x" % tuple(data["object"])})
        if not data["possible"]:
            continue  # No frame crossed the application boundary for this terminal.
        if cursor >= len(windows):
            if data["outcome"] == 0:
                report.error("success_without_request", result.number)
            else:
                report.warn("failure_without_copied_request", result.number)
            continue
        if not other_work and route in ("save", "restore") and data.get("dir"):
            expected = "2b00230002000000" if route == "save" else "2b00230001000000"
            if windows[cursor]["tx"].values["data"] != expected:
                report.error("persistence_command", result.number, "wrong 2300 command for " + route)
        _check_window(report, result, windows[cursor], documented)
        cursor += 1
    for window in windows[cursor:]:
        # Terminals are copied only until the record's own end; other work's later requests have none here.
        (report.warn if other_work else report.error)(
            "other_work_unclaimed" if other_work else "unmatched_request", window["tx"].number,
            "no terminal claims this request")
    # A confirmed reply can precede the final TX report; only the last step may
    # lack one, and that is a limit of the copied trace rather than a failure.
    for position, window in enumerate(windows[:cursor]):
        if not window["report"]:
            (report.warn if position == cursor - 1 else report.error)(
                "tx_report_not_copied", window["tx"].number)
    return terminal_failure


def input_released_still(state):
    """The B1/B2 fixture precondition, from its error, velocity, monitor and status uploads."""
    return (all(state.get(field) == 0 for field in ("1001", "603f", "606c")) and
            state.get("2100", 0) & 0x1C == 0x10 and state.get("6041", 6) & 6 == 0)


def input_trial_candidate(words, di, kind, value):
    """Derive the one permissible changed 2400 image from a checked nine-word baseline."""
    if kind == 2:
        if (len(words) != 9 or di not in range(3) or value != 1 or words[1] or
                words[di + 2] not in (1, 2, 3) or any(x not in range(14) for x in words[2:])):
            raise ValueError("isolated O2 needs the unchanged open-terminal baseline")
        return [words[0], 1 << di, *words[2:]]
    if len(words) != 9 or di not in range(3, 7) or kind not in (0, 1):
        raise ValueError("input trial needs nine words and one DI3..DI6 edit")
    polarity = words[1]
    for terminal, function in enumerate(words[2:]):
        if function not in range(14) or (function and polarity & (1 << terminal)):
            raise ValueError("baseline contains an undocumented or inverted assigned terminal")
    candidate = words[:]
    if kind:
        if words[di + 2] or value not in (0, 1):
            raise ValueError("polarity edit requires an undefined terminal and a bit value")
        candidate[1] = (polarity & ~(1 << di)) | (value << di)
    else:
        if polarity & (1 << di) or words[di + 2] in (4, 5, 6) or value not in (0, 1, 2, 3, 7, 8, 9, 10, 11, 12, 13):
            raise ValueError("function edit requires zero polarity and allowed assignments")
        candidate[di + 2] = value
    if candidate == words:
        raise ValueError("input trial must change one field")
    return candidate


def _check_input_trial(report, header, plan, records, results, traffic, node, nodes):
    """Verify the route's exact one-field write, readbacks and settled restoration."""
    summaries = [r for r in records if r.kind == "TRIAL_INPUT_EDIT" and r.status == "parsed"]
    if plan is None or len(summaries) != 1 or nodes != [node]:
        report.error("input_trial_summary", header.number, "expected one plan and result for the selected node")
        return None
    di, kind, value = (plan.values.get(key) for key in ("di", "edit", "value"))
    isolated = kind == 2 and di in range(3) and value == 1 and plan.values.get("attended")
    if not isolated and (di not in range(3, 7) or kind not in (0, 1) or value not in (
            (0, 1) if kind else (0, 1, 2, 3, 7, 8, 9, 10, 11, 12, 13))):
        report.error("input_trial_plan", plan.number, "unsupported input experiment")
        return None
    sub = 1 if kind else di + 2
    write = ((0x2400, sub, 2),)
    rows = (_INPUT_IDENTITY + _INPUT_CONFIG + _INPUT_STATE + write + _INPUT_CONFIG + 3 * _INPUT_STATE +
            _INPUT_CONFIG + _INPUT_STATE + write + _INPUT_CONFIG + _INPUT_STATE)
    state = summaries[0].values
    if not header.values["failure"] and (not state["edited"] or not state["restored"] or
                                         state["review"] or state["samples"] != 3):
        report.error("input_trial_not_restored", summaries[0].number, "missing edit, samples or restore")
    if state["restored"] and (not state["edited"] or len(results) < 97):
        report.error("input_trial_not_restored", summaries[0].number, "restore contradicts retained evidence")

    def words(first, count):
        selected = results[first:first + count]
        if len(selected) != count or any(r.values["outcome"] or r.values.get("dir") or r.values["size"] != 2
                                         for r in selected):
            return None
        return [int.from_bytes(bytes.fromhex(r.values["data"])[:2], "little") for r in selected]

    baseline = words(9, 9)
    if baseline is not None:
        original = baseline[sub]
        try:
            candidate = input_trial_candidate(baseline, di, kind, value)
        except ValueError as error:
            if not header.values["failure"] or any(r.values.get("dir") and r.values["possible"] for r in results):
                report.error("input_trial_policy", plan.number, str(error))
            return rows
        expected = [candidate[sub], original]
        downloads = [r for r in traffic if _frame_node(r) == node and
                     r.values.get("k") == 1 and r.values.get("dlc") == 8 and
                     bytes.fromhex(r.values["data"])[0] not in (0x40, 0x80)]
        before = {"%04x" % r.values["object"][0]: int.from_bytes(bytes.fromhex(r.values["data"]), "little")
                  for r in results[18:28] if not r.values["outcome"]}
        if downloads and not input_released_still(before):
            report.error("input_trial_preflight", downloads[0].number, "input write without released standstill")
        if not kind:
            for frame, start in zip(downloads, (18, 77)):
                level = next((r.values for r in results[start:start + len(_INPUT_STATE)]
                              if r.values["object"] == [0x2101, 0] and not r.values["outcome"]), None)
                if level is None or int.from_bytes(bytes.fromhex(level["data"])[:2], "little") & (1 << di):
                    report.error("input_trial_policy", frame.number, "function changed without an inactive terminal")
        if downloads and not header.values["failure"]:
            # Compare the same native fields as the firmware on every complete state read.
            stable = {"1001", "603f", "2100", "6041", "6061", "6064", "606c"}
            for result in results[29:]:
                index = "%04x" % result.values["object"][0]
                value = int.from_bytes(bytes.fromhex(result.values["data"]), "little")
                if index in stable and value != before.get(index):
                    report.error("input_trial_state_changed", result.number, "state changed after DI edit")
            for frame in traffic:
                v = frame.values
                if (frame.number > downloads[0].number and v["k"] == RX and v["id"] == 0x80 + node
                        and not v["ext"] and not v["rtr"] and v["dlc"] == 8):
                    report.error("input_trial_emcy", frame.number, "EMCY after DI edit")
        for i, frame in enumerate(downloads):
            payload = bytes.fromhex(frame.values["data"])
            if i >= len(expected) or payload != bytes((0x2B, 0, 0x24, sub)) + expected[i].to_bytes(2, "little") + b"\0\0":
                report.error("input_trial_write", frame.number, "unexpected input download")
        if state["edited"] and words(29, 9) != candidate:
            report.error("input_trial_edit_readback", summaries[0].number)
        if state["restored"] and (words(68, 9) != candidate or words(88, 9) != baseline):
            report.error("input_trial_restore_readback", summaries[0].number)
    return rows


def _check_record_outcome(report, header, results, terminal_failure, inventory):
    values = header.values
    if header.kind == "EVIDENCE":
        if "admission" in values:
            # The refused upload has no terminal. Only earlier answers may precede it.
            if (terminal_failure is not None or not values["uncertain"] or
                    (inventory and values["step"] > len(inventory[0]))):
                report.error("failure_differs_from_terminal", header.number, "contradictory read refusal")
            else:
                report.read_refusal = {"admission": values["admission"], "step": values["step"]}
            return
        # ReadOutcome: 0 none, 1 success, anything higher is a failure.
        if (values["outcome"] > 1) != (terminal_failure is not None):
            report.error("failure_differs_from_terminal", header.number)
        return
    failure = values["failure"]
    if failure == 0:
        if terminal_failure is not None:
            report.error("failure_differs_from_terminal", header.number, "failure=0 with failed terminal")
        if values.get("lost"):
            report.error("failure_differs_from_terminal", header.number, "failure=0 with lost evidence")
        if inventory and len(results) not in inventory[1]:
            report.error("plan_size_not_in_inventory", header.number, str(len(results)))


def _verdict(report, records):
    """One summary word. Failed device evidence stays distinct from damaged output."""
    codes = {item["code"] for item in report.errors}
    if codes - INCOMPLETE - POSITIONAL or (codes and not codes & INCOMPLETE):
        return "inconsistent"
    if codes:
        return "incomplete"
    if report.family:
        lost = report.trace_lost
        if report.failed or report.failure or lost:
            return "failed-evidence"
        return "complete"
    if any(r.role == "refused" for r in records):
        return "refused"
    return "control"


def _selected_trial(records, node, trial):
    """Keep local evidence, removing only fully delimited dumps belonging to another route."""
    selected, foreign = [], []
    for row in records:
        key = (row.values.get("node"), row.values.get("trial"))
        if row.status == "parsed" and row.role in ("start", "refused") and all(key) and key != (node, trial):
            continue
        if row.kind == "TRIAL" and row.status == "parsed":
            selected.extend(foreign)  # Preserve an unterminated or overlapping dump as a replay error.
            foreign = []
            if (row.values["node"], row.values["id"]) != (node, trial):
                foreign.append(row)
                continue
        if foreign and row.role in ("summary", "terminal", "traffic", "tail", "end"):
            foreign.append(row)
            if row.role == "end":
                header = foreign[0].values
                if key != (header["node"], header["id"]) or any(r.status != "parsed" for r in foreign):
                    selected.extend(foreign)
                foreign = []
            continue
        selected.append(row)
    selected.extend(foreign)
    return selected


def replay_bytes(data, meta=None, path="<bytes>", expect_operation=None):
    """Replay one capture's bytes and optional request.json fields; pure function."""
    meta = meta or {}
    report = Report(path=path, bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
    report.command = meta.get("command", "")
    report.started_utc = meta.get("started_utc", "")
    report.serial = meta.get("serial", "")
    if report.command == "soak":
        report.soak = {"requested_trial": meta.get("trial")}
    records, unterminated = parse_bytes(data)
    if _addressed_records(meta) and meta.get("node") and meta.get("trial"):
        records = _selected_trial(records, meta["node"], meta["trial"])
    report.records = records
    for record in records:
        report.kinds[record.kind] += 1
        if record.status == "unknown":
            report.unknown.append({"line": record.number, "raw": record.raw})
        elif record.status == "malformed":
            report.malformed.append({"line": record.number, "raw": record.raw, "reason": record.reason})
            report.error("malformed_line", record.number, record.reason)
        if record.extra:
            report.unknown_fields.append({"line": record.number, "fields": record.extra})
        if record.role == "error":
            report.error("format_error", record.number, record.raw)
    if unterminated:
        report.error("truncated_line", len(records), unterminated[:80])
    if meta.get("status") not in (None, "captured"):
        report.error("capture_failed", None, str(meta.get("error", meta.get("status"))))
    expect = _check_request(report, meta)
    if not records and report.command:
        report.error("empty_capture")
    _check_run(report, records, expect)
    if expect_operation is not None and report.operation != expect_operation:
        report.error("wrong_operation", None, "expected %d found %s" % (expect_operation, report.operation))
    _check_trial(report, records, meta)
    _excuse_lost_trace(report)
    report.verdict = _verdict(report, records)
    return report


def _excuse_lost_trace(report):
    """A record that reports its own copied trace lost cannot be accused by traffic matching."""
    if not report.trace_lost:
        return
    kept = []
    for item in report.errors:
        if item["code"] in TRACE_MATCHING:
            report.warn(item["code"], item["line"], item["detail"])
        else:
            kept.append(item)
    report.errors = kept


def _stop_interval_field(meta):
    """Route protocol 21 (backlog S19) and later carry the V, v and n lines' stop interval field."""
    protocol = meta.get("route_protocol")
    return isinstance(protocol, int) and not isinstance(protocol, bool) and protocol >= 21


def _addressed_records(meta):
    """Route protocol 20 and later address retained records by node and trial; 21 (backlog S19) kept that."""
    protocol = meta.get("route_protocol")
    return isinstance(protocol, int) and not isinstance(protocol, bool) and protocol >= 20


def _check_trial(report, records, meta):
    """A trial record's admission, plan and summaries must name the request and its own header."""
    headers = [r for r in records if r.role == "header" and r.status == "parsed" and r.kind == "TRIAL"]
    if not headers:
        return
    header = headers[0].values
    for end in (r for r in records if r.role == "end" and r.status == "parsed"):
        if "node" in end.values or "trial" in end.values or _addressed_records(meta):
            if (end.values.get("node"), end.values.get("trial")) != (header["node"], header["id"]):
                report.error("end_differs_from_header", end.number, "node/trial identity")
    summaries = [r for r in records if r.role == "summary" and r.status == "parsed"]
    if len(summaries) != header["summaries"]:
        code = "count_short" if len(summaries) < header["summaries"] else "count_excess"
        report.error(code, headers[0].number, "summaries header %d found %d" % (header["summaries"], len(summaries)))
    body = [r.number for r in records if r.role in ("terminal", "traffic", "tail", "end")]
    for summary in summaries:
        if summary.number < headers[0].number or (body and summary.number > body[0]):
            report.error("record_order", summary.number, "summary outside its header")
    for summary in summaries:
        if summary.kind == "TRIAL_PLAN" and any(summary.values[k] != header[n] for k, n in
                                                (("route", "route"), ("node", "node"), ("trial", "id"))):
            report.error("plan_differs_from_header", summary.number)
        if summary.kind == "TRIAL_HISTORY":
            _check_history(report, summary, [r for r in records if r.role == "terminal" and r.status == "parsed"])
        if summary.kind == "TRIAL_VELOCITY_TARGET":
            _check_velocity_target(report, summary, records)
        if summary.kind == "TRIAL_CONTROLWORD":
            _check_controlword(report, summary, records)
    for guard in (r for r in summaries if r.kind == "TRIAL_GUARD"):
        _check_guard_request(report, guard, header["route"], meta)
    if header["route"] == "clear-alarm":
        _check_clear_method(report, records, meta)
    _check_change_request(report, records, meta)
    if header["route"] in ("move", "velocity"):
        _check_travel_request(report, records, header, meta.get("line", ""))
    if header["route"] == "input-trial" and meta.get("line"):
        _check_input_request(report, records, meta["line"])
    if header["route"] == "velocity-nmt":
        _check_nmt_velocity(report, records)
    requested = {"route": TRIAL_ROUTES.get(meta.get("command")), "node": meta.get("node"),
                 "trial": meta.get("trial")}
    for start in (r for r in records if r.role == "start" and r.kind == "ADMITTED" and "route" in r.values):
        if any(start.values[k] != header[n] for k, n in (("route", "route"), ("node", "node"), ("trial", "id"))):
            report.error("start_differs_from_header", start.number)
        for name, wanted in requested.items():
            if wanted is not None and start.values[name] != wanted:
                report.error("wrong_procedure", start.number, "%s requested %s" % (name, wanted))


def _check_travel_request(report, records, header, line):
    """Compare B4's exact signed intent with its safety refusal or the move and checked stop."""
    move = header["route"] == "move"
    body = line.partition(",K")[0] if isinstance(line, str) else ""
    fields = body[2:].split(",")
    rows = {r.kind: r.values for r in records if r.status == "parsed"}
    travel = rows.get("TRIAL_TRAVEL")
    # A B4 velocity line has 25 fields before route protocol 21 and 26 since (its stop interval field).
    requested = len(fields) in ((37,) if move else (25, 26))
    if travel is None and not requested:
        return
    try:
        if not travel or (line and (not requested or line != sign_line(body) or
                                    not body.startswith("TG" if move else "TV"))):
            raise ValueError("signed request and B4 summary differ")
        case, lower, upper = [travel[k] for k in ("case", "min", "max")]
        if line and [int(v) for v in fields[-3:]] != [case, lower, upper]:
            raise ValueError("case or window differs")
        if case not in ((1, 2, 3) if move else (4, 5)) or lower > upper:
            raise ValueError("invalid case or window")
        plan = rows.get("TRIAL_PLAN", {})
        if line:
            names = (("node", "trial", "attended", "sp", "target", "rpm", "up", "down", "deadline", "interval")
                     if move else ("node", "trial", "attended", "rpm", "up", "down", "dur", "interval",
                                   "deadline", "kind"))
            if any(plan.get(name) != int(value) for name, value in zip(names, fields)) or (
                    move and any(plan.get(key) != int(value) for key, value in zip(
                        ("rel", "base", "obs", "kind", "after", "sd", "be", "si"), fields[26:34]))):
                raise ValueError("motion or stop plan differs from signed fields")
        if header["failure"]:
            return
        if not travel["qualification"]:
            raise ValueError("no board qualification")
        results = [r.values for r in records if r.status == "parsed" and r.kind == "RESULT"]
        downloads = [v for v in results if v.get("dir")]
        if case in (2, 4):
            status = rows.get("TRIAL_STATUS", {})
            expected = (2, 2010) if move else (1, 12)  # AxisError::LIMIT, VelocityError::HOST_TRAVEL_LIMIT.
            if (header["why"] != "travel-refused" or (status.get("code"), status.get("detail")) != expected or
                    downloads or len(results) != 42 or "TRIAL_MOVE" in rows or "TRIAL_VELOCITY" in rows):
                raise ValueError("expected typed refusal with only its prerequisite reads")
            return
        stop = rows.get("TRIAL_STOP", {})
        if not downloads or not stop.get("own") or stop.get("stopOutcome") != 1 or stop.get("completion") != 1:
            raise ValueError("missing observed stop")
        if move:
            operation = rows.get("TRIAL_MOVE", {})
            final = rows.get("TRIAL_LAST", {})
            target = plan.get("target")
            if not lower <= target <= upper or not operation.get("own") or (
                    operation.get("moveCompletion") != 1 or final.get("6064") != target or final.get("606c") != 0):
                raise ValueError("move did not reach its declared endpoint")
        else:
            run = rows.get("TRIAL_VELOCITY", {})
            latest = next((r.values for r in records if r.kind == "TRIAL_VELOCITY_SAMPLE" and
                           r.status == "parsed" and r.values["which"] == 1), {})
            if (run.get("first") != 18 or run.get("stop") != 1 or run.get("needs") or
                    run.get("velocityFenced") or not latest.get("present") or latest.get("position", lower) <= upper):
                raise ValueError("missing crossing feedback or settled stop")
    except (KeyError, TypeError, UnicodeError, ValueError) as error:
        report.error("travel_evidence", None, str(error))


def _check_input_request(report, records, line):
    """Pin typed input results to the nine baseline words supplied before handoff."""
    import zlib

    plan = next((r for r in records if r.kind == "TRIAL_PLAN" and r.status == "parsed"), None)
    if plan is None:
        return
    try:
        body, separator, crc = line.strip().rpartition(",K")
        if not separator or len(crc) != 8 or int(crc, 16) != zlib.crc32(body.encode("ascii")):
            raise ValueError("CRC")
        if not body.startswith("Tj"):
            raise ValueError("route")
        fields = [int(field) for field in body[2:].split(",")]
        if len(fields) != 15 or tuple(fields[:6]) != tuple(plan.values.get(key) for key in
                                                          ("node", "trial", "attended", "di", "edit", "value")):
            raise ValueError("selected terminal or edit differs")
        if any(not 0 <= word <= 65535 for word in fields[6:]):
            raise ValueError("baseline word outside U16")
        results = [r.values for r in records if r.kind == "RESULT" and r.status == "parsed"]
        if any(v.get("dir") and v["possible"] for v in results):
            image = [int.from_bytes(bytes.fromhex(v["data"])[:2], "little") for v in results[9:18]]
            if image != fields[6:]:
                raise ValueError("fresh preimage differs from the requested baseline")
    except (AttributeError, TypeError, UnicodeError, ValueError) as error:
        report.error("request_byte_mismatch", plan.number, str(error))


def _check_guard_request(report, guard, route, meta):
    """Compare the explicit experiment option with the saved CRC-protected E or V request."""
    line = meta.get("line")
    if route not in ("enable", "velocity") or not line:
        return  # Raw-only capture: TRIAL_GUARD retains the option reported by the board.
    import zlib
    # Route protocol 21 (backlog S19) added the V line's stop interval field before the guard flags.
    letter, count = ("E", 10) if route == "enable" else ("V", 23 if _stop_interval_field(meta) else 22)
    try:
        body, separator, crc = line.strip().rpartition(",K")
        if not separator or len(crc) != 8 or int(crc, 16) != zlib.crc32(body.encode("ascii")):
            raise ValueError("CRC")
        fields = body[2:].split(",")
        b4 = route == "velocity" and len(fields) == count + 3
        if not body.startswith("T" + letter) or (not b4 and len(fields) not in (count, count + 1)):
            raise ValueError("route or field count")
        flags = int(fields[-1]) if len(fields) == count + 1 else 0
        cancellation = route == "enable" and flags == 6 and fields[2:5] == ["1", "2", "1"]
        if (flags not in range(4) and not cancellation) or flags != guard.values["experiments"]:
            raise ValueError("guard experiment differs")
    except (AttributeError, TypeError, ValueError) as exc:
        report.error("request_byte_mismatch", guard.number, str(exc))


def _check_nmt_velocity(report, records):
    """Cross-check the bounded NMT experiment against its original velocity timeline.

    A local NMT transmission or heartbeat is never interpreted as a motor stop.
    Failed experiments still retain all five summaries, including absent samples.
    """
    groups = {name: [r for r in records if r.status == "parsed" and r.kind == name]
              for name in ("TRIAL_NMT", "TRIAL_NMT_STEP", "TRIAL_NMT_SAMPLE", "TRIAL_VELOCITY_TIME")}
    if any(len(groups[name]) != count for name, count in
           (("TRIAL_NMT", 1), ("TRIAL_NMT_STEP", 2), ("TRIAL_NMT_SAMPLE", 2), ("TRIAL_VELOCITY_TIME", 1))):
        report.error("nmt_experiment_record", None, "missing or duplicate NMT/timeline summaries")
        return
    record = groups["TRIAL_NMT"][0]
    value, timeline = record.values, groups["TRIAL_VELOCITY_TIME"][0].values
    problems = []
    if value["phase"] > 8 or value["failure"] > 9:
        problems.append("unknown experiment state")
    bounds = ("start", "stopEnd", "preopEnd", "resume", "due", "end")
    prepared = any(value[name] for name in bounds)
    if prepared:
        if (not value["offered"] or value["phase"] == 0 or
                not groups["TRIAL_NMT_SAMPLE"][0].values["present"] or
                value["stopEnd"] != value["start"] + 1500000 or
                value["preopEnd"] != value["start"] + 3000000 or
                not value["preopEnd"] < value["resume"] < value["due"] < value["end"] or
                (value["due"], value["end"]) != (timeline["due"], timeline["deadline"])):
            problems.append("experiment changed or exceeded the original run bounds")
    else:
        # Preparation is atomic. A missing Operational prerequisite can end the offered
        # experiment before bounds, samples or NMT requests exist; the velocity keeps its
        # own original timeline and stop. An unoffered experiment is the other empty shape.
        shape = (value["offered"], value["phase"], value["failure"])
        # An absent native NmtCompletion defaults to INVALIDATED (5); it is not a terminal.
        if shape not in ((0, 0, 0), (1, 8, 1)) or any(
                v != (5 if kind == "TRIAL_NMT_STEP" and key == "outcome" else 0)
                for kind in ("TRIAL_NMT_STEP", "TRIAL_NMT_SAMPLE")
                for row in groups[kind] for key, v in row.values.items() if key != "which"):
            problems.append("unprepared experiment publishes work or observation evidence")
    for kind in ("TRIAL_NMT_STEP", "TRIAL_NMT_SAMPLE"):
        if [r.values["which"] for r in groups[kind]] != [0, 1]:
            problems.append(kind + " identities must be exactly 0,1")
    for row in groups["TRIAL_NMT_STEP"]:
        v = row.values
        if (v["terminal"] and not v["attempted"] or
                (v["possible"] or v["confirmed"]) and not v["terminal"] or
                v["confirmed"] and not v["possible"]):
            problems.append("NMT transmission evidence contradicts its terminal")
        if v["terminal"] and v["which"] in (0, 1):
            end = value["stopEnd"] if v["which"] == 0 else value["preopEnd"]
            if v["deadline"] != end or v["completed"] < value["start"] or v["outcome"] > 6:
                problems.append("NMT terminal deadline differs from the fixed stage")
            if (v["outcome"] == 0) != bool(v["confirmed"]):
                problems.append("NMT outcome differs from confirmed transmission")
            if v["outcome"] == 0 and v["completed"] >= end:
                problems.append("successful NMT transmission crossed the fixed stage cutoff")
            if v["observed"] and not v["completed"] < v["observed"] < end:
                problems.append("NMT state observation falls outside its fixed stage")
        elif any(v[name] for name in ("possible", "confirmed", "request", "deadline", "completed", "observed")) or v["outcome"] != 5:
            problems.append("absent NMT terminal publishes completion evidence")
    for row in groups["TRIAL_NMT_SAMPLE"]:
        v = row.values
        if v["present"] and (v["lo"] > v["hi"] or v["status"] > 0xffff or
                             v["monitor"] > 0xffff or v["mode"] > 0xff):
            problems.append("invalid native sample")
        if not v["present"] and any(v[key] for key in v if key not in ("which", "present")):
            problems.append("absent native sample publishes values")
    before, after = [r.values for r in groups["TRIAL_NMT_SAMPLE"]]
    steps = [r.values for r in groups["TRIAL_NMT_STEP"]]
    if prepared:
        if before["hi"] > value["start"] or before["velocity"] <= 0 or before["mode"] != 3:
            problems.append("before sample does not precede the running experiment")
        if after["present"] and (not steps[1]["observed"] or after["cycle"] <= before["cycle"] or
                                 after["lo"] <= steps[1]["observed"] or after["hi"] > value["due"]):
            problems.append("post-PREOP sample is stale or outside the original run")
        if value["failure"] == 0 and (value["phase"] != 8 or not after["present"] or
                any(not v["terminal"] or v["outcome"] != 0 or not v["observed"] for v in steps)):
            problems.append("successful NMT experiment lacks completed stages or post-PREOP sample")
    header = next((r.values for r in records if r.kind == "TRIAL" and r.status == "parsed"), None)
    if header:
        if header["failure"] == 0 and not prepared:
            problems.append("successful trial has no prepared NMT experiment")
        for v in steps:
            if v["terminal"] and v["request"] != 2 * header["id"] + v["which"]:
                problems.append("NMT terminal request differs from experiment identity")
        if value["failure"] and header["failure"] == 0:
            problems.append("failed NMT experiment reported as successful trial")
        writes = [r.values for r in records if r.role == "traffic" and r.status == "parsed" and
                  r.values.get("k") == TX and r.values.get("id") == 0]
        counts = Counter()
        for frame in writes:
            data = bytes.fromhex(frame["data"])
            if (frame["dlc"] != 2 or frame.get("ext") or frame.get("rtr") or
                    len(data) < 2 or data[0] not in (2, 128) or data[1] != header["node"]):
                problems.append("unexpected NMT request or destination")
            else:
                counts[data[0]] += 1
        if any(count > 1 for count in counts.values()):
            problems.append("NMT request repeated")
        _check_nmt_traffic(report, records, header, value, steps, (before, after))
    if problems:
        report.error("nmt_experiment_record", record.number, "; ".join(problems))


def _check_nmt_traffic(report, records, header, experiment, steps, samples):
    """Match copied owner traffic, without confusing application request and transport IDs."""
    traffic = [r for r in records if r.role in ("traffic", "tail") and r.status == "parsed"]
    problems = []
    for i, step in enumerate(steps):
        command, state = ((2, 4), (128, 127))[i]
        writes = [r for r in traffic if r.values.get("k") == TX and r.values.get("id") == 0 and
                  bytes.fromhex(r.values["data"])[:2] == bytes((command, header["node"]))]
        if step["possible"] and len(writes) != 1:
            problems.append("NMT possible transmission lacks its single copied request")
        for sent in writes:
            v = sent.values
            end = experiment["stopEnd"] if i == 0 else experiment["preopEnd"]
            if (not step["terminal"] or not step["attempted"] or v.get("txk") != 1 or
                    not all(key in v for key in ("txr", "txf", "txc", "epoch")) or
                    not experiment["start"] <= v["p"] < end or v["p"] > step["completed"] or
                    step["confirmed"] and not v["ok"]):
                problems.append("copied NMT request differs from its admitted stage")
            reports = [r for r in traffic if r.values.get("k") == TX_REPORT and
                       _tx_identity(r) == _tx_identity(sent)]
            if step["confirmed"] and (len(reports) != 1 or not reports[0].values["ok"] or
                                       reports[0].values["p"] != step["completed"]):
                problems.append("NMT confirmation lacks its exact local TX report")
        if step["observed"]:
            epoch = writes[0].values.get("epoch") if len(writes) == 1 else None
            beats = [r.values for r in traffic if r.values.get("k") == RX and
                     r.values.get("id") == 0x700 + header["node"] and
                     (epoch is None or r.values.get("epoch") == epoch) and
                     not r.values.get("ext") and not r.values.get("rtr") and r.values["dlc"] == 1 and
                     bytes.fromhex(r.values["data"])[0] == state]
            end = experiment["stopEnd"] if i == 0 else experiment["preopEnd"]
            if not any(v.get("bounds") and v["lo"] == step["observed"] and
                       step["completed"] < v["lo"] <= v["hi"] <= v["p"] < end or
                       v.get("exact") and v["t"] == step["observed"] and
                       step["completed"] < v["t"] <= v["p"] < end for v in beats):
                problems.append("NMT state observation lacks its fresh copied heartbeat")
    # Samples own seven sequential ordinary SDO reads. Their bounds and values
    # must name that complete cycle; a later valid read cannot rescue a stale summary.
    objects = (0x2100, 0x2101, 0x2102, 0x6041, 0x6061, 0x6064, 0x606c)
    cycle_identity = None
    for sample in samples:
        if not sample["present"]:
            continue
        cycle = [r.values for r in records if r.role == "terminal" and r.status == "parsed" and
                 sample["lo"] <= r.values["admitted"] and r.values["completed"] <= sample["hi"]]
        if (len(cycle) != 7 or tuple(tuple(v["object"]) for v in cycle) != tuple((o, 0) for o in objects) or
                any(v["outcome"] != 0 or v.get("dir") != 0 or v.get("node", header["node"]) != header["node"] for v in cycle) or
                tuple(v["size"] for v in cycle) != (2, 2, 2, 2, 1, 4, 4) or
                any((v.get("op"), v.get("ne")) != (cycle[0].get("op"), cycle[0].get("ne")) or
                    v["step"] != cycle[0]["step"] + i for i, v in enumerate(cycle)) or
                cycle[0]["admitted"] != sample["lo"] or cycle[-1]["completed"] != sample["hi"]):
            problems.append("NMT sample lacks its complete ordinary SDO cycle")
            continue
        identity = cycle[0].get("op"), cycle[0].get("ne")
        nmt_epochs = {r.values.get("epoch") for r in traffic
                      if r.values.get("k") == TX and r.values.get("txk") == 1}
        if nmt_epochs and nmt_epochs != {identity[1]}:
            problems.append("NMT sample node epoch differs from experiment traffic")
        if cycle_identity is not None and identity != cycle_identity:
            problems.append("NMT samples belong to different operations or node epochs")
        cycle_identity = identity
        for field, position, signed in (("monitor", 0, False), ("status", 3, False), ("mode", 4, False),
                                        ("position", 5, True), ("velocity", 6, True)):
            v = cycle[position]
            raw = bytes.fromhex(v["data"])[:v["size"]]
            if int.from_bytes(raw, "little", signed=signed) != sample[field]:
                problems.append("NMT sample value differs from its SDO cycle")
    if problems:
        # Lost raw copies limit correlation; they do not invalidate the retained
        # native record. Internal summary contradictions remain hard errors above.
        (report.warn if header.get("lost") or header.get("tailLost") else report.error)(
            "nmt_experiment_traffic", None, "; ".join(problems))


def _check_change_request(report, records, meta):
    """Explicit change/NMT plans match their CRC-protected request, not only the trial ID."""
    command = meta.get("command")
    if command not in ("mode-probe", "position-change", "velocity-change", "velocity-nmt"):
        return
    line = meta.get("line")
    if line is None:
        report.error("request_byte_mismatch", None, "protocol14 change request is missing")
        return
    try:
        import zlib
        body, separator, crc = line.strip().rpartition(",K")
        if not separator or len(crc) != 8 or int(crc, 16) != zlib.crc32(body.encode("ascii")):
            raise ValueError("CRC")
        letter = {"mode-probe": "m", "position-change": "p", "velocity-change": "v", "velocity-nmt": "n"}[command]
        if not body.startswith("T" + letter):
            raise ValueError("route")
        fields = [int(value) for value in body[2:].split(",")]
        count = {"mode-probe": 6, "position-change": 19, "velocity-change": 24, "velocity-nmt": 22}[command]
        # Route protocol 21 (backlog S19): the v and n lines' stop interval field follows the reverse field.
        stop_field = command in ("velocity-change", "velocity-nmt") and _stop_interval_field(meta)
        if len(fields) != count + stop_field:
            raise ValueError("field count")
    except (ValueError, TypeError, UnicodeError, AttributeError):
        report.error("request_byte_mismatch", None, "invalid protocol14 change request")
        return
    plans = [r for r in records if r.kind == "TRIAL_PLAN" and r.status == "parsed"]
    if len(plans) != 1:
        report.error("change_plan_missing", None, "expected exactly one change plan")
        return
    plan = plans[0]
    expected = {"route": command, "node": fields[0], "trial": fields[1], "attended": bool(fields[2])}
    if fields[2] not in (0, 1) or ("fields" in meta and meta["fields"] != fields):
        report.error("request_byte_mismatch", None, "change metadata differs from request bytes")
    if command == "mode-probe":
        expected.update(zip(("mode", "cycles", "interval"), fields[3:6]))
    elif command == "position-change":
        expected.update(zip(("sp", "target", "rpm", "up", "down", "case", "after", "value",
                             "replacement", "duration", "cycles", "interval", "stop", "sd", "be", "si"), fields[3:]))
    else:
        expected.update(zip(("rpm", "up", "down", "dur", "interval", "deadline", "kind"), fields[3:10]))
        expected.update(probe=bool(fields[20]), reverse=bool(fields[21]))
        if stop_field:
            expected.update(si=fields[22])
        change = fields[22 + stop_field:]
        evidence_rows = [r for r in records if r.kind == "TRIAL_VELOCITY_EVIDENCE" and r.status == "parsed"]
        wanted = dict(zip(("record", "layout", "dt", "hw", "sw", "vid", "pc", "rev", "mc", "fc"), fields[10:20]))
        wanted.update(gate=2, start=False, stop=False, kind=fields[9], max=max(fields[3], change[0]) if command == "velocity-change" else fields[3],
                      reverse=False, modeChange=False, probe=bool(fields[20]), reverseProbe=bool(fields[21]))
        if len(evidence_rows) != 1 or any(evidence_rows[0].values.get(key) != value for key, value in wanted.items()):
            report.error("change_plan_differs", None, "velocity experiment record/identity differs")
        if command == "velocity-change":
            changes = [r for r in records if r.kind == "TRIAL_VELOCITY_CHANGE" and r.status == "parsed"]
            if len(changes) != 1 or changes[0].values.get("rpm") != change[0] or changes[0].values.get("after") != change[1]:
                report.error("change_plan_differs", None, "velocity change target/time")
    if any(plan.values.get(key) != value for key, value in expected.items()):
        report.error("change_plan_differs", plan.number, "request fields do not match the retained plan")


def _check_history(report, summary, results):
    """TRIAL_HISTORY names a count of at most four and exactly that many entries, and both are the
    record's own successful 1003 terminals: a summary is never a second, different observation."""
    values = summary.values
    count = values["count"]
    named = [n for n in range(1, 5) if "e%d" % n in values]
    if count > 4 or named != list(range(1, count + 1)):
        report.error("history_count_mismatch", summary.number, "count %d with entries %s" % (count, named))
        return
    read = {}
    for result in results:
        data = result.values
        index, subindex = data["object"]
        if index == 0x1003 and data["outcome"] == 0 and subindex not in read:
            read[subindex] = int.from_bytes(bytes.fromhex(data["data"])[:data["size"]], "little")
    wanted = {0: count}
    wanted.update((n, values["e%d" % n]) for n in named)
    if read != wanted:
        report.error("history_differs_from_terminals", summary.number,
                     "summary %s terminals %s" % (sorted(wanted.items()), sorted(read.items())))


# clear-alarm's reset method from protocol 10, as request.json and the C line name it, and the object and the
# two values each writes (examples/s2_bench/BenchRoute.h). TRIAL_CLEAR's method is the library's
# AlarmClearMethod, the line's number less one.
CLEAR_METHODS = {"2301": 1, "controlword": 2}
CLEAR_WRITES = {1: ((0x2301, 0), (0x0001, 0x0000)), 2: ((0x6040, 0), (0x0080, 0x0000))}


def _check_clear_method(report, records, meta):
    """A clear-alarm record names one method throughout: request.json's clear_method, the plan's method, the
    session context's method, the writes it kept and every download among its terminals. A record from before
    protocol 10 names none and is not judged; a request that names one needs a plan that does too."""
    parsed = [r for r in records if r.status == "parsed"]
    plan = next((r for r in parsed if r.kind == "TRIAL_PLAN"), None)
    requested = meta.get("clear_method")
    if plan is None or "method" not in plan.values:
        if requested is not None:
            report.error("clear_method_missing", plan.number if plan else None, "request names %s" % requested)
        return
    method = plan.values["method"]
    if method not in CLEAR_WRITES or (requested is not None and CLEAR_METHODS.get(requested) != method):
        report.error("clear_method_differs", plan.number, "plan method %d, request %s" % (method, requested))
        return
    target, values = CLEAR_WRITES[method]
    clear = next((r for r in parsed if r.kind == "TRIAL_CLEAR"), None)
    # The context is this request's only when own=1; otherwise it and its steps are an earlier clear's.
    own = clear is not None and clear.values["own"] == 1
    if own and clear.values.get("method", method - 1) != method - 1:
        report.error("clear_method_differs", clear.number, "context method %d" % clear.values["method"])
    for step in (r for r in parsed if r.kind == "TRIAL_CLEAR_STEP"):
        v = step.values
        if own and v["present"] and v["slot"] < 2 and (tuple(v["object"]) != target or v["value"] != values[v["slot"]]):
            report.error("clear_write_differs", step.number,
                         "slot %d wrote %04x:%02x=%04x" % (v["slot"], v["object"][0], v["object"][1], v["value"]))
    for result in (r for r in parsed if r.role == "terminal" and r.values.get("dir") == 1):
        if tuple(result.values["object"]) != target:
            report.error("clear_write_differs", result.number, "download of %04x:%02x" % tuple(result.values["object"]))


def _check_velocity_target(report, summary, records):
    """TRIAL_VELOCITY_TARGET repeats the record's own evidence: the plan's value, the one 60FF request on the
    wire, that download's terminal and the upload's bytes. A summary is never a second, different
    observation, and an upload never follows a download that was not acknowledged."""
    values = summary.values
    parsed = [r for r in records if r.status == "parsed"]
    plans = [r.values for r in parsed if r.kind == "TRIAL_PLAN" and "value" in r.values]
    results = [r.values for r in parsed if r.role == "terminal" and tuple(r.values["object"]) == (0x60FF, 0)]
    downloads = [v for v in results if v.get("dir") == 1]
    uploads = [v for v in results if v.get("dir") == 0]
    requests = [bytes.fromhex(r.values["data"]) for r in parsed if r.role in ("traffic", "tail") and
                r.values["k"] == TX and 0x600 < r.values["id"] <= 0x67F and
                bytes.fromhex(r.values["data"])[:4] == bytes.fromhex("23ff6000")]
    problems = []
    written = (values["value"] & 0xFFFFFFFF).to_bytes(4, "little")
    if not plans or plans[0]["value"] != values["value"]:
        problems.append("value differs from TRIAL_PLAN")
    if bytes.fromhex(values["tx"]) != written:
        problems.append("tx is not the value's four bytes")
    if len(downloads) > 1 or len(requests) > 1:
        problems.append("more than one 60FF download")
    if any(request[4:8] != written for request in requests):
        problems.append("the wire request is not the value")
    if values["written"] != bool(downloads):
        problems.append("written differs from the download terminals")
    elif downloads:
        download = downloads[0]
        if (values["outcome"], values["ack"], values["uncertain"], values["abort"]) != (
                download["outcome"], download["ack"], download["uncertain"], download["abort"]):
            problems.append("download terminal differs")
    elif values["outcome"] != 255:
        problems.append("outcome without a download")
    successful = [v for v in uploads if v["outcome"] == 0]
    if uploads and not (downloads and downloads[0]["outcome"] == 0 and downloads[0]["ack"]):
        problems.append("60FF upload after a download that was not acknowledged")
    if values["read"] != bool(successful):
        problems.append("read differs from the upload terminals")
    elif successful:
        upload = successful[0]
        data = bytes.fromhex(upload["data"])[:upload["size"]]
        if values["size"] != upload["size"] or bytes.fromhex(values["data"])[:values["size"]] != data:
            problems.append("readback differs from the upload terminal")
    if values["match"] != (bool(successful) and values["size"] == 4 and bytes.fromhex(values["data"]) == written):
        problems.append("match differs from the bytes")
    if problems:
        report.error("velocity_target_differs_from_record", summary.number, "; ".join(problems))


# controlword's reviewed set (protocol 11; BenchRoute.cpp REVIEWED_CONTROLWORDS): none has bits 0, 1 and 2 all set.
CONTROLWORDS = frozenset((0x0000, 0x0006, 0x000B, 0x0080))
_CONTROLWORD_ENABLED = 0x0006  # 6041 bit 1 switched on, bit 2 operation enabled.


def _check_controlword(report, summary, records):
    """TRIAL_CONTROLWORD repeats the record's own evidence: the plan's reviewed word, the one 6040 request on the
    wire, that download's terminal, the cycle lines and the mark. A summary is never a second, different
    observation, and the first marked read ends the record."""
    values = summary.values
    parsed = [r for r in records if r.status == "parsed"]
    plans = [r.values for r in parsed if r.kind == "TRIAL_PLAN" and "word" in r.values]
    cycles = [r.values for r in parsed if r.kind == "TRIAL_CONTROLWORD_CYCLE"]
    results = [r.values for r in parsed if r.role == "terminal" and tuple(r.values["object"]) == (0x6040, 0)]
    downloads = [v for v in results if v.get("dir") == 1]
    requests = [bytes.fromhex(r.values["data"]) for r in parsed if r.role in ("traffic", "tail") and
                r.values["k"] == TX and 0x600 < r.values["id"] <= 0x67F and
                bytes.fromhex(r.values["data"])[:4] == bytes.fromhex("2b406000")]
    word = values["word"]
    frame = bytes.fromhex("2b406000") + (word & 0xFFFF).to_bytes(2, "little") + bytes(2)
    problems = []
    if word not in CONTROLWORDS:
        problems.append("word %04x is not a reviewed controlword" % word)
    if not plans or plans[0]["word"] != word:
        problems.append("word differs from TRIAL_PLAN")
    if bytes.fromhex(values["tx"]) != frame:
        problems.append("tx is not the word's request")
    if len(downloads) > 1 or len(requests) > 1:
        problems.append("more than one 6040 download")
    if any(request != frame for request in requests):
        problems.append("the wire request is not the word")
    if values["written"] != bool(downloads):
        problems.append("written differs from the download terminals")
    elif downloads:
        download = downloads[0]
        if (values["outcome"], values["ack"], values["uncertain"], values["abort"]) != (
                download["outcome"], download["ack"], download["uncertain"], download["abort"]):
            problems.append("download terminal differs")
    elif values["outcome"] != 255:
        problems.append("outcome without a download")
    if [c["which"] for c in cycles] != list(range(1, values["cycles"] + 1)):
        problems.append("cycle lines are not 1..cycles")
    for cycle in cycles:
        if cycle["enabled"] != bool(cycle["6041"] & _CONTROLWORD_ENABLED) or cycle["moving"] != bool(cycle["606c"]):
            problems.append("cycle %d marks differ from its values" % cycle["which"])
    marked = [c["which"] for c in cycles if c["enabled"] or c["moving"]]
    if len(marked) > 1 or marked != ([values["marked"]] if 0 < values["marked"] <= values["cycles"] else []):
        problems.append("marked differs from the cycle lines")
    if values["alert"] != bool(values["marked"]) or values["alert"] != (values["enabled"] or values["moving"]):
        problems.append("alert differs from the mark")
    if problems:
        report.error("controlword_differs_from_record", summary.number, "; ".join(problems))


def _check_request(report, meta):
    """Pin the capture to the byte actually requested."""
    command = meta.get("command")
    if command == "soak":
        _check_soak_request(report, meta)
        return Expect()
    if command is None:
        return Expect()
    if command in COMMANDS and meta.get("tx_hex", COMMANDS[command].hex()) != COMMANDS[command].hex():
        report.error("request_byte_mismatch", None, "%s sent %s" % (command, meta.get("tx_hex")))
    if command not in EXPECTED:
        report.warn("command_not_in_grammar", None, command)
        return Expect()
    if command in TRIAL_ROUTES:
        line = meta.get("line")  # Absent when the runner refused before sending it.
        if line is not None and (not isinstance(line, str) or not line.startswith("T")):
            report.error("request_byte_mismatch", None, "%s sent %r" % (command, line))
        return EXPECTED[command]._replace(node=int(meta.get("node") or 0))
    return EXPECTED[command]


def _check_soak_request(report, meta):
    """Compare supplied request facts with the admitted plan; older captures may omit them."""
    plans = []
    fields = {"duration_s": "dur", "interval_ms": "interval", "summary_s": "summary"}
    plan = {wire: meta[name] for name, wire in fields.items() if name in meta}
    for name in ("trial",) + tuple(fields):
        if name in meta and type(meta[name]) is not int:
            report.error("request_byte_mismatch", None, "soak %s must be an integer" % name)
    reads = {"state": 0, "monitors": 1, "identity": 2, "full": 3}
    if "reads" in meta:
        value = reads.get(meta["reads"]) if isinstance(meta["reads"], str) else None
        if value is None:
            report.error("request_byte_mismatch", None, "unknown soak read set %r" % meta["reads"])
        else:
            plan.update(monitors=bool(value & 1), identity=bool(value & 2))
    if plan:
        plans.append(plan)
    if "tx_hex" in meta:
        try:
            request = bytes.fromhex(meta["tx_hex"])
        except (TypeError, ValueError):
            request = b""
        # Prompt 55 added an optional tail ,RESPONSE_US,NODES,MARKER_MS; SOAK_BEGIN reports all three.
        match = re.fullmatch(rb"S([0-9]+),([0-9]+),([0-9]+),([0-9]+),([0-3])(?:,([0-9]+),([0-9]+),([0-9]+))?\n",
                             request)
        if match is None:
            report.error("request_byte_mismatch", None, "malformed soak request")
        else:
            try:
                trial, duration, interval, summary, value = map(int, match.groups()[:5])
                tail = [int(group) for group in match.groups()[5:]] if match.group(6) is not None else None
            except ValueError:
                report.error("request_byte_mismatch", None, "malformed soak request numbers")
            else:
                plan = dict(trial=trial, dur=duration, interval=interval, summary=summary,
                            monitors=bool(value & 1), identity=bool(value & 2))
                if tail is not None:
                    # A requested response of 0 means the default, which SOAK_BEGIN reports as admitted.
                    plan.update(nodes=tail[1], markerMs=tail[2])
                    if tail[0]:
                        plan.update(resp=tail[0])
                plans.append(plan)
    image = meta.get("image")
    if isinstance(image, dict) and "base" in image:
        plans.append({"base": image["base"]})
    for record in report.records:
        if record.kind != "SOAK_BEGIN" or record.status != "parsed":
            continue
        for expected in plans:
            for name, wanted in expected.items():
                if record.values[name] != wanted:
                    report.error("request_byte_mismatch", record.number,
                                 "soak %s requested %r, admitted %r" % (name, wanted, record.values[name]))


class SoakChecker:
    """Line-by-line consistency of one soak trial, used live by s2_soak.py and offline here.

    Every SOAK record but the transition's own values is checked the same way: line numbers run
    without a gap, a transition's old value is the previous new value of that signal, and a
    dump that was announced is present. Notes grow only to a fixed number per code.
    """

    NOTES_PER_CODE = 50
    DUMP_ENTRIES = 96  # SOAK_DUMP_ENTRIES in the S2 trace format.
    # Soak::finishPhases restarts this summary after the last read settles (or its
    # finish deadline). Output pressure can leave it incomplete; an older periodic
    # summary must not stand in for the missing final measurements.
    SUMMARY_KEYS = (("SOAK_SUM", None), ("SOAK_GAP", None), ("SOAK_CON", None)) + tuple(
        (kind, node) for node in (1, 2)
        for kind in ("SOAK_NODE", "SOAK_HIST", "SOAK_OUT", "SOAK_ABORT"))

    def __init__(self, trial=None):
        self.trial = trial
        self.errors = []
        self.warnings = []
        self.next_line = None
        self.began = None
        self.ended = None
        self.last = {}
        self.last_time = None
        self.dump = None
        self.trace_first = self.trace_last = None
        self.last_dump_end = 0
        self.trace_missing = 0
        self.abandoned = 0
        self.counts = Counter()
        self.anomalies = Counter()
        self.failed = []
        self.stopped = {}
        self.latest = {}
        self.final_summary = {}
        self.end_record = None
        self.stop_line = None
        self.lost_lines = 0
        self.code_counts = Counter()

    def _keep(self, code):
        # A failing object read several times a second all night must not fill the host's
        # memory. The first of each code is the useful one, and the count covers the rest.
        self.code_counts[code] += 1
        return self.code_counts[code] <= self.NOTES_PER_CODE

    def _error(self, code, line, detail=""):
        item = {"code": code, "line": line, "detail": detail}
        if item in self.errors:
            return  # Final checks may revisit a shape error already found while streaming.
        if self._keep(code):
            self.errors.append(item)

    def _warn(self, code, line, detail=""):
        if self._keep(code):
            self.warnings.append({"code": code, "line": line, "detail": detail})

    def _sequence(self, record):
        number = record.values["n"]
        if self.next_line is not None and number != self.next_line:
            if number < self.next_line:
                self._error("soak_line_repeated", record.number, "n=%d after %d" % (number, self.next_line - 1))
            else:
                self.lost_lines += number - self.next_line
                self._error("soak_line_gap", record.number, "expected %d found %d" % (self.next_line, number))
        self.next_line = number + 1

    def feed(self, record):
        """Take one parsed record of any kind. Other kinds are ignored here."""
        if record.status == "parsed" and record.kind == "SOAK_STOPPING" and self.began and not self.ended:
            self.stop_line = record.number
        if record.status != "parsed" or record.role != "soak":
            return
        values = record.values
        self.counts[record.kind] += 1
        kind = record.kind
        if kind == "SOAK_BEGIN":
            budgets = [values.get("resp%dUs" % node) for node in (1, 2, 3)]
            if any(timeout is not None for timeout in budgets):
                mask = values.get("nodes", 0)
                selected = {timeout for slot, timeout in enumerate(budgets) if mask & (1 << slot)}
                common = next(iter(selected)) if len(selected) == 1 else 0
                if (not mask & 3 or mask > 7 or
                        any(timeout is None or timeout > 0xffffffff or bool(timeout) != bool(mask & (1 << slot))
                        for slot, timeout in enumerate(budgets)) or
                        common != values["queue"] or common != values["resp"]):
                    self._error("soak_binding_timeouts", record.number)
            if self.began is not None:
                self._error("soak_begin_repeated", record.number)
            elif self.trial is not None and values["trial"] != self.trial:
                self._error("soak_wrong_trial", record.number, "expected %s found %d" % (self.trial, values["trial"]))
            self.began = values
        elif self.began is None:
            # Records of a soak this request did not start, such as one still running.
            self._warn("soak_before_begin", record.number, kind)
            return
        if self.ended is not None:
            self._error("soak_after_end", record.number, kind)
        self._sequence(record)
        if kind == "SOAK_TR":
            self._transition(record)
        elif kind == "SOAK_ANOM":
            self.anomalies[values["kind"]] += 1
            if values["dump"]:
                if self.dump is not None:
                    self._error("soak_dump_missing", self.dump.number, str(self.dump.values["id"]))
                self.dump = record
                self.trace_first = self.trace_last = None
        elif kind in ("SOAK_T", "SOAK_TEND"):
            self._trace(record)
        elif kind == "SOAK_OP":
            if self._keep("failed_operation"):
                self.failed.append({"line": record.number, "node": values["node"], "op": values["op"],
                                    "raw": record.raw})
        elif kind == "SOAK_NODE_STOP":
            self.stopped[values["node"]] = values["reason"]
        elif kind == "SOAK_END":
            self.ended = values
            self.end_record = record
            if values["lines"] != values["n"]:
                self._error("soak_end_differs", record.number, "lines %d n %d" % (values["lines"], values["n"]))
        else:
            if kind == "SOAK_HIST":
                self._counter_vector(record, "b", 8)
            elif kind == "SOAK_OUT":
                for name, size in (("sdo", 12), ("reason", 8), ("read", 9)):
                    self._counter_vector(record, name, size)
            elif kind == "SOAK_ABORT":
                self._abort_counts(record)
            elif kind == "SOAK_LINK":
                split = ("replyTimeouts" in values, "localEnds" in values)
                if split[0] != split[1] or ("timeouts" in values) == split[0]:
                    self._error("soak_link_timeouts", record.number,
                                "needs timeouts= alone or replyTimeouts= with localEnds=")
            self.latest[(kind, values.get("node"))] = values
            if kind == "SOAK_SUM":
                self.final_summary = {}
            key = (kind, values.get("node"))
            if key in self.SUMMARY_KEYS:
                self.final_summary[key] = record

    def _trace(self, record):
        values = record.values
        if self.dump is None or self.dump.values["id"] != values["a"]:
            self._error("soak_dump_unannounced", record.number, str(values["a"]))
            return
        if record.kind == "SOAK_T":
            index = values["i"]
            if self.trace_first is None:
                self.trace_first = index
            elif index <= self.trace_last or index - self.trace_first >= self.DUMP_ENTRIES:
                self._error("soak_dump_index", record.number, str(index))
                return
            else:
                self.trace_missing += index - self.trace_last - 1
            self.trace_last = index
            return

        remaining = values["unprinted"]
        span = 0 if self.trace_first is None else self.trace_last - self.trace_first + 1
        if span + remaining > self.DUMP_ENTRIES or (remaining and not values["abandoned"]):
            self._error("soak_dump_loss", record.number, str(remaining))
        if values["abandoned"]:
            self.abandoned += 1
            self.trace_missing += remaining
            self._warn("soak_dump_abandoned", record.number, "%d entries unprinted" % remaining)
        self.last_dump_end = record.number
        self.dump = None

    def _transition(self, record):
        values = record.values
        key = (values["node"], values["sig"])
        if self.last_time is not None and values["t"] < self.last_time:
            self._error("soak_time_reversed", record.number, "%d after %d" % (values["t"], self.last_time))
        self.last_time = values["t"]
        if values["first"]:
            if key in self.last:
                self._error("soak_first_repeated", record.number, values["sig"])
        elif key not in self.last:
            self._warn("soak_transition_gap", record.number, "%s has no first observation" % values["sig"])
        elif self.last[key] != values["from"]:
            # A record dropped under pressure. The firmware counts it; the value chain shows where.
            self._warn("soak_transition_gap", record.number,
                       "%s from %x, previous to %x" % (values["sig"], values["from"], self.last[key]))
        self.last[key] = values["to"]

    def finish(self):
        """Checks only the whole trial can make."""
        if self.began is None:
            self._error("soak_no_begin", None)
        elif self.ended is None:
            self._error("soak_no_end", None, "trial did not reach SOAK_END")
        elif self.ended["trial"] != self.began["trial"]:
            self._error("soak_wrong_trial", None, "END names %d" % self.ended["trial"])
        if self.ended is not None:
            if self.dump is not None:
                self._error("soak_dump_missing", self.dump.number, "anomaly %d" % self.dump.values["id"])
            self._finish_summary()

    def _finish_summary(self):
        """Judge the final evidence, without inventing a minimum number of reads.

        A stop before the first tick and a duration shorter than the interval are
        valid. Workload coverage belongs to the campaign. Likewise, settled=0 and
        reason=internal are honest firmware failures, not contradictory output.
        """
        end, record = self.ended, self.end_record
        if end["reason"] not in ("duration", "stopped", "internal"):
            self._error("soak_end_reason", record.number, end["reason"])
        if not end["settled"] or end["reason"] == "internal":
            self.failed.append({"line": record.number, "reason": "soak_not_settled" if not end["settled"]
                                else "soak_internal", "raw": record.raw})
        # BEGIN.t is the time its line was formatted, which may follow begin().
        # END.up measures from begin() itself and therefore owns this comparison.
        duration = self.began["dur"] * 1_000_000 if self.began else None
        if duration is not None and end["reason"] == "duration" and end["up"] < duration:
            self._error("soak_duration_short", record.number,
                        "duration %d us, end reports %d us" % (duration, end["up"]))
        missing = ["%s:%s" % key for key in self.SUMMARY_KEYS if key not in self.final_summary]
        if missing:
            self._error("soak_final_summary_missing", record.number, ", ".join(missing))
        summary = self.final_summary.get(("SOAK_SUM", None))
        if summary is not None:
            if summary.values["trial"] != end["trial"]:
                self._error("soak_wrong_trial", summary.number, "final summary names %d" % summary.values["trial"])
            if duration is not None and end["reason"] == "duration" and summary.values["up"] < duration:
                self._error("soak_final_summary_missing", summary.number,
                            "latest summary precedes the declared duration")
            # The bench emits this response for X. Native callers can requestStop
            # without it, so only use the boundary when the capture establishes it.
            if end["reason"] == "stopped" and self.stop_line is not None and summary.number < self.stop_line:
                self._error("soak_final_summary_missing", summary.number,
                            "latest summary precedes the observed stop request")
        for node in (1, 2):
            state = self.final_summary.get(("SOAK_NODE", node))
            if state is not None and any(state.values[key] for key in ("opsFail", "refused", "stopped")):
                self.failed.append({"line": state.number, "node": node, "reason": "soak_node_failed",
                                    "raw": state.raw})
            self._finish_node_summary(node)
        console = self.final_summary.get(("SOAK_CON", None))
        if console is not None and self.last_dump_end:
            if console.number < self.last_dump_end:
                self._error("soak_final_summary_missing", console.number, "console counters precede dump end")
            elif not self.lost_lines:
                # Only internal holes and abandoned tails are directly visible. Overwrite
                # can also remove either edge. A missing host line is a separate failure.
                maximum = self.DUMP_ENTRIES * self.counts["SOAK_TEND"] - self.counts["SOAK_T"]
                if (not self.trace_missing <= console.values["trLost"] <= maximum or
                        self.abandoned != console.values["dumpAb"]):
                    self._error("soak_dump_loss", console.number, "dump totals disagree")
        if console is not None and any(console.values[key] for key in
                                       ("anomalies", "evFull", "evLimit", "trLost", "dumpAb")):
            # These per-trial totals survive a dropped anomaly/event line. Waiting
            # turns and bounded dump selection are separate pressure/coverage facts.
            self.failed.append({"line": console.number, "reason": "soak_diagnostic_loss_or_anomaly",
                                "raw": console.raw})

    def _counter_vector(self, record, name, size):
        text = record.values[name]
        if re.fullmatch(r"[0-9]+(?:,[0-9]+){%d}" % (size - 1), text):
            try:
                values = [int(value) for value in text.split(",")]
            except ValueError:
                values = []
            if values and all(value <= 0xffffffff for value in values):
                return values
        self._error("soak_summary_counters", record.number, "invalid %s vector" % name)
        return None

    def _abort_counts(self, record):
        counts = []
        for name in ("a0", "a1", "a2", "a3"):
            match = re.fullmatch(r"[0-9a-fA-F]{8}:([0-9]+)", record.values[name])
            try:
                count = int(match[1]) if match else -1
            except ValueError:
                count = -1
            if not 0 <= count <= 0xffffffff:
                self._error("soak_summary_counters", record.number, "invalid %s abort counter" % name)
                return None
            counts.append(count)
        if not 0 <= record.values["other"] <= 0xffffffff:
            self._error("soak_summary_counters", record.number, "invalid other abort counter")
            return None
        return counts + [record.values["other"]]

    def final_counts(self):
        """Nodes 1 and 2's counters from their latest summary lines, for campaign verdicts.

        handed counts terminals whose request reached the SDK (SOAK_HIST samples only those),
        sdo and reason are SOAK_OUT's vectors, and the SOAK_LINK timeout fields are None where
        the image did not print them. A malformed vector is None; its error is reported elsewhere.
        """
        def vector(values, name, size):
            text = values.get(name, "") if values else ""
            if not re.fullmatch(r"[0-9]+(?:,[0-9]+){%d}" % (size - 1), text):
                return None
            return [int(value) for value in text.split(",")]

        out = {}
        for node in (1, 2):
            hist = self.latest.get(("SOAK_HIST", node))
            result = self.latest.get(("SOAK_OUT", node))
            link = self.latest.get(("SOAK_LINK", node)) or {}
            if hist is None and result is None and not link:
                continue
            buckets = vector(hist, "b", 8)
            out[str(node)] = {"handed": sum(buckets) if buckets is not None else None,
                              "sdo": vector(result, "sdo", 12), "reason": vector(result, "reason", 8),
                              "timeouts": link.get("timeouts"), "replyTimeouts": link.get("replyTimeouts"),
                              "localEnds": link.get("localEnds")}
        return out

    def _finish_node_summary(self, node):
        """Check final counting units, comparing rows only after their node settled."""
        state = self.final_summary.get(("SOAK_NODE", node))
        hist = self.final_summary.get(("SOAK_HIST", node))
        out = self.final_summary.get(("SOAK_OUT", node))
        abort = self.final_summary.get(("SOAK_ABORT", node))
        buckets = self._counter_vector(hist, "b", 8) if hist else None
        outcomes = self._counter_vector(out, "sdo", 12) if out else None
        reasons = self._counter_vector(out, "reason", 8) if out else None
        reads = self._counter_vector(out, "read", 9) if out else None
        aborts = self._abort_counts(abort) if abort else None
        if aborts is not None and any(aborts):
            self.failed.append({"line": abort.number, "node": node, "reason": "soak_abort_reported",
                                "raw": abort.raw})
        if state is None:
            return
        values = state.values
        # The firmware can begin its final summary after a settlement timeout.
        # Even a settled END may follow a read that completed during the summary.
        complete = min(values["opsOk"] + values["opsFail"], 0xffffffff) == values["ops"]
        frozen = complete and self.ended["settled"] and self.ended["reason"] != "internal"
        if not complete:
            self.failed.append({"line": state.number, "node": node, "reason": "soak_summary_unsettled",
                                "raw": state.raw})
        # Each scalar and histogram cell saturates independently in Soak::add.
        total = lambda vector: min(sum(vector), 0xffffffff)
        bad = values["stepsOk"] > values["steps"] or values["opsOk"] > values["ops"]
        bad |= values["opsFail"] > values["ops"]
        if aborts is not None and frozen:
            bad |= total(aborts) > values["steps"]
        if outcomes is not None:
            if frozen:
                bad |= total(outcomes) != values["steps"] or outcomes[0] != values["stepsOk"]
            if any(outcomes[1:]):
                self.failed.append({"line": out.number, "node": node, "reason": "soak_service_failed",
                                    "raw": out.raw})
        if reasons is not None and frozen:
            bad |= total(reasons) != values["steps"]
        if buckets is not None and frozen:
            # Only terminals with a possible transmission have latency samples.
            bad |= total(buckets) > values["steps"]
            if 0 < sum(buckets) < 0xffffffff:
                bad |= not values["min"] <= values["mean"] <= values["max"]
            elif not any(buckets):
                bad |= any(values[key] for key in ("min", "mean", "max"))
        if reads is not None:
            if frozen:
                bad |= total(reads) != values["ops"]
            if any(reads[2:]):
                self.failed.append({"line": out.number, "node": node, "reason": "soak_read_failed",
                                    "raw": out.raw})
        if bad:
            self._error("soak_summary_counters", state.number, "node %d totals disagree" % node)


def check_soak(report, records, trial=None):
    """Replay one soak trial into a report; a family of its own, as these records are not one SDO."""
    report.family = "SOAK"
    checker = SoakChecker(trial)
    boots = [r for r in records if r.role == "boot"]
    for record in records:
        checker.feed(record)
    checker.finish()
    begin_line = next((r.number for r in records if r.kind == "SOAK_BEGIN" and r.status == "parsed"), None)
    for boot in boots:
        if begin_line is not None and boot.number > begin_line:
            report.error("reboot_in_capture", boot.number, boot.raw)
    for item in checker.errors:
        report.error(item["code"], item["line"], item["detail"])
    for item in checker.warnings:
        report.warn(item["code"], item["line"], item["detail"])
    report.operation = checker.began["trial"] if checker.began else None
    report.started = checker.began is not None
    report.ended = checker.ended is not None
    report.failed = checker.failed
    report.failure = sum(checker.anomalies.values())
    report.failure_name = "anomalies" if report.failure else ""
    report.soak = {"trial": report.operation, "end": checker.ended["reason"] if checker.ended else None,
                   "lines": dict(checker.counts), "anomalies": dict(checker.anomalies),
                   "nodes_stopped": {str(k): v for k, v in checker.stopped.items()},
                   "lost_lines": checker.lost_lines,
                   "signals": len(checker.last), "note_counts": dict(checker.code_counts),
                   "final": checker.final_counts()}
    return checker


def _check_run(report, records, expect):
    """Does this output belong to this request? Then validate any SDO record."""
    if report.command == "soak":
        check_soak(report, records, report.soak.get("requested_trial"))
        return
    starts = [r for r in records if r.role == "start" and r.status == "parsed"]
    refused = [r for r in records if r.role == "refused"]
    headers = [r for r in records if r.role == "header"]
    report.started = bool(starts)
    if len(starts) > 1:
        report.error("duplicate_start", starts[1].number)
    boots = [r for r in records if r.role == "boot"]
    if boots:
        report.warn("target_boot_in_capture", boots[0].number, boots[0].raw)
    if expect.start and not refused:
        if not starts:
            # A dropped admission line must not pass silently into a record.
            report.error("missing_start")
        elif not starts[0].raw.startswith(expect.start):
            report.error("wrong_procedure", starts[0].number, starts[0].raw)
    if refused and (starts or headers):
        report.error("refused_with_work", refused[0].number)
    if expect.start and starts and expect.family and not headers:
        report.error("reboot_in_capture" if boots else "missing_header")
    if expect.responses:
        got = [r for r in records if r.role == "response" and r.kind in expect.responses]
        if not got and not refused and not headers:
            report.error("missing_response", None, report.command)
    if report.command in EXPECTED:
        allowed = set(expect.responses)
        for record in records:
            if record.role == "response" and record.kind not in allowed:
                report.error("wrong_response", record.number, record.kind)
            if record.role == "start" and not expect.start:
                report.error("wrong_response", record.number, record.kind)
            if record.role == "header" and not expect.family:
                report.error("wrong_response", record.number, record.kind)
    _check_record(report, records, expect)
    if report.command == "network" and any(r.kind == "NETWORK" for r in records) and \
            not any(r.kind == "END_NETWORK" for r in records):
        report.warn("network_end_absent", None,
                    "firmware END network line absent; listing completeness is not proven")
    if refused and not headers:
        report.warn("refused", refused[0].number, refused[0].raw)


# ---------------------------------------------------------------- transition log
class Transitions:
    """Every tracked value change, in capture order. Unchanged observations add nothing.

    Time is firmware processing time. Older captures have STATS and PONG lines with no
    time, and those keep capture order and the capture's host start time. Cumulative
    rx/tx counters are not transitions and stay in the raw line. A boot makes all
    earlier values stale, so the next observation of each signal is after_boot.
    """

    def __init__(self):
        self.entries = []
        self.last = {}
        self.after_boot = False

    def _add(self, report, record, category, signal, node, value):
        key = (category, signal, node)
        missing = key not in self.last
        if not missing and self.last[key] == value:
            return
        values = record.values
        entry = {"seq": len(self.entries) + 1, "capture": report.path,
                 "started_utc": report.started_utc, "line": record.number, "category": category,
                 "signal": signal, "node": node, "from": self.last.get(key), "to": value,
                 "first_observation": missing, "after_boot": missing and self.after_boot,
                 "time_us": values.get(record.row.time) if record.row.time else None,
                 "raw": record.raw}
        if values.get("bounds"):
            entry["receive_bounds_us"] = [values["lo"], values["hi"]]
        self.entries.append(entry)
        self.last[key] = value

    def observe(self, report):
        for record in report.records:
            if record.status != "parsed" or not record.row or not record.row.signals:
                continue
            signals = record.row.signals
            node = record.values.get("node", report.node)
            if callable(signals):
                items = signals(record, node)
            else:
                node_key = node if record.row.per_node else None
                items = [(category, name, node_key, record.values[name])
                         for category, name in signals if name in record.values]
            for category, signal, item_node, value in items:
                self._add(report, record, category, signal, item_node, value)
            if record.row.role == "boot" and record.raw.startswith(("rst:0x", "S2_BENCH ready")):
                boot = {k: v for k, v in self.last.items() if k[1] == "boot"}
                self.last = boot
                self.after_boot = True


# ---------------------------------------------------------------- capture directories
def _manifest_state(directory, manifest_path, report):
    try:
        relative = directory.resolve().relative_to(manifest_path.parent.resolve()).as_posix()
        known = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (ValueError, OSError):
        return "absent"
    states = []
    for name in ("rx.bin", "rx.txt", "request.json"):
        key = relative + "/" + name
        target = directory / name
        if key not in known:
            states.append("absent")
        elif not target.is_file() or hashlib.sha256(target.read_bytes()).hexdigest() != known[key]:
            report.error("raw_hash_mismatch", None, key)
            states.append("mismatch")
        else:
            states.append("match")
    if "mismatch" in states:
        return "mismatch"
    return "match" if set(states) == {"match"} else "absent"


def _pdo_session(directory):
    """session.json of an s2_pdo.py session directory, else None. Such a directory holds a whole plan
    (several records, releases, watches) and no request.json; this checker's record rules describe one
    s2_bench request, so it names the format instead of judging it (backlog S68)."""
    path = directory / "session.json"
    if (directory / "request.json").is_file() or not path.is_file():
        return None
    try:
        session = json.loads(path.read_text(encoding="utf-8"))
    except ValueError:
        return None
    return session if isinstance(session, dict) and session.get("command") == "pdo-session" else None


def _unsupported(directory, data, session, manifest):
    """A parsed but unjudged report: records for session-level boot tracking, no record checks."""
    report = Report(path=str(directory), bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
    report.command = session["command"]
    report.started_utc = session.get("started_utc", "")
    report.records, _ = parse_bytes(data)
    report.kinds.update(record.kind for record in report.records)
    report.warn("unsupported_format", None,
                "s2_pdo.py session directory; check it with scripts/s2_pdo.py analyze")
    report.manifest = _manifest_state(directory, manifest, report)
    report.verdict = "unsupported"
    return report


def replay_capture(directory, expect_operation=None, manifest=MANIFEST):
    """Replay one retained directory read-only. rx.bin is authoritative. An s2_pdo.py session
    directory gets the verdict "unsupported" and no record checks."""
    directory = Path(directory)
    binary, text = directory / "rx.bin", directory / "rx.txt"
    source = binary if binary.is_file() else text
    data = source.read_bytes() if source.is_file() else b""
    session = _pdo_session(directory)
    if session is not None:
        return _unsupported(directory, data, session, manifest)
    request = directory / "request.json"
    meta = json.loads(request.read_text(encoding="utf-8")) if request.is_file() else {}
    report = replay_bytes(data, meta, str(directory), expect_operation)
    if not source.is_file():
        report.error("capture_failed", None, "no rx.bin or rx.txt")
    if binary.is_file() and text.is_file():
        other = text.read_bytes()
        # Older runner versions wrote rx.txt through a CRLF text layer; keep that visible.
        report.rx_txt = ("identical" if other == data else
                         "crlf_only" if other == data.replace(b"\n", b"\r\n")
                         else "differs")
        if report.rx_txt == "differs":
            report.warn("rx_txt_differs", None, "rx.bin is authoritative")
    report.manifest = _manifest_state(directory, manifest, report)
    report.verdict = _verdict(report, report.records)
    return report


def replay_session(directories, manifest=MANIFEST):
    """Replay captures in the given order with one transition log across them."""
    transitions = Transitions()
    reports, problems = [], []
    serials = set()
    operations = {}
    for directory in directories:
        report = replay_capture(directory, manifest=manifest)
        reports.append(report)
        transitions.observe(report)
        if report.serial:
            serials.add(report.serial)
        if any(r.raw.startswith("S2_BENCH ready") for r in report.records):
            operations.clear()  # A new boot restarts firmware operation identities.
        if report.operation is not None:
            key = report.operation
            if key in operations:
                problems.append({"code": "operation_repeated_without_observed_boot",
                                 "captures": [operations[key], report.path]})
            operations[key] = report.path
    if len(serials) > 1:
        problems.append({"code": "mixed_fixture_serials", "serials": sorted(serials)})
    return reports, transitions.entries, problems


def check_image(report, build):
    """Compare a ping capture with a retained s2_flash.py build record; pure function."""
    pongs = [r for r in report.records if r.kind == "PONG" and r.status == "parsed"]
    if len(pongs) != 1:
        return ["expected exactly one PONG, found %d" % len(pongs)]
    values = pongs[0].values
    problems = []
    if "console_baud" in build and values.get("baud") != build["console_baud"]:
        problems.append("baud: image reports %s, build record has %s" % (values.get("baud"), build["console_baud"]))
    elf = build.get("image_sha256", {}).get(build.get("app_elf", "motorcontrol_can_s2_bench.elf"))
    for name, wanted, required in (("base", build.get("base_commit"), True), ("elf", elf, True),
                                   ("target", build.get("target"), False),
                                   ("sdk", build.get("sdk_version"), False)):
        # Records older than s2_flash.py name no target or SDK; a missing fact is
        # not a match, so report it only where the record had to carry it.
        if wanted is None and not required:
            continue
        reported, expected = values[name], str(wanted)
        if name == "sdk":
            # IDF's Git label may include a leading v. Keep dirty/revision suffixes:
            # this compares the recorded image identity, not SDK source eligibility.
            reported = reported.removeprefix("v")
            expected = expected.removeprefix("v")
        if reported != expected:
            problems.append("%s: image reports %s, build record has %s" % (name, values[name], wanted))
    if not values["pinsReady"]:
        problems.append("pinsReady=0: the silent output could not be established")
    return problems


def _write_exclusive(path, content):
    """Never overwrite: a report path is a new artifact, like a capture directory."""
    with Path(path).open("x", encoding="utf-8", newline="\n") as output:
        output.write(content)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", nargs="+", type=Path, help="Capture directories, in session order")
    parser.add_argument("--expect-terminals", type=int, help="Required terminal count for every capture")
    parser.add_argument("--expect-traffic", type=int, help="Required traffic count for every capture")
    parser.add_argument("--require-complete", action="store_true",
                        help="Fail unless every capture holds a complete successful record")
    parser.add_argument("--report", type=Path, help="New JSON file for the full report")
    parser.add_argument("--transitions", type=Path, help="New JSONL file for the transition log")
    args = parser.parse_args(argv)
    for directory in args.captures:
        if not directory.is_dir():
            parser.error("not a capture directory: %s" % directory)
    for path in (args.report, args.transitions):
        if path and path.exists():
            parser.error("output already exists: %s" % path)
    reports, transitions, problems = replay_session(args.captures)
    status = 0
    for report in reports:
        print("%s: %s family=%s node=%s op=%s terminals=%d traffic=%d tail=%d raw_ok=%d typed_ok=%d "
              "failed=%d uncertain=%d width_conflicts=%d unknown=%d malformed=%d manifest=%s" % (
                  report.path, report.verdict, report.family or "-", report.node, report.operation,
                  report.terminals, report.traffic, report.tail, report.raw_uploads_successful,
                  report.typed_successes, len(report.failed), len(report.uncertain),
                  len(report.width_discrepancies), len(report.unknown), len(report.malformed),
                  report.manifest))
        if report.read_refusal:
            print("  read refusal admission=%(admission)s step=%(step)d" % report.read_refusal)
        for item in report.errors:
            print("  error %(code)s line=%(line)s %(detail)s" % item)
        for item in report.warnings:
            print("  warning %(code)s line=%(line)s %(detail)s" % item)
        for item in report.width_discrepancies:
            print("  width %(object)s actual=%(actual)d documented=%(documented)d (%(evidence)s)" % item)
        for item in report.typed_width_failures:
            print("  typed width failure %(object)s wire=%(actual_wire_width)d abort=%(abort)s" % item)
        if report.verdict in ("inconsistent", "incomplete", "unsupported"):
            status = 1
        if args.require_complete and report.verdict != "complete":
            status = 1
        if args.expect_terminals is not None and report.terminals != args.expect_terminals:
            print("  expected %d terminals" % args.expect_terminals)
            status = 1
        if args.expect_traffic is not None and report.traffic != args.expect_traffic:
            print("  expected %d traffic records" % args.expect_traffic)
            status = 1
    for problem in problems:
        print("session %s" % json.dumps(problem))
        status = 1
    print("transitions: %d" % len(transitions))
    if args.report:
        _write_exclusive(args.report, json.dumps(
            {"captures": [r.public() for r in reports], "session": problems,
             "transitions": len(transitions), "time_basis": TIME_BASIS},
            indent=2) + "\n")
    if args.transitions:
        _write_exclusive(args.transitions, "".join(json.dumps(item) + "\n" for item in transitions))
    return status


if __name__ == "__main__":
    raise SystemExit(main())
