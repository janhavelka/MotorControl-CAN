#!/usr/bin/env python3
"""Link a standalone S3 application against the two exported source packages."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import zipfile

from check_firmware import (
    check_compiler, check_description, check_inputs, check_sdkconfig, compiled_inputs,
    idf_build, sdk_environment, sdk_roots, sdkconfig_values,
)
from generate_version import version_header
from verify import ROOT, Runner, VerificationFailure


def install(runner, project, target):
    """Populate the external project from its independent fixture and the two ZIPs."""
    shutil.copytree(ROOT / "test/bus_firmware_consumer", project)
    packages = project / ("lib" if target == "arduino" else "components")
    locations = []
    for component, name in (("core", "MotorControlCAN"), ("bus", "MotorControlCANBus")):
        archive = runner.directory / (name + ".zip")
        command = [sys.executable, ROOT / "scripts/export_package.py", archive]
        if component == "bus":
            command.extend(["--component", "bus"])
        runner.run("export_" + component, command)
        location = packages / name
        with zipfile.ZipFile(archive) as package:
            package.extractall(location)
        locations.append(location)
    return locations


def pio_build(args, runner, project, env):
    version = runner.run("platformio_version", [args.pio, "--version"])
    if "6.1.19" not in version:
        raise VerificationFailure("Firmware requires PlatformIO 6.1.19")
    cmd = [args.pio, "run", "-e", "packed"]
    env["PLATFORMIO_BUILD_DIR"] = str(project / ".pio/build")
    env["PLATFORMIO_LIBDEPS_DIR"] = str(project / ".pio/libdeps")
    output_log = runner.run("arduino", cmd, cwd=project, timeout=600, env=env)
    for framework in ("framework-arduinoespressif32 @ 3.3.11",
                      "framework-arduinoespressif32-libs @ 5.5.5+sha.b774170ff46"):
        if framework not in output_log:
            raise VerificationFailure("Missing pinned " + framework)
    runner.run("arduino_inputs", [*cmd, "-t", "compiledb"], cwd=project, timeout=180, env=env)
    output = project / ".pio/build/packed"
    for name in ("firmware.bin", "firmware.elf"):
        shutil.copy2(output / name, runner.directory / name)
    database = project / "compile_commands.json"
    shutil.copy2(database, runner.directory / database.name)
    rows = compiled_inputs(database)
    if not any(path.as_posix().endswith("/cores/esp32/main.cpp") for path, _ in rows):
        raise VerificationFailure("Arduino core entry missing")
    return database


def check_wrong_core(runner, project, core, command, env, diagnostic):
    """Relabel the isolated core as another version and require the package's own refusal."""
    manifest = core / "library.json"
    metadata = json.loads(manifest.read_text(encoding="utf-8"))
    matching_version = metadata["version"]
    metadata["version"] = "0.0.9" if matching_version != "0.0.9" else "0.0.8"
    manifest.write_text(json.dumps(metadata), encoding="utf-8")
    (core / "include/MotorControlCAN/Version.h").write_text(version_header(metadata), encoding="utf-8")
    runner.run("reject_wrong_core", command, cwd=project, timeout=180, env=env,
               expected_error=diagnostic.format(required=matching_version, found=metadata["version"]))


def check_idf_capacity_range(runner, bus, python, env):
    """Resolve the largest valid channel and request counts using the packed menu."""
    for channels, requests in ((254, 1), (1, 254)):
        name = f"capacity_{channels}_{requests}"
        defaults = runner.directory / (name + ".defaults")
        resolved = runner.directory / (name + ".config")
        defaults.write_text(f"CONFIG_MOTORCONTROLCAN_SDO_CHANNELS={channels}\n"
                            f"CONFIG_MOTORCONTROLCAN_OWNER_REQUESTS={requests}\n"
                            "CONFIG_MOTORCONTROLCAN_OWNER_PRODUCERS=1\n", encoding="utf-8")
        runner.run(name, [python, "-m", "kconfgen", "--kconfig", bus / "Kconfig", "--defaults", defaults,
                          "--output", "config", resolved], env=env)
        check_sdkconfig(resolved, sdkconfig_values(defaults))


def check_wrong_layout(runner, project, bus, command, env):
    """Rebuild one linked package source with a different layout and require the linker to refuse it."""
    unit = bus / "owner/LichuanAxisSession.cpp"
    original = unit.read_bytes()
    try:
        unit.write_bytes(b"#undef MOTORCONTROLCAN_OWNER_REQUESTS\n#define MOTORCONTROLCAN_OWNER_REQUESTS 10\n"
                         + original)
        output = runner.run("reject_wrong_layout", command, cwd=project, env=env, timeout=180,
                            expected_error="undefined reference")
        # Xtensa ld can print either the C++ name or the corresponding ELF symbol.
        missing = ("MotorControlCAN::CANOPEN::CapacityLinkTag<3u, 10u, 6u, 11u, 3u>::check()",
                   "_ZN15MotorControlCAN7CANOPEN15CapacityLinkTagILj3ELj10ELj6ELj11ELj3EE5checkEv")
        if not any(symbol in line.partition("undefined reference to")[2]
                   for line in output.splitlines() for symbol in missing):
            raise VerificationFailure("The linker did not report the incompatible capacity set")
    finally:
        unit.write_bytes(original)


def verify_inputs(database, project, core, bus, build, env, source="src/consumer.cpp"):
    expected = [project / source, *(core / "src").rglob("*.cpp")]
    adapters = [p for part in ("canopennode", "owner", "twai") for p in (bus / part).glob("*.cpp")]
    engine = [bus / "stack/301" / (name + ".c") for name in
              ("CO_SDOclient", "CO_NMT_Heartbeat", "CO_ODinterface", "CO_fifo")]
    for path in (bus / "owner/CanBusOwner.cpp", bus / "owner/LichuanAxisProfile.cpp",
                 bus / "twai/IdfTwaiDriver.cpp", core / "src/AxisSession.cpp"):
        if not path.is_file():
            raise VerificationFailure("Missing packaged implementation " + str(path))
    expected.extend(adapters + engine)
    count = check_inputs(database, expected, forbidden=[ROOT], owned=project,
                         outside=[build], sdk=sdk_roots(env))
    check_compiler(database, "esp32s3")
    required = sdkconfig_values(ROOT / "test/bus_firmware_consumer/sdkconfig.defaults")
    capacity_rows = set(adapters + engine + [project / source])
    project_rows = set(expected)
    for path, row in compiled_inputs(database):
        if path not in project_rows:
            continue
        cmd = row.get("command") or " ".join(row["arguments"])
        paths = cmd.replace("\\", "/").lower()
        for sdk in sdk_roots(env):
            if ROOT in sdk.parents:
                pattern = re.escape(sdk.as_posix().lower()) + r"""(?=/|=|\s|["']|$)"""
                paths = re.sub(pattern, "<sdk>", paths)
        if ROOT.as_posix().lower() + "/" in paths:
            raise VerificationFailure("Compiler received checkout path for " + str(path))
        if path not in capacity_rows:
            continue
        for key, value in required.items():
            name = key[len("CONFIG_"):]
            if re.findall(r"-D" + name + r"=(\d+)\b", cmd) != [value]:
                raise VerificationFailure("Mismatched or missing {} for {}".format(name, path))
    return count


def check_minimal_idf(runner, command, env, fixture):
    """Link the public example, including its enabled read path, from the same unmodified ZIPs."""
    project = fixture.parent / "minimal"
    example = ROOT / "examples/minimal_idf"
    project.mkdir()
    for member in ("CMakeLists.txt", "main/CMakeLists.txt", "main/Kconfig.projbuild", "main/main.cpp"):
        (project / member).parent.mkdir(exist_ok=True)
        shutil.copy2(example / member, project / member)
    components = project / "components"
    shutil.copytree(fixture / "components", components)
    # Compile-only settings. No board is attached. Keep the fixture's capacity overrides.
    defaults = project / "sdkconfig.defaults"
    defaults.write_text((example / defaults.name).read_text(encoding="utf-8") + "\n" +
                        (fixture / defaults.name).read_text(encoding="utf-8") + "\n" +
                        "CONFIG_AXIS_READ_ON_BOOT=y\nCONFIG_AXIS_NODE=1\nCONFIG_AXIS_BITRATE=500000\n"
                        "CONFIG_AXIS_TX_GPIO=5\nCONFIG_AXIS_RX_GPIO=6\n", encoding="utf-8")
    build = project / "build"
    idf_build(runner, command, env, "minimal_idf", project, build)
    check_description(build, "esp32s3")
    check_sdkconfig(build / "sdkconfig", sdkconfig_values(defaults))
    runner.summary["minimal_compile_entries"] = verify_inputs(
        build / "compile_commands.json", project, components / "MotorControlCAN",
        components / "MotorControlCANBus", build, env, "main/main.cpp")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", required=True, choices=("arduino", "idf"))
    parser.add_argument("--build-dir", type=Path, default=ROOT / ".build/firmware-bus")
    parser.add_argument("--pio", default="pio")
    parser.add_argument("--idf-path", type=Path, default=os.environ.get("IDF_PATH"))
    parser.add_argument("--idf-python", type=Path, default=Path(sys.executable))
    parser.add_argument("--temporary-root", type=Path, help="Short build location outside the checkout")
    args = parser.parse_args()
    runner = Runner(args.build_dir, "bus-firmware-" + args.target)
    try:
        with tempfile.TemporaryDirectory(prefix="mcb-", dir=args.temporary_root) as folder:
            project = Path(folder).resolve() / "app"
            if ROOT in project.parents:
                raise VerificationFailure("Package consumer must be outside the checkout")
            core, bus = install(runner, project, args.target)
            if args.target == "idf":
                command, env = sdk_environment(args, runner, manifests=("twai_sources.json",))
                check_idf_capacity_range(runner, bus, command[0], env)
                build = project / "build"
                idf_build(runner, command, env, "idf", project, build)
                check_description(build, "esp32s3")
                check_sdkconfig(build / "sdkconfig", sdkconfig_values(project / "sdkconfig.defaults"))
                database = build / "compile_commands.json"
            else:
                env = os.environ.copy()
                database = pio_build(args, runner, project, env)
                build = project / ".pio/build"
            runner.summary["compile_entries"] = verify_inputs(database, project, core, bus, build, env)
            if args.target == "idf":
                check_minimal_idf(runner, command, env, project)
                check_wrong_layout(runner, project, bus, [*command, "-C", project, "-B", build, "build"], env)
                check_wrong_core(runner, project, core, [*command, "-C", project, "-B", build, "reconfigure"],
                                 env, "MotorControlCANBus requires MotorControl-CAN {required}, found {found}")
            else:
                command = [args.pio, "run", "-e", "packed"]
                check_wrong_layout(runner, project, bus, command, env)
                check_wrong_core(runner, project, core, command, env,
                                 "static assertion failed: MotorControl-CAN-Bus requires the matching "
                                 "MotorControl-CAN core version")
        runner.summary["status"] = "passed"
    except (VerificationFailure, OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        runner.summary.update(status=getattr(error, "status", "failed"), error=str(error))
        print(str(error), file=sys.stderr)
    finally:
        runner.save()
    return 0 if runner.summary["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
