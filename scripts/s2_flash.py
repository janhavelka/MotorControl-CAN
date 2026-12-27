#!/usr/bin/env python3
"""Reproducible build and upload of one reviewed S2 application, with a retained record.

Exactly one mode is required, so nothing flashes by default:

  --dry-run           Print the plan from files only. Runs no process and neither
                      enumerates nor opens a port. It is not a build or an upload.
  --build-only        Build and validate; never touches a port.
  --flash             Build, validate, check USB and target identity, write once.
  --reset             Check USB and target identity only: esptool read_mac, whose
                      hard reset restarts the MCU once. No build and no write.
  --check-ping DIR    Offline: compare an s2_bench.py ping capture with --artifact
                      (s2-bench records only).

--flash and --reset restart the MCU. The reset guard checks that both axes are released
and still (rule 4 in the build record). Supply --released-evidence CAPTURE1 CAPTURE2
with one retained s2_bench.py read of each node on the recorded fixture (motion-readiness1/2, or the read-only
trials readiness-actions, readiness-history, readiness-io, readiness-tuning and limits-snapshot)
that replays complete or as a consistent failure record, with no MCU restart in the metadata or raw bytes. Every
successful 6041 read must have bits 1 and 2 (switched on, operation enabled) clear and every 2100
read bit 4 (released) set; every 606C read must be 0 and every 6064 read the same value. Each read
must have ended at most EVIDENCE_MAX_AGE_S (120 s) before the check, which runs when the tool
starts and again immediately before read_mac, the first reset this tool causes. A long build can
therefore end in reset_guard_refused with nothing reset or written; read both nodes again and
repeat, and the warm build is quick. --owner-attended TEXT replaces the evidence only with the
owner's own written statement that they are at the bench and accept this restart; TEXT is stored
verbatim. build.json "reset_guard" records the basis and both checks.

After the restart of the s2-bench image (--flash, or --reset of a running bench image) the tool opens
the port at once at --baud, the built image's console rate or for --reset the running image's (old
115200 images need --baud 115200), with DTR and RTS deasserted as s2_bench.py does, so the open resets
nothing. It reads until one complete "S2_BENCH ready" line and then BOOT_QUIET_S (1 s) without a byte,
within BOOT_LIMIT_S (10 s) of opening and BOOT_SETTLE_S (5 s) of the banner. boot.bin keeps the bytes;
build.json "boot" keeps the banner, the printed reset reasons, the byte count and hash. No banner, a
second banner, a banner naming another rate or output that never pauses ends as boot_unverified, a
failure, and nothing is retried. Reading this boot here leaves the next s2_bench.py open without it, so
that runner still reports any later restart as unrequested. A shared image is not read: its own runner
needs its boot lines (s2_smoke.py) or resets it (s2_console.py --reset-en).

--app selects one reviewed application; nothing else can be built or written:

  s2-bench               examples/s2_bench, the special bench image. The default: the
                         build command, write and ping check it had before --app, plus
                         the identity checks below.
  probe-idf-optak-smoke  examples/probe_idf, the shared image with the OPTAK S2
                         board configuration and the test-only smoke hook, configured
                         exactly as check_firmware.py --target idf-s2-optak:
                         sdkconfig.defaults (and its .esp32s2 file), sdkconfig.optak_s2,
                         sdkconfig.optak_s2_smoke. Verify it afterwards with s2_smoke.py.
  probe-idf-optak-console
                         examples/probe_idf with the same OPTAK S2 board configuration
                         and no smoke hook, so UART0 carries the shared console. Configured
                         exactly as check_firmware.py --target idf-s2-optak-console:
                         sdkconfig.defaults (and its .esp32s2 file), sdkconfig.optak_s2.
                         Exercise it afterwards with s2_console.py.

Before any write the outputs must be the selected application: project name and path,
the defaults files IDF applied, target, application ELF/BIN names and the only ELF in
the build directory, the reviewed layout (bootloader 0x1000, partition table 0x8000,
application 0x10000, dio/80m/4MB) in both flash_args and flasher_args.json, chip IDs,
the ELF hash inside the image and sdkconfig without drift from those defaults. A shared
image must also carry every value its gate requires (the board values; the smoke values,
or for the console image the smoke hook not set and its options absent), have compiled
exactly the gate's inputs (FirmwareSmoke.cpp only for the smoke image) with the
xtensa-esp32s2 compiler and nothing from examples/s2_bench, and embed HEAD in its
project version.

The recorded fixture is checked, never assumed. A failed step is retained and is
not retried. This tool never erases all flash, changes eFuses, downloads a vendor
executable or upgrades a toolchain, and it does not make the running image a
qualified one: verify it afterwards with s2_bench.py ping and --check-ping, for the
smoke image with s2_smoke.py, and for the console image with s2_console.py.
"""

import argparse
from console_baud import DEFAULT_BAUD, add_baud
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

from check_firmware import (BENCH_PROJECT, SHARED_IDF, SHARED_IDF_BUILDS, check_compiler, check_inputs,
                            firmware_inventory, sdk_environment)
from check_firmware import check_sdkconfig as check_resolved_sdkconfig
from s2_bench import RESTART_OUTPUT, RESET_REASON, RealBackend
from s2_evidence import check_image, replay_bytes, replay_capture
from verify import Runner, VerificationFailure


ROOT = Path(__file__).resolve().parents[1]
TARGET = "esp32s2"
# The reviewed applications. "defaults" None keeps IDF's own lookup of the project's
# sdkconfig.defaults and the bench build command exactly as it was; "gate" names the
# check_firmware.py build whose configuration, inputs and values an image must match;
# "verify" names the separate runner that checks the running image.
APPS = {
    "s2-bench": {"project": BENCH_PROJECT, "name": "motorcontrol_can_s2_bench", "defaults": None,
                 "gate": None, "build_dir": ".build/s2-bench-live", "label": "s2",
                 "verify": "s2_bench.py ping + s2_flash.py --check-ping"},
    "probe-idf-optak-smoke": {"project": SHARED_IDF, "name": "motorcontrol_can_probe",
                              "defaults": SHARED_IDF_BUILDS["idf-s2-optak"]["defaults"], "gate": "idf-s2-optak",
                              "build_dir": ".build/s2-smoke-live", "label": "s2-smoke", "verify": "s2_smoke.py"},
    "probe-idf-optak-console": {"project": SHARED_IDF, "name": "motorcontrol_can_probe",
                                "defaults": SHARED_IDF_BUILDS["idf-s2-optak-console"]["defaults"],
                                "gate": "idf-s2-optak-console", "build_dir": ".build/s2-console-live",
                                "label": "s2-console", "verify": "s2_console.py"},
}
DEFAULT_APP = "s2-bench"
PROJECT = ROOT / APPS[DEFAULT_APP]["project"]
APP = APPS[DEFAULT_APP]["name"]
ESP32S2_CHIP_ID = 2  # esptool/IDF image header chip id.
FLASH_BAUD = 115200  # ROM programmer rate measured on this fixture, independent of application UART0.

# Recorded facts from docs/hardware_bench.md and the retained flash logs; a changed
# fixture needs a reviewed new record here, not a command-line override.
FIXTURE = {"port": "COM15", "usb_serial": "94A990398B40", "vid": 0x303A, "pid": 0x1002,
           "chip_prefix": "ESP32-S2", "mac": "dc:b4:d9:b5:a6:ce", "flash_size": "4MB"}
PINS = {"idf": "v5.5.5"}
# Retained fixture uploads used 4.12.0. The side-by-side SDK5.5.5 install uses 4.13.0;
# both satisfy that SDK's esptool~=4.12 constraint. Nothing installs or upgrades either tool.
ESPTOOL_VERSIONS = ("4.12.0", "4.13.0")

def flash_layout(app=DEFAULT_APP):
    """The reviewed offsets; flash_args and flasher_args.json must both state exactly these."""
    return {0x1000: "bootloader/bootloader.bin",
            0x8000: "partition_table/partition-table.bin",
            0x10000: APPS[app]["name"] + ".bin"}


FLASH_LAYOUT = flash_layout()
FLASH_OPTIONS = {"--flash_mode": {"dio"}, "--flash_freq": {"80m"}, "--flash_size": {"4MB"}}
# flasher_args.json names the same three images as parts with an offset and a file.
FLASHER_PARTS = {"bootloader": 0x1000, "partition-table": 0x8000, "app": 0x10000}
FLASH_BYTES = 4 * 1024 * 1024
ELF_HASH_OFFSET = 0xB0  # esp_app_desc_t.app_elf_sha256 inside the application image.

ESPTOOL_VERBS = {"read_mac", "write_flash"}  # Everything else is refused.
ESPTOOL_FORBIDDEN = ("erase", "efuse", "burn", "encrypt", "force", "merge", "--no-stub")
IDF_ACTIONS = ("reconfigure", "build")  # reconfigure refreshes the embedded Git revision.
SOURCE_DIRS = ("include", "src", "adapters", "examples", "experiments/canopen_service_fit")
SOURCE_SUFFIXES = {".h", ".hpp", ".c", ".cc", ".cpp", ".json", ".txt", ".cmake", ".defaults", ".in"}


class FlashError(RuntimeError):
    """A refused or failed step. status names it in the retained record."""

    def __init__(self, message, status="refused"):
        super().__init__(message)
        self.status = status


# ---------------------------------------------------------------- rule 4: released and still
# Keep the historical label in build.json for comparison with earlier captures.
RULE_4 = "docs/prompts/COMMON.md rule 4: reset or flash the MCU only with both axes released and still"
# The age limit of each read, checked when the tool starts and again immediately before read_mac.
EVIDENCE_MAX_AGE_S = 120
# s2_bench.py captures that read 6041, 2100, 6064 and 606C of one node and write nothing. The value is
# the node a single-byte command reads; None takes it from the trial's own --node.
EVIDENCE_COMMANDS = {"motion-readiness1": 1, "motion-readiness2": 2, "readiness-actions": None,
                     "readiness-history": None, "readiness-io": None, "readiness-tuning": None,
                     "limits-snapshot": None}
# (index, subindex): size, as the read plans in s2_evidence.py name them. 6064 and 606C are INTEGER32.
EVIDENCE_OBJECTS = {(0x6041, 0): 2, (0x2100, 0): 2, (0x6064, 0): 4, (0x606C, 0): 4}
STATUS_SWITCHED_ON_OR_ENABLED = 0x0006  # 6041 bits 1 and 2.
MONITOR_RELEASED = 0x0010  # 2100 bit 4: set released, clear enabled (profiles/lichuan_c/State.h).


def utc_now():
    return datetime.now(timezone.utc)


def read_released_evidence(directory):
    """One retained s2_bench.py read of one node, checked for rule 4: (record entry, end time)."""
    directory = Path(directory)
    try:
        meta = json.loads((directory / "request.json").read_text(encoding="utf-8"))
        raw = (directory / "rx.bin").read_bytes()
        ended = datetime.fromisoformat(meta["ended_utc"])
    except (OSError, ValueError, KeyError, TypeError) as error:
        raise FlashError("released evidence %s is unreadable: %s" % (directory, error)) from error
    command = meta.get("command")
    if command not in EVIDENCE_COMMANDS:
        raise FlashError("released evidence %s is %r, not one of %s" % (
            directory, command, ", ".join(sorted(EVIDENCE_COMMANDS))))
    node = EVIDENCE_COMMANDS[command] or meta.get("node")
    problems = []
    if ended.tzinfo is None:
        problems.append("ended_utc names no time zone")
    if meta.get("serial") != FIXTURE["usb_serial"]:
        problems.append("USB serial %s is not the recorded fixture's" % meta.get("serial"))
    if meta.get("status") != "captured":
        problems.append("status %s" % meta.get("status"))
    if meta.get("reset") is not False:
        problems.append("expected reset=false for a read without a reset")
    if meta.get("unrequested_restart", False) is not False:
        problems.append("the MCU restarted during the read")
    if EVIDENCE_COMMANDS[command] is None and meta.get("reason") != "ended":
        problems.append("trial reason %s" % meta.get("reason"))
    if EVIDENCE_COMMANDS[command] is not None and meta.get("reply_status") != 0:
        problems.append("reply status %s" % meta.get("reply_status"))
    # Replay the same bytes and metadata checked here, even if the directory changes.
    report = replay_bytes(raw, meta, str(directory))
    if RESTART_OUTPUT.search(raw) or any(record.role == "boot" for record in report.records):
        problems.append("boot output in rx.bin")
    if report.verdict not in ("complete", "failed-evidence") or report.node != node:
        problems.append("replays %s for node %s" % (report.verdict, report.node))
    if problems:
        raise FlashError("released evidence %s is no usable read of node %s: %s" % (
            directory, node, "; ".join(problems)))
    reads = {key: [] for key in EVIDENCE_OBJECTS}
    for record in report.records:
        if record.kind != "RESULT" or record.status != "parsed":
            continue
        key, size = tuple(record.values["object"]), record.values["size"]
        if key in reads and not record.values["outcome"] and not record.values.get("dir") and \
                size == EVIDENCE_OBJECTS[key]:
            reads[key].append(int.from_bytes(bytes.fromhex(record.values["data"])[:size], "little",
                                             signed=size == 4))
    missing = ["%04X:%02X" % key for key, values in reads.items() if not values]
    if missing:
        raise FlashError("released evidence %s has no successful read of %s" % (directory, ", ".join(missing)))
    status, monitor, position, velocity = (reads[key] for key in EVIDENCE_OBJECTS)
    entry = {"capture": str(directory), "command": command, "node": node, "ended_utc": meta["ended_utc"],
             "rx_sha256": report.sha256, "verdict": report.verdict,
             "6041": ["0x%04X" % value for value in status], "2100": ["0x%04X" % value for value in monitor],
             "6064": position, "606C": velocity,
             "released": all(not value & STATUS_SWITCHED_ON_OR_ENABLED for value in status) and
                         all(value & MONITOR_RELEASED for value in monitor),
             "still": all(value == 0 for value in velocity) and len(set(position)) == 1}
    if not entry["released"]:
        raise FlashError("node %s is not released in %s: 6041 %s, 2100 %s; rule 4 needs 6041 bits 1 and 2 clear "
                         "and 2100 bit 4 set in every read" % (node, directory, entry["6041"], entry["2100"]))
    if not entry["still"]:
        raise FlashError("node %s is not still in %s: 606C %s, 6064 %s; rule 4 needs 606C 0 and 6064 unchanged "
                         "in every read" % (node, directory, velocity, position))
    return entry, ended


def check_released_evidence(directories, now=None):
    """Both nodes released and still, each read ending at most EVIDENCE_MAX_AGE_S before now."""
    now = now or utc_now()
    nodes = {}
    for directory in directories:
        entry, ended = read_released_evidence(directory)
        entry["age_s"] = (now - ended).total_seconds()
        if entry["node"] in nodes:
            raise FlashError("two captures read node %s; rule 4 needs one read of node 1 and one of node 2" %
                             entry["node"])
        if not 0 <= entry["age_s"] <= EVIDENCE_MAX_AGE_S:
            age = ("%.6f" % entry["age_s"]).rstrip("0").rstrip(".")
            raise FlashError("the node %s read in %s ended %s s ago, outside 0..%d s; read both nodes again" % (
                entry["node"], directory, age, EVIDENCE_MAX_AGE_S))
        nodes[entry["node"]] = entry
    if set(nodes) != {1, 2}:
        raise FlashError("released evidence reads nodes %s; rule 4 needs nodes 1 and 2" % sorted(nodes, key=str))
    return {"checked_utc": now.isoformat(), "nodes": [nodes[1], nodes[2]]}


def reset_guard(evidence, statement):
    """The rule 4 basis checked before anything is built or reset: the evidence, or the owner's statement."""
    if statement is not None:
        return {"rule": RULE_4, "basis": "owner_attended", "statement": statement}
    return {"rule": RULE_4, "basis": "released_evidence", "max_age_s": EVIDENCE_MAX_AGE_S,
            "at_start": check_released_evidence(evidence)}


# ---------------------------------------------------------------- the boot after this tool's restart
# The bench image's first line after every boot (examples/s2_bench/main/main.cpp, every revision since
# 937c656f) names its console rate; from b6577bb3 on, "MCU reset reason=<name> raw=<n>" follows it.
BOOT_BANNER = b"S2_BENCH ready"
BOOT_BANNER_RATE = re.compile(rb"S2_BENCH ready; UART([0-9]+);")
# Host bounds that end the wait, no firmware timing claim: the banner line (after the ROM's and the
# bootloader's output) within BOOT_LIMIT_S of opening, then BOOT_QUIET_S without a byte within
# BOOT_SETTLE_S of the banner. On 2026-12-05 (.build/c1205) opens 135..220 ms after an esptool hard reset
# received that boot's output; opens 3.2..4 s after a reset or upload received none, so the port is
# opened at once.
BOOT_LIMIT_S = 10.0
BOOT_QUIET_S = 1.0
BOOT_SETTLE_S = 5.0
BOOT_CAPTURE_LIMIT = 1 << 16
BOOT_LINES_KEPT = 4


def open_console(port, baud):
    """The application UART opened as s2_bench.py opens it: DTR and RTS deasserted first, so no reset."""
    return RealBackend().open(port, baud)


def monotonic():
    return time.monotonic()


def read_boot(console):
    """Bytes until one complete banner line and then BOOT_QUIET_S of silence: (bytes, problem or None)."""
    data = bytearray()
    opened = last = monotonic()
    banner_at = None
    while True:
        chunk = console.read(min(max(console.in_waiting, 1), 4096))
        now = monotonic()
        if chunk:
            data.extend(chunk)
            last = now
            if len(data) > BOOT_CAPTURE_LIMIT:
                return data, "boot output exceeded %d bytes" % BOOT_CAPTURE_LIMIT
        start = data.rfind(BOOT_BANNER)
        complete = start >= 0 and b"\n" in data[start:]
        if complete and banner_at is None:
            banner_at = now
        if complete and now - last >= BOOT_QUIET_S:
            return data, None
        if banner_at is None and now - opened >= BOOT_LIMIT_S:
            return data, "no complete %s line within %.0f s of opening" % (BOOT_BANNER.decode("ascii"), BOOT_LIMIT_S)
        if banner_at is not None and now - banner_at >= BOOT_SETTLE_S:
            return data, "output did not pause for %.1f s within %.0f s of the banner" % (BOOT_QUIET_S, BOOT_SETTLE_S)


def boot_facts(data, baud):
    """What the boot output shows: banner lines, their rate and the printed reset reasons. Observation only."""
    data = bytes(data)
    starts = [match.start() for match in re.finditer(re.escape(BOOT_BANNER), data)]
    banners = [data[start:].split(b"\n", 1)[0].rstrip(b"\r").decode("ascii", errors="backslashreplace")
               for start in starts]
    rates = [int(match[1]) for match in BOOT_BANNER_RATE.finditer(data)]
    return {"baud": baud, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(), "file": "boot.bin",
            "banner_count": len(starts), "banners": banners[:BOOT_LINES_KEPT], "banner_rates": rates[:BOOT_LINES_KEPT],
            "reset_reasons": [{"reason": match[1].decode("ascii"), "raw": int(match[2])}
                              for match in RESET_REASON.finditer(data)][:BOOT_LINES_KEPT],
            "quiet_s": BOOT_QUIET_S, "limit_s": BOOT_LIMIT_S, "settle_s": BOOT_SETTLE_S}


# ---------------------------------------------------------------- application selection
def project_dir(app):
    return ROOT / APPS[app]["project"]


def applied_defaults(app):
    """The defaults files IDF is given, in order, as project_description.json lists them."""
    return [project_dir(app) / name for name in (APPS[app]["defaults"] or ("sdkconfig.defaults",))]


def defaults_in_order(app):
    """Each listed file, then its .<target> file when present (IDF kconfig.cmake); later wins."""
    files = []
    for path in applied_defaults(app):
        files.append(path)
        variant = Path(str(path) + "." + TARGET)
        if variant.is_file():
            files.append(variant)
    return files


def _relative(path):
    path = Path(path)
    try:
        return path.resolve().relative_to(ROOT).as_posix()
    except ValueError:
        return path.as_posix()


def _same_path(text, path):
    if not isinstance(text, str) or not text:
        return False
    return os.path.normcase(str(Path(text).resolve())) == os.path.normcase(str(Path(path).resolve()))


def app_record(app):
    """The selection as the retained record states it."""
    spec = APPS[app]
    return {"name": app, "project": spec["project"], "project_name": spec["name"],
            "defaults": [_relative(path) for path in defaults_in_order(app)], "gate": spec["gate"],
            "flash_layout": {"0x%x" % offset: name for offset, name in sorted(flash_layout(app).items())},
            "verify": spec["verify"]}


def check_build_dir(build, app):
    """Refuse, before building, a directory that a different project configured."""
    description = Path(build) / "project_description.json"
    if not description.is_file():
        return
    try:
        facts = json.loads(description.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise FlashError("existing %s is unreadable: %s" % (description, error)) from error
    if facts.get("project_name") != APPS[app]["name"] or not _same_path(facts.get("project_path"), project_dir(app)):
        raise FlashError("build directory %s holds project %s from %s, not %s from %s; use another --build-dir" % (
            build, facts.get("project_name"), facts.get("project_path"), APPS[app]["name"], APPS[app]["project"]))
    # The smoke and console images share one project. A reused sdkconfig keeps the values of the
    # defaults it was first configured with, so another app's directory is refused before building.
    listed = facts.get("config_defaults")
    listed = listed.split(";") if isinstance(listed, str) and listed else []
    wanted = applied_defaults(app)
    if listed and (len(listed) != len(wanted) or not all(_same_path(a, b) for a, b in zip(listed, wanted))):
        raise FlashError("build directory %s was configured with defaults %s, not %s; use another --build-dir" % (
            build, ";".join(_relative(path) for path in listed), ";".join(_relative(path) for path in wanted)))


# ---------------------------------------------------------------- tool discovery
def _resolve(explicit, *installed):
    """A named path must exist: never quietly replace it with a guessed install."""
    if explicit:
        return Path(explicit) if Path(explicit).exists() else None
    for candidate in installed:
        if candidate and Path(candidate).exists():
            return Path(candidate)
    return None


def discover_tools(args, environ=os.environ):
    """Locate installed tools from arguments, environment, then known local installs.

    Reads the filesystem only. The MotorControl-RS paths are this machine's borrowed
    install, and every result is reported so a moved or missing tool is visible.
    """
    home = Path(environ.get("USERPROFILE", environ.get("HOME", "~")))
    core = environ.get("PLATFORMIO_CORE_DIR")
    sibling = ROOT.parent / "MotorControl-RS/build/p25"
    idf = _resolve(args.idf_path or environ.get("IDF_PATH"),
                   Path(core) / "packages/framework-espidf" if core else None,
                   "C:/pio/packages/framework-espidf", home / ".platformio/packages/framework-espidf")
    python = _resolve(args.idf_python or environ.get("IDF_PYTHON"),
                      sibling / "idf-python/Scripts/python.exe", sibling / "idf-python/bin/python")
    tools_path = _resolve(args.idf_tools_path or environ.get("IDF_TOOLS_PATH"), sibling / "idf-tools")
    search = []
    if idf:
        packages = idf.parent
        search = [str(p) for p in (packages / "toolchain-xtensa-esp-elf/bin", packages / "tool-cmake/bin",
                                   packages / "tool-ninja") if p.is_dir()]
    path = os.pathsep.join(search + [environ.get("PATH", "")])
    found = {"idf": idf, "idf_python": python, "idf_tools_path": tools_path}
    for name, executable in (("compiler", "xtensa-esp32s2-elf-gcc"), ("cmake", "cmake"),
                             ("ninja", "ninja")):
        location = shutil.which(executable, path=path)
        found[name] = Path(location) if location else None
    return {"paths": found, "path_prepend": search,
            "missing": sorted(name for name, value in found.items() if value is None)}


def tool_environment(tools):
    """Environment updates for child processes; IDF itself refuses an MSYS shell."""
    return {"IDF_PATH": str(tools["paths"]["idf"]),
            "IDF_TOOLS_PATH": str(tools["paths"]["idf_tools_path"]),
            "IDF_PYTHON_ENV_PATH": str(Path(os.path.abspath(tools["paths"]["idf_python"])).parent.parent),
            # No managed-component download can happen during a reproducible build.
            "IDF_COMPONENT_MANAGER": "0",
            "PATH": os.pathsep.join(tools["path_prepend"] + [os.environ.get("PATH", "")])}


def recommended_compiler(idf):
    """The toolchain version this SDK declares, from its own tools.json."""
    tools = json.loads((Path(idf) / "tools/tools.json").read_text(encoding="utf-8"))["tools"]
    for tool in tools:
        if tool["name"] == "xtensa-esp-elf":
            for version in tool["versions"]:
                if version.get("status") == "recommended":
                    return version["name"]
    raise FlashError("SDK tools.json names no recommended xtensa-esp-elf version", "unavailable")


# ---------------------------------------------------------------- command guards
def build_command(tools, build, app=DEFAULT_APP, baud=DEFAULT_BAUD):
    command = [str(tools["paths"]["idf_python"]), str(Path(tools["paths"]["idf"]) / "tools/idf.py"),
               "-C", str(project_dir(app)), "-B", str(build), "-DIDF_TARGET=" + TARGET, "-DMOTORCONTROLCAN_CONSOLE_BAUD=" + str(baud),
               "-DSDKCONFIG=" + (Path(build) / "sdkconfig").as_posix()]
    if APPS[app]["defaults"]:
        # The gate's own argument (check_firmware.shared_idf_build), so the image is that build.
        command.append("-DSDKCONFIG_DEFAULTS=" + ";".join(path.as_posix() for path in applied_defaults(app)))
    return command + list(IDF_ACTIONS)


def esptool_command(tools, port, verb, *arguments, after="hard_reset"):
    command = [str(tools["paths"]["idf_python"]), "-m", "esptool", "--chip", TARGET, "--port", port,
               "--baud", str(FLASH_BAUD), "--before", "default_reset", "--after", after, verb, *arguments]
    assert_safe_esptool(command)
    return command


def assert_safe_esptool(command):
    """Last check before any esptool process: only reading the MAC or writing the image."""
    # Only arguments count: an install path may legitimately contain these words.
    text = [str(part).lower() for part in command]
    text = text[text.index("esptool"):] if "esptool" in text else text
    if not ESPTOOL_VERBS.intersection(text):
        raise FlashError("esptool command has no permitted verb: %s" % command)
    if any(word in part for part in text for word in ESPTOOL_FORBIDDEN):
        raise FlashError("forbidden esptool argument in: %s" % command)
    if len(ESPTOOL_VERBS.intersection(text)) != 1:
        raise FlashError("esptool command names several verbs: %s" % command)


def execute(command, cwd, log, env=None, timeout=600):
    """Run one process once, retaining combined output. Returns (returncode, output)."""
    try:
        result = subprocess.run([str(part) for part in command], cwd=cwd, env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True, errors="replace",
                                timeout=timeout, check=False)
        code, output = result.returncode, result.stdout
    except subprocess.TimeoutExpired as error:
        partial = error.stdout or ""
        partial = partial.decode("utf-8", errors="replace") if isinstance(partial, bytes) else partial
        code, output = None, partial + "\nCommand exceeded %d seconds\n" % timeout
    except OSError as error:
        code, output = None, str(error) + "\n"
    Path(log).write_text(output, encoding="utf-8", newline="\n")
    return code, output


# ---------------------------------------------------------------- USB identity
def comports():
    """Enumerate USB serial devices. Enumeration opens nothing; dry run never calls it."""
    from serial.tools import list_ports
    return list_ports.comports()


def check_usb(port, serial_number, ports):
    """Require the recorded probe, uniquely, on the requested port."""
    if serial_number != FIXTURE["usb_serial"]:
        raise FlashError("USB serial %s is not the recorded fixture %s" % (serial_number, FIXTURE["usb_serial"]))
    named = [p for p in ports if p.device.lower() == port.lower()]
    if len(named) != 1:
        raise FlashError("port %s is not uniquely present" % port)
    item = named[0]
    if item.serial_number != serial_number or (item.vid, item.pid) != (FIXTURE["vid"], FIXTURE["pid"]):
        raise FlashError("port %s is %s %s:%s, not the recorded ESP-Prog2" % (
            port, item.serial_number, item.vid, item.pid))
    same = [p.device for p in ports if p.serial_number == serial_number]
    if len(same) != 1:
        raise FlashError("USB serial %s appears on several ports: %s" % (serial_number, same))
    return {"port": item.device, "usb_serial": item.serial_number,
            "vid_pid": "%04X:%04X" % (item.vid, item.pid), "description": getattr(item, "description", "")}


def parse_esptool_version(header):
    """Accept one exact reviewed esptool header, never a version substring or prefix."""
    match = re.fullmatch(r"esptool\.py v([0-9]+\.[0-9]+\.[0-9]+)", header.strip())
    if not match or match.group(1) not in ESPTOOL_VERSIONS:
        raise FlashError("esptool header %r is outside the reviewed versions %s" %
                         (header, ", ".join(ESPTOOL_VERSIONS)), "unavailable")
    return match.group(1)


def parse_target(output):
    """Target facts printed by esptool; absent facts stay absent."""
    chip = re.search(r"^Chip is (.+)$", output, re.M)
    mac = re.search(r"^MAC: ([0-9a-fA-F:]{17})\s*$", output, re.M)
    size = re.search(r"^Detected flash size: (\S+)", output, re.M)
    version = re.search(r"^esptool\.py v[^\r\n]*", output, re.M)
    return {"chip": chip.group(1).strip() if chip else None, "mac": mac.group(1).lower() if mac else None,
            "flash_size": size.group(1) if size else None,
            "esptool": parse_esptool_version(version.group(0)) if version else None}


def check_target(facts):
    """The probe identity above says nothing about the board wired behind it."""
    if not facts["chip"] or not facts["chip"].startswith(FIXTURE["chip_prefix"]):
        raise FlashError("target chip is %s, not %s" % (facts["chip"], FIXTURE["chip_prefix"]))
    if facts["mac"] != FIXTURE["mac"]:
        raise FlashError("target MAC is %s, not the recorded %s" % (facts["mac"], FIXTURE["mac"]))
    if facts["flash_size"] not in (None, FIXTURE["flash_size"]):
        raise FlashError("target flash is %s, not %s" % (facts["flash_size"], FIXTURE["flash_size"]))


# ---------------------------------------------------------------- build validation
def parse_flash_args(text, layout=None):
    """Accept exactly the reviewed options and three images; anything extra is refused."""
    layout = FLASH_LAYOUT if layout is None else layout
    lines = [line.strip() for line in text.splitlines() if line.strip()]
    if not lines:
        raise FlashError("flash_args is empty")
    words = lines[0].split()
    if len(words) != len(FLASH_OPTIONS) * 2:
        raise FlashError("unexpected flash options: %s" % lines[0])
    options = dict(zip(words[0::2], words[1::2]))
    for name, allowed in FLASH_OPTIONS.items():
        if options.get(name) not in allowed:
            raise FlashError("flash option %s=%s is outside the reviewed set" % (name, options.get(name)))
    images = {}
    for line in lines[1:]:
        parts = line.split()
        if len(parts) != 2 or not re.fullmatch(r"0x[0-9a-fA-F]+", parts[0]):
            raise FlashError("unexpected flash_args line: %s" % line)
        offset = int(parts[0], 16)
        if offset in images:
            raise FlashError("repeated flash offset: %s" % parts[0])
        images[offset] = parts[1]
    if images != layout:
        raise FlashError("flash layout %s differs from the reviewed %s" % (images, layout))
    return options, images


def check_flasher_args(flasher, options, images):
    """flasher_args.json is the project's own statement of the write; it must equal flash_args."""
    def offsets(entries):
        try:
            return {int(offset, 16): name for offset, name in entries.items()}
        except (AttributeError, TypeError, ValueError):
            return None
    if offsets(flasher.get("flash_files", {})) != images:
        raise FlashError("flasher_args.json flash_files %s differ from flash_args %s" % (
            flasher.get("flash_files"), images), "build_invalid")
    settings = {"flash_mode": options["--flash_mode"], "flash_size": options["--flash_size"],
                "flash_freq": options["--flash_freq"]}
    if flasher.get("flash_settings") != settings:
        raise FlashError("flasher_args.json flash_settings %s differ from flash_args %s" % (
            flasher.get("flash_settings"), settings), "build_invalid")
    words = flasher.get("write_flash_args")
    if not isinstance(words, list) or len(words) % 2 or dict(zip(words[0::2], words[1::2])) != options:
        raise FlashError("flasher_args.json write_flash_args %s differ from flash_args" % words, "build_invalid")
    for part, offset in FLASHER_PARTS.items():
        entry = flasher.get(part, {})
        if offsets({entry.get("offset"): entry.get("file")}) != {offset: images.get(offset)}:
            raise FlashError("flasher_args.json %s is %s, not %s at 0x%x" % (
                part, entry, images.get(offset), offset), "build_invalid")


def _image_chip(data, name):
    if len(data) < 16 or data[0] != 0xE9:
        raise FlashError("%s is not an ESP image" % name)
    return int.from_bytes(data[12:14], "little")


def check_sdkconfig(defaults_text, sdkconfig_text):
    """A reused build directory keeps its old sdkconfig; catch drift from the defaults.

    defaults_text may join several defaults files in IDF's order: as for IDF, a later
    assignment of the same name wins."""
    actual = {}
    for line in sdkconfig_text.splitlines():
        match = re.fullmatch(r"(CONFIG_\w+)=(.*)", line.strip())
        if match:
            actual[match.group(1)] = match.group(2)
    wanted = {}
    for line in defaults_text.splitlines():
        line = line.strip()
        unset = re.fullmatch(r"# (CONFIG_\w+) is not set", line)
        assigned = re.fullmatch(r"(CONFIG_\w+)=(.*)", line)
        if unset:
            wanted[unset.group(1)] = None
        elif assigned:
            wanted[assigned.group(1)] = assigned.group(2)
    problems = []
    for name, value in wanted.items():
        if value is None and actual.get(name, "n") not in ("n", ""):
            problems.append(name + " is set")
        elif value is not None and actual.get(name) != value:
            problems.append("%s=%s, defaults %s" % (name, actual.get(name), value))
    if actual.get("CONFIG_IDF_TARGET") != '"%s"' % TARGET:
        problems.append("CONFIG_IDF_TARGET=%s" % actual.get("CONFIG_IDF_TARGET"))
    return problems


def check_project(description, app):
    """project_description.json must name the selected project, its images and its defaults."""
    spec = APPS[app]
    if description.get("project_name") != spec["name"]:
        raise FlashError("build is project %s, not the selected %s" % (description.get("project_name"), spec["name"]),
                         "build_invalid")
    if not _same_path(description.get("project_path"), project_dir(app)):
        raise FlashError("build project path %s is not %s" % (description.get("project_path"), project_dir(app)),
                         "build_invalid")
    if (description.get("app_elf"), description.get("app_bin")) != (spec["name"] + ".elf", spec["name"] + ".bin"):
        raise FlashError("build images are %s/%s, not %s.elf/.bin" % (
            description.get("app_elf"), description.get("app_bin"), spec["name"]), "build_invalid")
    listed = description.get("config_defaults")
    listed = listed.split(";") if isinstance(listed, str) and listed else []
    wanted = applied_defaults(app)
    if len(listed) != len(wanted) or not all(_same_path(a, b) for a, b in zip(listed, wanted)):
        raise FlashError("build applied defaults %s, not %s" % (
            description.get("config_defaults"), ";".join(_relative(path) for path in wanted)), "build_invalid")


def smoke_inputs(app):
    """(expected, forbidden) compiler inputs exactly as check_firmware.py's gate requires them."""
    gate = SHARED_IDF_BUILDS[APPS[app]["gate"]]
    inventory = firmware_inventory(ROOT)
    expected = [ROOT / path for path in inventory["sources"]] + sorted((ROOT / "src").rglob("*.cpp"))
    expected += [project_dir(app) / "main/main.cpp"] + [ROOT / item for item in gate["extra"]]
    return expected, [ROOT / BENCH_PROJECT] + [ROOT / item for item in gate["forbidden"]]


def check_gate(build, app):
    """The gate's resolved board/smoke values, compiler inputs and cross compiler."""
    gate = SHARED_IDF_BUILDS[APPS[app]["gate"]]
    database = Path(build) / "compile_commands.json"
    try:
        if gate["target"] != TARGET:
            raise ValueError("gate %s builds %s" % (APPS[app]["gate"], gate["target"]))
        check_resolved_sdkconfig(Path(build) / "sdkconfig", gate["sdkconfig"])
        expected, forbidden = smoke_inputs(app)
        # The shared IDF project compiles the library from its staged package copy in the build directory
        # (stage_firmware_packages). Map each library source there and require equal bytes, as the
        # check_firmware.py gate does: without the mapping a real build omits every library source
        # (2026-12-11, the first console image built for the bench since staging).
        published = Path(build) / "published"
        staged = published.is_dir()
        entries = check_inputs(database, expected, forbidden, owned=ROOT if staged else None,
                               outside=[Path(build)], published=published if staged else None)
        check_compiler(database, gate["target"])
    except (OSError, ValueError, KeyError, VerificationFailure) as error:
        raise FlashError("not the %s image: %s" % (app, error), "build_invalid") from error
    # The gate's required values, each verified in the resolved sdkconfig (None: not set).
    return {"compile_entries": entries, "compile_commands_sha256": _file_hash(database),
            "gate_sdkconfig": {name: value for name, value in sorted(gate["sdkconfig"].items())}}


def validate_build(build, app=DEFAULT_APP):
    """Check the generated outputs that define what would be written. Reads files only."""
    build = Path(build)
    spec = APPS[app]
    layout = flash_layout(app)
    try:
        description = json.loads((build / "project_description.json").read_text(encoding="utf-8"))
        flasher = json.loads((build / "flasher_args.json").read_text(encoding="utf-8"))
        flash_args = (build / "flash_args").read_text(encoding="utf-8")
        sdkconfig = (build / "sdkconfig").read_text(encoding="utf-8")
    except (OSError, ValueError) as error:
        raise FlashError("build outputs unavailable: %s" % error, "build_invalid") from error
    if description.get("target") != TARGET:
        raise FlashError("build target is %s" % description.get("target"), "build_invalid")
    check_project(description, app)
    checks = ["target", "project", "config_defaults"]
    extra = flasher.get("extra_esptool_args", {})
    if (extra.get("chip"), extra.get("before"), extra.get("after")) != (TARGET, "default_reset", "hard_reset"):
        raise FlashError("generated esptool arguments differ: %s" % extra, "build_invalid")
    for part in ("bootloader", "app", "partition-table"):
        if flasher.get(part, {}).get("encrypted") != "false":
            raise FlashError("generated %s requires encryption" % part, "build_invalid")
    options, images = parse_flash_args(flash_args, layout)
    check_flasher_args(flasher, options, images)
    checks += ["esptool_args", "unencrypted", "flash_args", "flasher_args"]
    hashes = {}
    end = 0
    for offset, name in sorted(images.items()):
        path = build / name
        if not path.is_file():
            raise FlashError("flash image missing: %s" % name, "build_invalid")
        data = path.read_bytes()
        if offset < end or offset + len(data) > FLASH_BYTES:
            raise FlashError("flash image %s overlaps or exceeds flash" % name, "build_invalid")
        end = offset + len(data)
        hashes[name] = hashlib.sha256(data).hexdigest()
        if name != layout[0x8000] and _image_chip(data, name) != ESP32S2_CHIP_ID:
            raise FlashError("%s is not built for %s" % (name, TARGET), "build_invalid")
    checks.append("images")
    elf = build / (spec["name"] + ".elf")
    if not elf.is_file():
        raise FlashError("linked ELF missing", "build_invalid")
    linked = sorted(path.name for path in build.glob("*.elf"))
    if linked != [elf.name]:
        raise FlashError("build directory holds ELF files %s, not only %s" % (linked, elf.name), "build_invalid")
    elf_hash = hashlib.sha256(elf.read_bytes()).hexdigest()
    hashes[elf.name] = elf_hash
    hashes["sdkconfig"] = _file_hash(build / "sdkconfig")
    application = (build / layout[0x10000]).read_bytes()
    if application[ELF_HASH_OFFSET:ELF_HASH_OFFSET + 32].hex() != elf_hash:
        raise FlashError("application image does not embed this ELF's hash", "build_invalid")
    checks += ["single_elf", "elf_hash_embedded"]
    files = defaults_in_order(app)
    drift = check_sdkconfig("\n".join(path.read_text(encoding="utf-8") for path in files), sdkconfig)
    if drift:
        raise FlashError("sdkconfig differs from %s: %s" % (", ".join(path.name for path in files), "; ".join(drift)),
                         "build_invalid")
    checks.append("sdkconfig_defaults")
    facts = {"target": description["target"], "app_elf": elf.name, "image_sha256": hashes,
             "flash_options": options, "flash_args": flash_args, "sdk_version": description.get("git_revision"),
             "project_version": description.get("project_version"),
             "c_compiler": description.get("c_compiler")}
    if spec["gate"]:
        facts.update(check_gate(build, app))
        checks += ["gate_sdkconfig", "compiler_inputs", "compiler"]
    facts.update(project_name=description["project_name"], app_bin=description["app_bin"],
                 project_path=_relative(description["project_path"]),
                 config_defaults=[_relative(path) for path in description["config_defaults"].split(";")],
                 app_checks=checks)
    return facts


def compiled_revision(build):
    """The Git revision compiled into main.cpp; stale if CMake did not reconfigure."""
    entries = json.loads((Path(build) / "compile_commands.json").read_text(encoding="utf-8"))
    for entry in entries:
        if Path(entry.get("file", "")).name == "main.cpp" and "s2_bench" in entry.get("file", ""):
            match = re.search(r'MOTORCONTROLCAN_SOURCE_REVISION=\\*"([0-9a-f]{40})', entry.get("command", ""))
            return match.group(1) if match else None
    return None


def version_revision(project_version):
    """The commit in IDF's PROJECT_VER, `git describe --always --tags --dirty` at configure
    time and embedded in esp_app_desc_t. A bare tag names no commit and is refused."""
    match = re.fullmatch(r"(?:.+-g)?([0-9a-f]{7,40})(?:-dirty)?", project_version or "")
    return match.group(1) if match else None


def check_revision(build, app, facts, head):
    """The revision the image embeds must be HEAD; returns the record's revision_check."""
    if APPS[app]["gate"]:
        embedded = version_revision(facts.get("project_version"))
        if not embedded or not head.startswith(embedded):
            raise FlashError("image project version %s is not HEAD %s" % (facts.get("project_version"), head),
                             "build_invalid")
        return {"source": "project_version (git describe at configure)", "embedded": facts["project_version"],
                "head": head}
    embedded = compiled_revision(build)
    if embedded != head:
        raise FlashError("image embeds revision %s, HEAD is %s" % (embedded, head), "build_invalid")
    return {"source": "MOTORCONTROLCAN_SOURCE_REVISION", "embedded": embedded, "head": head}


# ---------------------------------------------------------------- source identity
def _git(*arguments):
    code, output = _git_run(arguments)
    if code != 0:
        raise FlashError("git %s failed: %s" % (" ".join(arguments), output), "unavailable")
    return output


def _git_run(arguments):
    result = subprocess.run(["git", *arguments], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            check=False)
    return result.returncode, result.stdout.decode("utf-8", errors="replace")


def _file_hash(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def source_identity():
    """Revision, dirty state and input hashes. Dirty bytes are hashed, never committed."""
    head = _git("rev-parse", "HEAD").strip()
    status = _git("status", "--porcelain=v1", "--untracked-files=all")
    dirty = {}
    for line in status.splitlines():
        name = line[3:].split(" -> ")[-1].strip().strip('"')
        path = ROOT / name
        dirty[name] = _file_hash(path) if path.is_file() else None
    sources = {}
    for directory in SOURCE_DIRS:
        for path in sorted((ROOT / directory).rglob("*")):
            if path.is_file() and path.suffix in SOURCE_SUFFIXES:
                sources[path.relative_to(ROOT).as_posix()] = _file_hash(path)
    for name in ("CMakeLists.txt", "library.json"):
        sources[name] = _file_hash(ROOT / name)
    return {"base_commit": head, "working_tree": status, "dirty_sha256": dirty, "source_sha256": sources}


def changed_sources(before, after):
    """Names that changed while building: such an image has no identifiable source."""
    names = sorted(name for name in set(before["source_sha256"]) | set(after["source_sha256"])
                   if before["source_sha256"].get(name) != after["source_sha256"].get(name))
    if before["base_commit"] != after["base_commit"]:
        names.append("HEAD")
    return names


# ---------------------------------------------------------------- retained record
class Artifact:
    """One new directory; the record is rewritten so an interruption keeps every phase."""

    def __init__(self, directory, mode, app=DEFAULT_APP):
        self.directory = Path(directory)
        self.directory.mkdir(parents=True, exist_ok=False)
        self.record = {"schema": 1, "mode": mode, "status": "running", "phases": [], "app": app_record(app),
                       "started_utc": datetime.now(timezone.utc).isoformat(), "fixture": dict(FIXTURE),
                       "baud": FLASH_BAUD, "erase_all": False, "efuse": False, "retry": False}
        self.save()

    def save(self):
        (self.directory / "build.json").write_text(json.dumps(self.record, indent=2, sort_keys=True) + "\n",
                                                   encoding="utf-8", newline="\n")

    def phase(self, name, **details):
        self.record["phases"].append(dict(name=name, **details))
        self.save()

    def retain(self, source, name=None):
        source = Path(source)
        if source.is_file():
            shutil.copyfile(source, self.directory / (name or source.name))


def default_artifact(mode, app=DEFAULT_APP):
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    if mode in ("flash", "reset"):
        return ROOT / "docs/bench" / ("%s-%s-%s" % (stamp, APPS[app]["label"], "upload" if mode == "flash" else "reset"))
    return ROOT / ".build/s2-flash-artifacts" / ("%s-%s-build" % (stamp, APPS[app]["label"]))


def ping_instructions(port, serial_number, artifact):
    stamp = "NEW_PING_DIRECTORY"
    return ["python scripts/s2_bench.py --port %s --serial %s --command ping --seconds 2 --output %s" % (
        port, serial_number, stamp),
            "python scripts/s2_flash.py --check-ping %s --artifact %s" % (stamp, artifact)]


def verify_instructions(app, port, serial_number, artifact, baud=DEFAULT_BAUD):
    """The separate check of the running image: a ping for the bench, else the app's own runner."""
    if not APPS[app]["gate"]:
        lines = ping_instructions(port, serial_number, artifact)
        lines[0] += " --baud %d" % baud
        return lines
    if APPS[app]["verify"] == "s2_console.py":
        return ["python scripts/s2_console.py --port %s --serial %s --artifact %s --reset-en "
                "--script scripts/console_scripts/local_routes.txt --output NEW_CONSOLE_DIRECTORY" % (
                    port, serial_number, artifact) + " --baud %d" % baud]
    return ["python scripts/s2_smoke.py --port %s --serial %s --artifact %s --output NEW_SMOKE_DIRECTORY" % (
        port, serial_number, artifact) + " --baud %d" % baud]


# ---------------------------------------------------------------- modes
def dry_run(args):
    """Files only: no process, no USB enumeration, no port, no artifact directory."""
    tools = discover_tools(args)
    app = args.app
    spec = APPS[app]
    build = Path(args.build_dir).resolve()
    port = args.port or "<VERIFIED_PORT>"
    print("DRY RUN: plan only; nothing is built, enumerated, opened or written.")
    print("Selected application %s: %s, project %s, images %s.elf/.bin" % (
        app, spec["project"], spec["name"], spec["name"]))
    print("  defaults in IDF order: " + ", ".join(_relative(path) for path in defaults_in_order(app)))
    if spec["gate"]:
        print("  configured exactly as check_firmware.py --target %s" % spec["gate"])
    print("Recorded fixture (checked at --flash, never assumed): %s" % json.dumps(FIXTURE))
    for name, value in tools["paths"].items():
        print("  tool %-15s %s" % (name, value if value else "MISSING"))
    print("Planned steps for --flash, stopping at the first failure:")
    print("  0 rule 4: --released-evidence, one read of node 1 and one of node 2, each released (6041 bits 1 and 2 "
          "clear, 2100 bit 4 set) and still (606C 0, 6064 unchanged), ended at most %d s ago; checked now and "
          "again before step 5; or the owner's own --owner-attended statement" % EVIDENCE_MAX_AGE_S)
    if args.released_evidence:
        try:
            nodes = check_released_evidence(args.released_evidence)["nodes"]
            print("    the given evidence passes now: " + ", ".join(
                "node %d %s, %.0f s old" % (entry["node"], entry["command"], entry["age_s"]) for entry in nodes))
        except FlashError as error:
            print("    the given evidence is refused now: %s" % error)
    print("  1 create a new artifact directory; retain the selection, revision, dirty hashes, tool versions")
    print("  2 require USB %(usb_serial)s %(vid)04X:%(pid)04X on %(port)s" % FIXTURE)
    if not tools["missing"]:
        print("  3 build: " + " ".join(build_command(tools, build, app, args.baud)))
    print("  4 validate project %s at %s, applied defaults, target, the only ELF, images, ELF hash, sdkconfig" % (
        spec["name"], spec["project"]))
    print("    and the layout in flash_args and flasher_args.json: %s, %s" % (
        ", ".join("0x%x %s" % item for item in sorted(flash_layout(app).items())),
        "/".join("|".join(sorted(values)) for values in FLASH_OPTIONS.values())))
    if spec["gate"]:
        gate = SHARED_IDF_BUILDS[spec["gate"]]
        print("    plus the gate's sdkconfig values: " + " ".join(
            "%s=%s" % (name, "<not set>" if value is None else value) for name, value in sorted(gate["sdkconfig"].items())))
        print("    and compiler inputs: %s; nothing from %s; %s compiler" % (
            ", ".join(["shared inventory", "core", "main.cpp"] + list(gate["extra"])),
            ", ".join([BENCH_PROJECT] + list(gate["forbidden"])), "xtensa-" + gate["target"] + "-elf-"))
        print("    and a project version naming HEAD")
    else:
        print("    and the compiled MOTORCONTROLCAN_SOURCE_REVISION equal to HEAD")
    if not tools["missing"]:
        read_mac = esptool_command(tools, port, "read_mac")
        write = esptool_command(tools, port, "write_flash", "@flash_args")
        print("  5 USB again, rule 4 again, then target identity (its hard reset is the first restart): " +
              " ".join(read_mac))
        print("  6 write once from %s: %s" % (build, " ".join(write)))
    if spec["gate"]:
        print("  7 no boot read: %s reads this image's boot lines" % spec["verify"])
    else:
        print("  7 open %s at once at %d baud with DTR and RTS deasserted; read until one complete %s line and "
              "%.0f s quiet (at most %.0f s, then %.0f s); boot.bin; never retried" % (
                  port, args.baud, BOOT_BANNER.decode("ascii"), BOOT_QUIET_S, BOOT_LIMIT_S, BOOT_SETTLE_S))
    print("  --reset runs steps 0, 1, 2, 5 and 7 only: one restart, no build and no write")
    print("  8 verify separately:")
    for line in verify_instructions(app, port, args.serial or FIXTURE["usb_serial"], "<ARTIFACT>", args.baud):
        print("      " + line)
    try:
        check_build_dir(build, app)
    except FlashError as error:
        print("Refused before building: %s" % error)
    if (build / "flash_args").is_file():
        try:
            facts = validate_build(build, app)
            print("Existing build at %s is valid for this plan: %s" % (build, json.dumps(facts["image_sha256"])))
        except FlashError as error:
            print("Existing build at %s would be refused: %s" % (build, error))
    else:
        print("No existing build at %s." % build)
    if tools["missing"]:
        print("VERDICT: UNAVAILABLE; missing " + ", ".join(tools["missing"]))
        return 2
    print("VERDICT: INCOMPLETE; a dry run is not a build or an upload.")
    return 0


def _record_tools(artifact, tools):
    """Run the shared SDK gate, then pin the versions it does not."""
    os.environ.update(tool_environment(tools))
    runner = Runner(artifact.directory / "tools", "s2-flash")
    gate = argparse.Namespace(idf_path=Path(tools["paths"]["idf"]), idf_python=Path(tools["paths"]["idf_python"]))
    _, env = sdk_environment(gate, runner, target=TARGET)
    env.update(tool_environment(tools))
    versions = {}
    for name, command in (("compiler", [tools["paths"]["compiler"], "--version"]),
                          ("cmake", [tools["paths"]["cmake"], "--version"]),
                          ("ninja", [tools["paths"]["ninja"], "--version"]),
                          ("python", [tools["paths"]["idf_python"], "--version"]),
                          ("esptool", [tools["paths"]["idf_python"], "-m", "esptool", "version"])):
        code, output = execute(command, ROOT, artifact.directory / ("version_%s.log" % name), env, 60)
        if code != 0:
            raise FlashError("%s version check failed" % name, "unavailable")
        versions[name] = output.strip().splitlines()[0] if output.strip() else ""
    wanted = recommended_compiler(tools["paths"]["idf"])
    if wanted not in versions["compiler"]:
        raise FlashError("compiler %s is not the SDK's %s" % (versions["compiler"], wanted), "unavailable")
    esptool_version = parse_esptool_version(versions["esptool"])
    artifact.record.update(tools={k: str(v) for k, v in tools["paths"].items()}, tool_versions=versions,
                           idf_version=PINS["idf"], esptool_version=esptool_version,
                           sdk_sources_verified=runner.summary.get("source_hashes_verified"))
    artifact.phase("tools")
    return env


def _build(artifact, tools, env, build, app=DEFAULT_APP):
    """Build once; refuse an image whose source moved or whose revision is stale."""
    before = source_identity()
    artifact.record.update(before)
    artifact.phase("source_identity", dirty_files=len(before["dirty_sha256"]))
    Path(build).mkdir(parents=True, exist_ok=True)
    command = build_command(tools, build, app, artifact.record["console_baud"])
    artifact.record["build_command"] = command
    code, _ = execute(command, ROOT, artifact.directory / "build.log", env, 900)
    if code != 0:
        raise FlashError("idf.py failed (%s); see %s" % (code, artifact.directory / "build.log"), "build_failed")
    after = source_identity()
    moved = changed_sources(before, after)
    artifact.record["source_stable"] = not moved
    if moved:
        artifact.record["source_changed_during_build"] = moved
        raise FlashError("sources changed during the build: %s" % ", ".join(moved[:8]), "source_unstable")
    facts = validate_build(build, app)
    revision = check_revision(build, app, facts, before["base_commit"])
    artifact.record.update(facts)
    artifact.record["revision_check"] = revision
    if not APPS[app]["gate"]:
        artifact.record["compiled_revision"] = revision["embedded"]
    for name in ("sdkconfig", "flash_args", "flasher_args.json", "project_description.json"):
        artifact.retain(Path(build) / name)
    artifact.phase("build", image_sha256=facts["image_sha256"], app_checks=facts["app_checks"])
    return facts


def _guard_before_reset(artifact, evidence):
    """Rule 4 again, immediately before the first reset; on refusal nothing is reset or written."""
    guard = artifact.record["reset_guard"]
    if guard["basis"] == "released_evidence":
        try:
            guard["before_reset"] = check_released_evidence(evidence)
        except FlashError as error:
            raise FlashError("%s; nothing was reset or written" % error, "reset_guard_refused") from error
    artifact.phase("reset_guard", basis=guard["basis"])


def _target_identity(artifact, tools, env, cwd, port, serial_number, evidence):
    """USB identity, rule 4, then read_mac: its resets are the first this tool causes. Returns its output."""
    artifact.record["usb"] = check_usb(port, serial_number, comports())
    artifact.phase("usb_identity", **artifact.record["usb"])
    _guard_before_reset(artifact, evidence)
    read_mac = esptool_command(tools, port, "read_mac")
    artifact.record["read_mac_command"] = read_mac
    code, output = execute(read_mac, cwd, artifact.directory / "read_mac.log", env, 120)
    try:
        facts = parse_target(output)
    except FlashError as error:
        raise FlashError("target identity output has no reviewed tool version; nothing was written",
                         "identity_failed") from error
    artifact.record["target_identity"] = facts
    if code != 0:
        raise FlashError("target identity read failed (%s); nothing was written" % code, "identity_failed")
    check_target(facts)
    if facts["esptool"] != artifact.record["esptool_version"]:
        raise FlashError("target identity tool version differs from the checked tool; nothing was written",
                         "identity_failed")
    artifact.phase("target_identity", **facts)
    return output


def _reset(artifact, tools, env, port, serial_number, evidence):
    """One guarded restart: read_mac enters the ROM loader and leaves by hard reset. Nothing is written."""
    output = _target_identity(artifact, tools, env, ROOT, port, serial_number, evidence)
    if "Hard resetting" not in output:
        raise FlashError("read_mac reported no hard reset; the MCU may still wait in its ROM download mode",
                         "reset_unverified")
    artifact.phase("reset")


def _boot(artifact, port, baud):
    """Read the boot this tool's hard reset started, until the bench banner and quiet; never retried.

    Opened at once and without a USB check in between: esptool released the checked port just now,
    and output the image prints before the open is not received. Consuming this boot's output here
    leaves the next s2_bench.py open with only what follows, so a later restart still shows there.
    boot.bin keeps every byte read."""
    try:
        console = open_console(port, baud)
        try:
            data, problem = read_boot(console)
        finally:
            console.close()
    except OSError as error:
        artifact.record["boot"] = {"baud": baud, "error": str(error)}
        raise FlashError("the console did not open at %d baud after the restart (%s); its boot is unverified; "
                         "nothing was retried" % (baud, error), "boot_unverified") from error
    (artifact.directory / "boot.bin").write_bytes(bytes(data))
    facts = boot_facts(data, baud)
    if problem is None and facts["banner_count"] != 1:
        problem = "%d banner lines: the MCU restarted again during the check" % facts["banner_count"]
    if problem is None and facts["banner_rates"] and facts["banner_rates"][-1] != baud:
        problem = "the banner names UART%d, the port was opened at %d" % (facts["banner_rates"][-1], baud)
    facts["problem"] = problem
    artifact.record["boot"] = facts
    if problem:
        raise FlashError("%s at %d baud; the restart's boot is unverified (boot.bin); nothing was retried" % (
            problem, baud), "boot_unverified")
    artifact.phase("boot", banner=facts["banners"][0], reset_reasons=facts["reset_reasons"])


def _flash(artifact, tools, env, build, port, serial_number, app=DEFAULT_APP, evidence=None):
    """Identity immediately before the write, then exactly one write. No retry."""
    _target_identity(artifact, tools, env, build, port, serial_number, evidence)
    write = esptool_command(tools, port, "write_flash", "@flash_args")
    artifact.record["flash_command"] = write
    code, output = execute(write, build, artifact.directory / "flash.log", env, 300)
    try:
        result = parse_target(output)
    except FlashError as error:
        raise FlashError("write tool version is unreviewed; image unknown; no retry",
                         "flash_failed" if code != 0 else "flash_unverified") from error
    verified = output.count("Hash of data verified.")
    artifact.record["flash"] = dict(result, returncode=code, verified_images=verified)
    if code != 0:
        raise FlashError("esptool write failed (%s); the image on the target is unknown; no retry" % code,
                         "flash_failed")
    if result["esptool"] != artifact.record["esptool_version"]:
        raise FlashError("write tool version differs from the checked tool; image unverified; no retry",
                         "flash_unverified")
    images = len(flash_layout(app))
    if verified != images or "Hard resetting" not in output:
        raise FlashError("esptool exited 0 without %d verified images and a reset" % images, "flash_unverified")
    artifact.phase("flash", verified_images=verified)


DONE = {"build-only": "built", "flash": "flashed", "reset": "reset"}


def build_or_flash(args, mode):
    """mode: "build-only", "flash", or "reset" (USB and target identity, one restart; no build, no write)."""
    if os.environ.get("MSYSTEM"):
        print("Refused: ESP-IDF rejects MSYS (MSYSTEM=%s); run from PowerShell or cmd." % os.environ["MSYSTEM"],
              file=sys.stderr)
        return 2
    tools = discover_tools(args)
    if tools["missing"]:
        print("Unavailable tools: %s; nothing was run." % ", ".join(tools["missing"]), file=sys.stderr)
        return 2
    app = args.app
    build = Path(args.build_dir).resolve()
    guard = None
    try:
        if mode != "reset":
            # Another project's directory would rebuild that project, never the selected one.
            check_build_dir(build, app)
        if mode != "build-only":
            # Rule 4 and the fixture first, so a refusal costs no build and no artifact.
            guard = reset_guard(args.released_evidence, args.owner_attended)
            check_usb(args.port, args.serial, comports())
    except FlashError as error:
        print("Refused: %s; nothing was built, reset or written" % error, file=sys.stderr)
        return 2
    try:
        artifact = Artifact(args.output or default_artifact(mode, app), mode, app)
    except FileExistsError as error:
        print("Refused: artifact directory already exists: %s" % error.filename, file=sys.stderr)
        return 2
    if mode != "reset":
        artifact.record["build_dir"] = str(build)
    # The image's console rate: the one built here, or for --reset the running image's as --baud states it.
    artifact.record["console_baud"] = args.baud
    if guard is not None:
        artifact.record["reset_guard"] = guard
        artifact.save()
    try:
        env = _record_tools(artifact, tools)
        if mode == "reset":
            _reset(artifact, tools, env, args.port, args.serial, args.released_evidence)
        else:
            _build(artifact, tools, env, build, app)
        if mode == "flash":
            _flash(artifact, tools, env, build, args.port, args.serial, app, args.released_evidence)
        if mode != "build-only":
            if APPS[app]["gate"]:
                # A shared image's own runner requires its boot lines (s2_smoke.py) or resets it (s2_console.py).
                artifact.record["boot"] = {"checked": False, "why": "%s reads this image's boot lines" %
                                           APPS[app]["verify"]}
            else:
                _boot(artifact, args.port, args.baud)
        artifact.record["status"] = DONE[mode]
    except (FlashError, VerificationFailure, OSError, ValueError, KeyError) as error:
        artifact.record["status"] = getattr(error, "status", "failed")
        artifact.record["error"] = str(error)
        print("FAILED (%s): %s" % (artifact.record["status"], error), file=sys.stderr)
    finally:
        artifact.record["finished_utc"] = datetime.now(timezone.utc).isoformat()
        artifact.save()
    print("Evidence: %s" % artifact.directory)
    print("Status: %s" % artifact.record["status"])
    boot = artifact.record.get("boot", {})
    if boot.get("banners") and artifact.record["status"] in DONE.values():
        print("Boot seen and drained: %s (reset reason %s)" % (boot["banners"][0], ", ".join(
            item["reason"] for item in boot["reset_reasons"]) or "not printed"))
    if artifact.record["status"] == "flashed":
        print("Flashing restarted the MCU; that establishes no fresh SDO session and clears no uncertainty.")
        print("Verify the running image with these separate steps:")
        for line in verify_instructions(app, args.port, args.serial, artifact.directory, args.baud):
            print("  " + line)
    if artifact.record["status"] == "reset":
        print("The MCU restarted; its sessions and queued work ended, the drives kept their own state. That "
              "establishes no fresh SDO session and clears no uncertainty: start CAN and read both nodes again.")
    return 0 if artifact.record["status"] in DONE.values() else 1


def check_ping(args):
    """Offline image check: nothing here touches a port."""
    build = json.loads((Path(args.artifact) / "build.json").read_text(encoding="utf-8"))
    selected = build.get("app", {}).get("name", DEFAULT_APP) if isinstance(build.get("app"), dict) else DEFAULT_APP
    if selected != DEFAULT_APP:
        # Only the bench image answers a ping; a shared image is checked by its own runner.
        runner = APPS[selected]["verify"] if selected in APPS else "its own runner"
        print(json.dumps({"capture": str(args.check_ping), "artifact": str(args.artifact), "matches": False,
                          "problems": ["build record is the %s image; verify it with %s" % (selected, runner)]},
                         indent=2))
        return 1
    report = replay_capture(args.check_ping)
    problems = check_image(report, build)
    if report.verdict not in ("control",):
        problems.append("ping capture verdict is %s" % report.verdict)
    print(json.dumps({"capture": str(args.check_ping), "artifact": str(args.artifact),
                      "verdict": report.verdict, "matches": not problems, "problems": problems}, indent=2))
    return 0 if not problems else 1


def parse_args(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--dry-run", action="store_true")
    mode.add_argument("--build-only", action="store_true")
    mode.add_argument("--flash", action="store_true")
    mode.add_argument("--reset", action="store_true")
    mode.add_argument("--check-ping", type=Path, metavar="CAPTURE")
    parser.add_argument("--released-evidence", nargs=2, type=Path, metavar=("CAPTURE1", "CAPTURE2"),
                        help="Rule 4 for --flash and --reset: one fresh s2_bench.py read of node 1 and one of node 2 "
                             "showing both released and still (also checked by --dry-run)")
    parser.add_argument("--owner-attended", metavar="TEXT",
                        help="Instead of --released-evidence: the owner's own written statement, verbatim, that they "
                             "are at the bench and accept this restart; stored in build.json")
    parser.add_argument("--app", choices=sorted(APPS), default=DEFAULT_APP,
                        help="Reviewed application (default %s)" % DEFAULT_APP)
    parser.add_argument("--artifact", type=Path, help="Retained build record for --check-ping")
    add_baud(parser)
    parser.add_argument("--port", help="Required with --flash; checked against the recorded USB identity")
    parser.add_argument("--serial", help="Required with --flash: the exact USB serial")
    parser.add_argument("--build-dir", type=Path,
                        help="Short build path; a Windows dependency-file limit applies (default %s)" % ", ".join(
                            "%s for %s" % (spec["build_dir"], name) for name, spec in sorted(APPS.items())))
    parser.add_argument("--output", type=Path, help="New artifact directory; must not exist")
    parser.add_argument("--idf-path", type=Path)
    parser.add_argument("--idf-python", type=Path)
    parser.add_argument("--idf-tools-path", type=Path)
    args = parser.parse_args(argv)
    restarts = args.flash or args.reset
    if restarts and not (args.port and args.serial):
        parser.error("%s requires --port and --serial" % ("--flash" if args.flash else "--reset"))
    if args.released_evidence and args.owner_attended is not None:
        parser.error("give --released-evidence or --owner-attended, not both")
    if args.owner_attended is not None and not args.owner_attended.strip():
        parser.error("--owner-attended needs the owner's own statement")
    if restarts and not args.released_evidence and args.owner_attended is None:
        parser.error("%s restarts the MCU; rule 4 needs --released-evidence CAPTURE1 CAPTURE2 (fresh s2_bench.py "
                     "reads of nodes 1 and 2) or the owner's own --owner-attended statement" % (
                         "--flash" if args.flash else "--reset"))
    if (args.released_evidence and not (restarts or args.dry_run)) or \
            (args.owner_attended is not None and not restarts):
        parser.error("--released-evidence and --owner-attended belong to --flash and --reset")
    if args.reset and args.app != DEFAULT_APP:
        parser.error("--reset builds and writes nothing; --app does not apply")
    if args.check_ping and not args.artifact:
        parser.error("--check-ping requires --artifact")
    if args.check_ping and args.app != DEFAULT_APP:
        parser.error("--check-ping verifies the %s image only; verify %s with %s" % (
            DEFAULT_APP, args.app, APPS[args.app]["verify"]))
    if args.build_dir is None:
        args.build_dir = ROOT / APPS[args.app]["build_dir"]
    return args


def main(argv=None):
    args = parse_args(argv)
    if args.dry_run:
        return dry_run(args)
    if args.check_ping:
        return check_ping(args)
    return build_or_flash(args, "flash" if args.flash else "reset" if args.reset else "build-only")


if __name__ == "__main__":
    raise SystemExit(main())
