"""UART0 configuration shared by the S2 firmware and its host-side tools."""
import argparse
import json
from pathlib import Path
import re


_HEADER = Path(__file__).resolve().parents[1] / "examples/common/ConsoleBaud.h"
DEFAULT_BAUD = int(re.search(r"^#define MOTORCONTROLCAN_CONSOLE_BAUD ([0-9]+)$",
                             _HEADER.read_text(encoding="ascii"), re.MULTILINE).group(1))

# These pre-rate-option captures have an rx.bin but omitted baud from request.json.
# The reset captures contain the UART115200 boot banner. The other captures used the
# retained fixed-rate procedure.py, host_pause.py or sync_watch.py with the 115200 backend.
HISTORICAL_BAUD = 115200
_BENCH = _HEADER.parents[2] / "docs/bench"
_HISTORICAL_CAPTURES = frozenset("""
20261115-p48/03-mcu-restart
20261115-p48/07-D-host-pause
20261116-audit5051-sync
20261116-audit5051-sync-final
20261116-p51-type1-100ms
20261116-p51-type1-10ms
20261116-hil/16-sync-10ms-short
20261116-hil/17-sync-20ms-30min
20261116-p52/42-host-reset
20261116-p52/53-host-reset-case3
20261116-p52/61-host-reset-case4
20261116-p52/69-host-reset-case5
20261116-p52/77-host-reset-case6
20261116-p52/85-host-reset-case7
20261116-p52/93-host-reset-case8
20261116-p52/101-host-reset-case5
20261116-p54/29-sync-100ms
20261116-p54/32-sync-100ms-fixed
20261116-p54/33-sync-10ms-short
20261116-p54/37-sync-10ms-drain-fixed
20261116-p54/38-sync-10ms-30min
20261116-p54/40-sync-100ms-60s
20261119-p56-sync/03-sync-10ms-short
20261119-p56-sync/04-sync-10ms-30min
""".split())


def baud_rate(text):
    """Validate an explicit S2 application UART rate in bits per second."""
    if not re.fullmatch(r"[0-9]{1,7}", text) or not 1 <= int(text) <= 5000000:
        raise argparse.ArgumentTypeError("UART baud must be in 1..5000000")
    return int(text)


def add_baud(parser):
    parser.add_argument("--baud", type=baud_rate, default=DEFAULT_BAUD,
                        help="application UART0 bits per second (default %(default)s); must match firmware")


def capture_baud(path, explicit):
    """Return the host capture's rate and its source, independent of today's firmware."""
    path = Path(path).resolve()
    meta = path.parent / "request.json"
    if path.name in ("rx.bin", "rx.bin.xz") and meta.is_file():
        request = json.loads(meta.read_text(encoding="utf-8"))
        if not isinstance(request, dict):
            raise ValueError("invalid request in %s" % meta)
        if "baud" in request:
            rate, source = request["baud"], "request.json"
            if type(rate) is not int or not 1 <= rate <= 5000000:
                raise ValueError("invalid baud in %s" % meta)
        elif path.parent.is_relative_to(_BENCH) and path.parent.relative_to(_BENCH).as_posix() in _HISTORICAL_CAPTURES:
            rate, source = HISTORICAL_BAUD, "historical capture procedure"
        else:
            rate = None
        if rate is not None:
            if explicit is not None and explicit != rate:
                raise ValueError("--baud differs from the %d baud identified by %s for %s" % (rate, source, path))
            return rate, source
    if explicit is not None:
        return explicit, "--baud"
    return HISTORICAL_BAUD, "assumed for unlabeled capture"
