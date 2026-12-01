#!/usr/bin/env python3
"""Unpack the two published source archives for a checkout firmware example."""

import argparse
from pathlib import Path
import tempfile
import zipfile

from export_package import ROOT, bus_files, core_files, export


def stage(directory):
    """Refresh build-local files without touching timestamps of identical inputs."""
    directory = Path(directory)
    dependencies = {Path(__file__).resolve(), ROOT / "scripts/export_package.py"}
    with tempfile.TemporaryDirectory(prefix="mccan-packs-") as scratch:
        for component, name, inputs in (("core", "MotorControlCAN", core_files()),
                                        ("bus", "MotorControlCANBus", bus_files())):
            destination = directory / name
            destination.mkdir(parents=True, exist_ok=True)
            archive = Path(scratch) / (component + ".zip")
            export(archive, component)
            with zipfile.ZipFile(archive) as package:
                members = set(package.namelist())
                inventory = directory / (name + ".members")
                previous = inventory.read_text(encoding="utf-8").splitlines() if inventory.is_file() else []
                for removed in set(previous) - members:
                    old = (destination / removed).resolve()
                    if destination.resolve() not in old.parents:
                        raise ValueError("Invalid staged package member: " + removed)
                    old.unlink(missing_ok=True)
                for member in sorted(members):
                    target = destination / member
                    data = package.read(member)
                    if not target.is_file() or target.read_bytes() != data:
                        target.parent.mkdir(parents=True, exist_ok=True)
                        target.write_bytes(data)
                inventory.write_text("\n".join(sorted(members)) + "\n", encoding="utf-8")
            dependencies.update(inputs.values())
    return dependencies


def package_member(source):
    """Packed firmware path for a library source, or None for an example-owned file."""
    path = Path(source)
    if path.parts[0] == "src":
        return Path("MotorControlCAN") / path
    if path.parts[0] == "adapters":
        return Path("MotorControlCANBus", *path.parts[1:])
    stack = Path("experiments/canopen_service_fit/vendor/CANopenNode")
    if stack in path.parents:
        return Path("MotorControlCANBus/stack") / path.relative_to(stack)
    return None


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    # CMake watches the exact source allowlist for incremental rebuilds.
    files = stage(args.destination)
    print("\n".join(sorted(path.resolve().as_posix() for path in files)))
