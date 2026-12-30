# SPDX-License-Identifier: MIT
"""Fixed CL86-C procedures. The freeze selects observations, never arbitrary commands."""
from dataclasses import asdict, dataclass
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DRIVER = ROOT / "docs/prompts/driver"


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def encoded(value):
    return json.dumps(value, sort_keys=True, allow_nan=False, separators=(",", ":")).encode()


@dataclass(frozen=True)
class Procedure:
    group: str
    name: str
    work: int
    # Ordered, separately admitted instrument actions. Colon separates instrument from request.
    actions: tuple
    observes: str
    needs: tuple = ()
    exclusion: str = ""

    @property
    def package(self):
        return self.group.split("-")[0]


def trial(group, name, work, actions, observes, needs=""):
    return Procedure(group, name, work, tuple(actions.split()), observes, tuple(needs.split()))


def closed(group, name, work, reason):
    return Procedure(group, name, work, (), "", exclusion=reason)


# Stop precedent is scoped to the existing reports and to independent external protection.
# In particular the velocity record and a common pulse cannot bootstrap themselves.
PROCEDURES = (
    trial("P3-route", "baseline", 2, "s2:start s2:readiness-actions s2:limits-snapshot s2:peer-snapshot",
          "identity released"),
    trial("P3-route", "rates", 2,
          "hold:isolate hold:dip125 console:125000 hold:dip250 console:250000 hold:dipBack console:rateBack hold:wireBack",
          "dip_photo identity route_back", "baseline"),
    closed("P3-route", "rate50", 2, "No supported 50 kbit/s selection. discovery and probe_console reject it."),
    trial("P3-route", "address", 2,
          "hold:isolate console:set console:before hold:retire console:requested console:restore "
          "hold:retire console:original pdo:K1 hold:wireBack",
          "dip_photo spare_address identity route_back", "rates"),
    trial("P3-retention", "cold", 3,
          "hold:isolate hold:backup hold:cold console:identify console:scale s2:readiness-actions hold:wireBack",
          "backup power_cycle cold_fields reference_retired", "baseline"),
    trial("P1-stop", "restart-torque", 4, "hold:torque", "torque_mNm stationary", "cold"),
    trial("P3-retention", "two-saves", 4,
          "hold:isolate hold:backup s2:first s2:save s2:original s2:save hold:cold console:scale "
          "s2:readiness-actions hold:wireBack",
          "backup power_cycle cold_fields reference_retired", "address cold"),
    trial("P3-retention", "saved-address", 4,
          "hold:isolate hold:backup console:set s2:save hold:cold hold:retire console:requested console:restore "
          "s2:save-return hold:cold hold:retire console:original pdo:K1 s2:readiness-actions hold:wireBack",
          "dip_photo spare_address backup power_cycle cold_fields reference_retired", "address cold"),
    closed("P3-retention", "factory", 3, "Retain 489 and recovery 517–530 only. No factory reset or repeated save."),
    trial("P3-heartbeat", "cadence", 6, "hold:cadence", "heartbeat_us", "baseline"),
    closed("P3-heartbeat", "change-period", 6, "S56. No reviewed return to zero. Retain 244–247 and 870/934."),
    trial("P1-stop", "stop-proof", 4, "hold:stop-proof", "cutoff_test stop_precedent", "baseline"),
    trial("P1-enable", "released-mode", 3, "s2:mode3 s2:mode1", "display released", "baseline"),
    trial("P1-enable", "words", 3, "s2:enable s2:motor-release", "word_positions displacement_um", "stop-proof"),
    trial("P1-release", "seven", 3, "s2:cancel", "word_positions guard_terminal", "stop-proof"),
    # The independent idle observation consumes the halted start. Do not enable to obtain it.
    trial("P1-stop", "halt", 4, "s2:mode3 s2:halt hold:enabled-idle s2:halt-release s2:mode1",
          "brake_um stopped_us stationary enabled_idle", "stop-proof"),
    trial("P1-release", "idle", 3, "hold:idle-review", "enabled_idle released", "halt"),
    trial("P1-stop", "quick", 4, "s2:mode3 s2:quick hold:torque s2:mode1",
          "brake_um stopped_us stationary torque_mNm", "stop-proof"),
    trial("P2-travel", "absolute", 4, "s2:enable s2:absolute", "travel_um direction endpoint scale", "words quick"),
    trial("P2-travel", "relative", 4, "s2:enable s2:relative", "travel_um direction endpoint scale", "words quick"),
    trial("P2-velocity", "bounded", 4, "s2:mode3 s2:velocity s2:mode1",
          "travel_um direction speed_mrpm stopped_us", "quick"),
    closed("P2-velocity", "forward-record", 2, "019/025 lack independent shaft and loop proof. No record admission or reverse qualification."),
    trial("P2-change", "replacement", 5, "s2:enable s2:replace", "trajectory endpoint replacement", "absolute"),
    trial("P2-change", "ramp", 5,
          "hold:isolate hold:backup s2:enable s2:ramp console:parameters hold:cold console:identify "
          "console:parameters s2:readiness-actions hold:wireBack",
          "trajectory ramp_ms readback", "absolute cold"),
    trial("P5-fault", "natural", 3, "hold:incident s2:clear-alarm", "emcy led fault_before fault_after stationary", "baseline"),
    trial("P5-counter", "counter", 2, "s2:counter-zero", "coordinate_before stationary reference_retired", "baseline"),
    trial("P5-loss", "loss", 4, "hold:interrupt hold:reconnect hold:retire console:identify s2:limits-snapshot",
          "peer_frames wire_order identity stale_refused reference_retired", "baseline"),
    trial("P4-maps", "maps", 1, "pdo:K1 pdo:K2", "peer_ids mapping_words", "baseline"),
    trial("P4-maps", "timer", 1, "hold:isolate pdo:E1,100 console:operational hold:timer "
          "console:preop pdo:E1,0 pdo:K1 hold:wireBack",
          "tpdo_interval_us mapping_words", "maps"),
    trial("P4-maps", "changed-id", 1,
          "hold:isolate console:change-id console:operational console:receiver console:preop "
          "console:return-id hold:cold pdo:K1 hold:wireBack",
          "peer_ids retirement receiver_us mapping_words", "maps cold"),
    trial("P4-sync", "shutdown", 2,
          "hold:isolate console:shutdown-map console:operational console:shutdown10 console:preop "
          "hold:cold pdo:K1 hold:wireBack", "sync_gaps_us wire_order disarmed mapping_words", "maps cold"),
    closed("P4-sync", "common", 3, "Q27/Q28. No proved latching, replacement or withdrawal on both drives. Refuse 001F and cyclic updates."),
    trial("P4-group-stop", "pair", 5, "pdo:K1 pdo:K2 s2:enable s2:peer-enable pair:fast",
          "stop_times_us wire_skew_us peer_outcome", "maps absolute quick"),
    closed("P4-group-stop", "shared", 5, "M16. Per-axis quick stops cannot qualify a shared quick-stop frame."),
    trial("P6-inputs", "inputs", 1, "s2:limits-snapshot s2:peer-snapshot", "dicom_mv assignments wiring", "cold"),
    *(trial("P6-inputs", "di%d" % di, 1,
            "hold:open s2:limits-snapshot s2:di%d s2:limits-snapshot hold:wireBack" % di,
            "dicom_mv assignments open_terminals effective raw stationary", prior)
      for di, prior in ((1, "inputs"), (2, "di1"), (0, "di2"))),
    trial("P6-inputs", "switches", 2, "hold:connected s2:limits-snapshot hold:broken s2:limits-snapshot hold:wireBack",
          "dicom_mv edges direction stationary", "inputs"),
    *(closed("P6-inputs", "wired-stop%d" % function, 2,
             "Function %d needs its own established wiring, latch and recovery evidence. "
             "O2 never changes an assignment or authorizes a moving test." % function)
      for function in (5, 6)),
    *(closed("P6-home", "home%d" % method, 3,
             "Mode 6 enable, Q14 setup/offset and Q11 return unqualified. Missing " + reason)
      for method, reason in ((17, "negative limit reversal"), (18, "positive limit reversal"),
                             (24, "bounded origin window"), (29, "active origin before departure"))),
    trial("P6-limits", "limits", 2, "s2:limits-snapshot hold:bounds", "end_protection coordinates sign", "switches"),
    closed("P6-limits", "retreat", 2, "No independent first awayStartQualified witness. Held starts, B4 crossing and assertion in motion stay inhibited."),
    closed("P6-limits", "enforcement", 4, "Q05. Neither home/selector order supplies a bound reference and reversible window."),
    trial("P6-outputs", "levels", 5, "hold:loads s2:readiness-io s2:readiness-tuning hold:wireBack",
          "docom_mv levels_mv filter_us ratings", "inputs"),
    closed("P6-outputs", "output-writes", 5, "Conflicting Y1/Y2, polarity and 60FE mask. No filter or tuning write bounds."),
    trial("P8-consumer", "bindings", 2,
          "s2:limits-snapshot s2:peer-snapshot hold:handover installed:start installed:both",
          "identity settings peer_frames service_gap_us", "baseline maps"),
    closed("P8-consumer", "installed-motion", 2, "No qualified position and velocity records or board interlock on the passive installed image. Separate mode cases only in the installed regression."),
    trial("P8-interruption", "interruption", 3,
          "hold:interrupt installed:peer hold:reconnect hold:retire installed:both",
          "identity stale_refused reference_retired peer_frames service_gap_us", "bindings"),
)


def inventory(cases):
    owner = {t["id"]: c for c in cases for t in c["trials"]}
    require(set(owner) == {p.group for p in PROCEDURES}, "trial groups differ from SEQUENCE.json")
    rows = []
    hashes = {c["file"]: digest((DRIVER / c["file"]).read_bytes()) for c in cases}
    for p in PROCEDURES:
        case = owner[p.group]
        require(p.package == case["legacy_id"], "package mismatch")
        rows.append(dict(asdict(p), source=case["file"] + " Work " + str(p.work),
                         source_sha256=hashes[case["file"]], report="docs/reports/" + p.package + ".md"))
    return rows


def order(selected):
    known = {p.name: p for p in PROCEDURES}
    require(type(selected) is list and set(selected) == set(known), "every procedure requires a disposition")
    require(len(selected) == len(set(selected)) == len(PROCEDURES), "duplicate procedure")
    require(selected == list(known), "procedure order changed, possible dependency cycle or early handover")
    complete = set()
    for name in selected:
        p = known[name]
        require(set(p.needs) <= complete, "unresolved dependency or cycle at " + name)
        complete.add(name)
    return [known[name] for name in selected]
