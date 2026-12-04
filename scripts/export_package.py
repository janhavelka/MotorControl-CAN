#!/usr/bin/env python3
"""Export the library.json allowlist as a reproducible source ZIP.

This developer command copies committed/generated source as-is. It does not
generate files, fetch dependencies or include repository tests and evidence.
"""

import argparse
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def core_files():
    metadata = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))
    files = set()
    for item in metadata["export"]["include"]:
        path = ROOT / item
        if not path.exists():
            raise ValueError("Missing package input: " + item)
        if path.is_dir():
            files.update(p for p in path.rglob("*") if p.is_file())
        else:
            files.add(path)
    return {p.relative_to(ROOT).as_posix(): p for p in files}


def bus_files():
    """Project only the supported build inputs and hash-verified upstream files."""
    package = ROOT / "packaging/bus"
    files = {name: package / name for name in (
        "CMakeLists.txt", "install.cmake", "MotorControlCANBusConfig.cmake.in",
        "library.json", "idf.cmake", "pio_version.py", "Kconfig", "NOTICE", "README.md")}
    files["LICENSE"] = ROOT / "LICENSE"
    core = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))
    bus = json.loads(files["library.json"].read_text(encoding="utf-8"))
    if bus["version"] != core["version"] or bus["dependencies"][core["name"]] != core["version"]:
        raise ValueError("Bus package and core dependency must match the core version")
    for group, names in {
        "canopennode": ("CMakeLists.txt CO_driver_target.h Capacity.h Driver.cpp Network.cpp "
                        "NetworkState.h Nmt.cpp Nmt.h Pdo.cpp PdoState.h SdoClient.cpp SdoClient.h "
                        "Kconfig.capacity capacity.cmake"),
        "owner": ("CMakeLists.txt CanBusDiagnostics.cpp CanBusOwner.cpp CanBusOwner.h CanBusTypes.h IdentifierPlan.h "
                  "LichuanAxisSession.cpp LichuanAxisSession.h LichuanAxisProfile.cpp "
                  "LichuanAxisProfile.h OwnerCounters.h"),
        "twai": "CMakeLists.txt IdfTwaiDriver.cpp IdfTwaiDriver.h TwaiAdapter.cpp TwaiAdapter.h",
    }.items():
        for name in names.split():
            files[group + "/" + name] = ROOT / "adapters" / group / name
    fit = ROOT / "experiments/canopen_service_fit"
    files["UPSTREAM.json"] = fit / "UPSTREAM.json"
    pin = json.loads(files["UPSTREAM.json"].read_text(encoding="utf-8"))
    for entry in pin["files"]:
        source = fit / entry["path"]
        if hashlib.sha256(source.read_bytes()).hexdigest() != entry["sha256"]:
            raise ValueError("CANopenNode source SHA-256 mismatch: " + entry["upstream_path"])
        files["stack/" + entry["upstream_path"]] = source
    return files


def export(output, component="core"):
    files = bus_files() if component == "bus" else core_files()
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for name, path in sorted(files.items()):
            info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            archive.writestr(info, path.read_bytes())
    return len(files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--component", choices=("core", "bus"), default="core")
    args = parser.parse_args()
    print("Exported {} files to {}".format(export(args.output, args.component), args.output))


if __name__ == "__main__":
    main()
