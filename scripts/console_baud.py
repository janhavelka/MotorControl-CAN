"""UART0 configuration shared by the S2 firmware and its host-side tools."""
import argparse
import json
from pathlib import Path
import re


_HEADER = Path(__file__).resolve().parents[1] / "examples/common/ConsoleBaud.h"
DEFAULT_BAUD = int(re.search(r"^#define MOTORCONTROLCAN_CONSOLE_BAUD ([0-9]+)$",
                             _HEADER.read_text(encoding="ascii"), re.MULTILINE).group(1))


def baud_rate(text):
    """Validate an explicit S2 application UART rate in bits per second."""
    if not re.fullmatch(r"[0-9]{1,7}", text) or not 1 <= int(text) <= 5000000:
        raise argparse.ArgumentTypeError("UART baud must be in 1..5000000")
    return int(text)


def add_baud(parser):
    parser.add_argument("--baud", type=baud_rate, default=DEFAULT_BAUD,
                        help="application UART0 bits per second (default %(default)s); must match firmware")


def capture_baud(path, explicit):
    """Prefer the retained capture's rate. An unlabeled capture can be set explicitly."""
    meta = Path(path).parent / "request.json"
    if Path(path).name in ("rx.bin", "rx.bin.xz") and meta.is_file():
        rate = json.loads(meta.read_text(encoding="utf-8")).get("baud")
        if rate is not None:
            if type(rate) is not int or not 1 <= rate <= 5000000:
                raise ValueError("invalid baud in %s" % meta)
            if explicit is not None and explicit != rate:
                raise ValueError("--baud differs from the rate retained in %s" % meta)
            return rate
    return DEFAULT_BAUD if explicit is None else explicit
