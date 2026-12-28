#!/usr/bin/env python3
"""Build exported and relocated installed packages outside the checkout.

Only this developer harness uses Python. The isolated consumers have their own
fixtures, no SDK, reference or sibling files, no Python package discovery and no downloads.
"""

import argparse
import contextlib
import json
import os
from pathlib import Path
import posixpath
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from urllib.parse import unquote, urlsplit
import zipfile

from bus_package import check_bus

ROOT = Path(__file__).resolve().parents[1]
HEADERS = {"MotorControlCAN/Capabilities.h", "MotorControlCAN/Native.h", "MotorControlCAN/profiles/lichuan_c/Communication.h", "MotorControlCAN/profiles/lichuan_c/StopInput.h", "MotorControlCAN/profiles/lichuan_c/MotionLimits.h", "MotorControlCAN/profiles/lichuan_c/InputSettings.h", "MotorControlCAN/Discovery.h", "MotorControlCAN/Status.h", "MotorControlCAN/Timing.h", "MotorControlCAN/AxisSession.h", "MotorControlCAN/Axis.h", "MotorControlCAN/Units.h", "MotorControlCAN/Endpoint.h",
           "MotorControlCAN/ActionOperation.h", "MotorControlCAN/MoveOperation.h", "MotorControlCAN/VelocityOperation.h", "MotorControlCAN/HomeOperation.h", "MotorControlCAN/profiles/lichuan_c/Actions.h",
           "MotorControlCAN/profiles/lichuan_c/Position.h", "MotorControlCAN/profiles/lichuan_c/Velocity.h", "MotorControlCAN/profiles/lichuan_c/Homing.h",
           "MotorControlCAN/profiles/lichuan_c/PdoConfiguration.h", "MotorControlCAN/profiles/lichuan_c/Persistence.h",
           "MotorControlCAN/profiles/lichuan_c/Records.h",
           "MotorControlCAN/can/Frame.h", "MotorControlCAN/canopen/Sdo.h",
           "MotorControlCAN/canopen/SdoTransfer.h", "MotorControlCAN/canopen/Network.h", "MotorControlCAN/canopen/Sync.h", "MotorControlCAN/Version.h",
           "MotorControlCAN/MotorControlCAN.h",
           "MotorControlCAN/profiles/lichuan_c/Types.h",
           "MotorControlCAN/profiles/lichuan_c/Objects.h",
           "MotorControlCAN/profiles/lichuan_c/Catalogue.h", "MotorControlCAN/profiles/lichuan_c/Pdo.h",
           "MotorControlCAN/canopen/Pdo.h", "MotorControlCAN/canopen/PdoState.h",
           "MotorControlCAN/ReadOperation.h", "MotorControlCAN/profiles/lichuan_c/Reads.h", "MotorControlCAN/profiles/lichuan_c/State.h", "MotorControlCAN/profiles/lichuan_c/DriverSettings.h", "MotorControlCAN/profiles/lichuan_c/IoSettings.h", "MotorControlCAN/profiles/lichuan_c/Settings.h", "MotorControlCAN/profiles/lichuan_c/Tuning.h"}


def require(condition, evidence):
    if not condition:
        raise AssertionError(evidence)


def check_archive_links(package):
    """Require shipped Markdown's relative links to resolve in the source ZIP."""
    members = set(package.namelist())
    for name in sorted(members):
        if not name.endswith(".md"):
            continue
        prose = re.sub(r"```.*?```", "", package.read(name).decode("utf-8"), flags=re.DOTALL)
        for target in re.findall(r"\[[^\]\n]*\]\(([^)\n]+)\)", prose):
            target = target.strip().split()[0].strip("<>")
            parsed = urlsplit(target)
            if parsed.scheme or parsed.netloc or not parsed.path:
                continue
            resolved = posixpath.normpath(posixpath.join(posixpath.dirname(name), unquote(parsed.path)))
            require(resolved in members,
                    "Exported Markdown link has no packaged target: {} -> {}".format(name, target))


def check_owner_preview(run, base, work, core, bus):
    """Run the public example alone and audit the resolved executable target."""
    require(work != ROOT and ROOT not in work.parents, "Owner preview must be outside the checkout")
    project = work / "standalone owner preview"
    project.mkdir()
    for member in ("CMakeLists.txt", "main.cpp"):
        shutil.copy2(ROOT / "examples/owner_preview" / member, project / member)
    build = work / "standalone owner build"
    query = build / ".cmake/api/v1/query"
    query.mkdir(parents=True)
    (query / "codemodel-v2").touch()
    run(*base, "-S", str(project), "-B", str(build), "-DCMAKE_PREFIX_PATH=" + str(core) + ";" + str(bus),
        "-DCMAKE_EXE_LINKER_FLAGS=", cwd=project)
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    for name, prefix in (("MotorControlCAN", core), ("MotorControlCANBus", bus)):
        match = re.search(rf"^{name}_DIR:PATH=(.*)$", cache, re.MULTILINE)
        require(match and Path(match[1]).resolve() == prefix / "lib/cmake" / name,
                f"{name} was discovered outside its relocated prefix")
    reply = build / ".cmake/api/v1/reply"
    model = json.loads(next(reply.glob("codemodel-v2-*.json")).read_bytes())
    targets = model["configurations"][0]["targets"]
    require([target["name"] for target in targets] == ["owner_preview"], targets)
    target = json.loads((reply / targets[0]["jsonFile"]).read_bytes())
    require([item["path"] for item in target["sources"]] == ["main.cpp"], target["sources"])
    includes = {Path(item["path"]).resolve() for group in target["compileGroups"]
                for item in group["includes"]}
    require(core / "sdk/include" in includes and all(
        p == core / "sdk/include" or bus / "sdk/include" in p.parents for p in includes), includes)
    standard = re.search(r"^CMAKE_CXX_STANDARD_LIBRARIES:STRING=(.*)$", cache, re.MULTILINE)
    system_libraries = set(shlex.split(standard[1], posix=False)) if standard else set()
    link_fragments = target["link"]["commandFragments"]
    require(not any(item["role"] == "libraryPath" for item in link_fragments), link_fragments)
    libraries = {(build / token.strip('"')).resolve() for item in link_fragments if item["role"] == "libraries"
                 for token in shlex.split(item["fragment"], posix=False) if token not in system_libraries}
    expected = {(prefix / "lib" / archive.name).resolve()
                for prefix, names in ((core, ("MotorControlCAN",)),
                                      (bus, ("MotorControlCANOwner", "MotorControlCANCanopenNode",
                                             "canopennode_sdo")))
                for name in names for archive in (prefix / "lib").iterdir()
                if archive.stem in (name, "lib" + name)}
    require(len(expected) == 4 and libraries == expected, (libraries, expected))
    run(base[0], "--build", str(build), cwd=project)
    output = run(str(build / ("owner_preview.exe" if os.name == "nt" else "owner_preview")), cwd=project)
    require("Two retained uploads: loop=2, encoder raw=1000; passive EMCYs=2." in output and
            "Cached communication=READY; services=2/0, confirmed TX=2, RX=6." in output, output)


def check_package(args, work, summary):
    cmake = str(Path(shutil.which(args.cmake) or args.cmake).resolve())
    # Preserve clang++ driver identity when it is a symlink to clang.
    compiler = str(Path(shutil.which(args.compiler) or args.compiler).absolute())
    ninja = shutil.which("ninja")
    require(ninja, "Ninja is required for the package consumer check")
    env = os.environ.copy()
    for name in ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "CMAKE_PREFIX_PATH", "CMAKE_TOOLCHAIN_FILE",
                 "CMAKE_PROJECT_TOP_LEVEL_INCLUDES", "PYTHONPATH", "IDF_PATH"):
        env.pop(name, None)
    # Keep only compiler/runtime tool directories; CMake also disables Python lookup.
    tool_dirs = [str(Path(p).parent) for p in (cmake, compiler, ninja)]
    if os.name == "nt":
        tool_dirs.append(str(Path(os.environ["SystemRoot"]) / "System32"))
    env["PATH"] = os.pathsep.join(dict.fromkeys(tool_dirs))
    env["CXX"] = compiler
    if os.name == "nt":
        require(shutil.which("python", path=env["PATH"]) is None, "Python leaked into consumer PATH")

    def run(*command, cwd=None, success=True):
        record = {"command": list(command), "cwd": str(cwd or work),
                  "expected_success": success, "status": "FAIL"}
        log = work / "logs" / "{:02d}.log".format(len(summary["commands"]) + 1)
        record["log"] = str(log.relative_to(work))
        summary["commands"].append(record)
        started = time.monotonic()
        output = ""
        try:
            result = subprocess.run(command, cwd=cwd or work, env=env, text=True,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90)
            record["exit"] = result.returncode
            output = result.stdout
            require((result.returncode == 0) == success,
                    "Command {} returned {}:\n{}".format(command, result.returncode, output))
            record["status"] = "PASS"
            return output
        except subprocess.TimeoutExpired as error:
            record["status"] = "TIMEOUT"
            output = error.stdout or ""
            if isinstance(output, bytes):
                output = output.decode("utf-8", errors="replace")
            raise
        except OSError as error:
            record["status"] = "UNAVAILABLE"
            output = str(error)
            raise
        finally:
            record["seconds"] = round(time.monotonic() - started, 3)
            log.write_text(json.dumps(record) + "\n" + output, encoding="utf-8")

    summary["tools"] = {name: run(path, "--version").splitlines()[0]
                        for name, path in (("cmake", cmake), ("compiler", compiler), ("ninja", ninja))}

    archive = work / "core.zip"
    # The exporter is a developer action; exported builds cannot access it.
    run(sys.executable, str(ROOT / "scripts/export_package.py"), str(archive))
    source = work / "exported source"
    expected = {"include/" + h for h in HEADERS} | {
        "src/profiles/lichuan_c/Communication.cpp", "src/profiles/lichuan_c/HeartbeatCommunication.cpp",
        "src/profiles/lichuan_c/NodeSetting.cpp", "src/profiles/lichuan_c/StopInput.cpp", "src/profiles/lichuan_c/MotionLimits.cpp", "src/profiles/lichuan_c/InputSettings.cpp",
        "src/profiles/lichuan_c/PdoConfiguration.cpp", "src/profiles/lichuan_c/Persistence.cpp",
        "src/profiles/lichuan_c/Records.cpp", "src/profiles/lichuan_c/RecordChecks.cpp",
        "src/canopen/SdoEvidence.h", "src/profiles/lichuan_c/ProfileEvidence.h", "src/profiles/lichuan_c/ReadPlan.h",
        "src/profiles/lichuan_c/DriverReads.cpp", "src/profiles/lichuan_c/Tuning.cpp",
        "src/ExactArithmetic.h", "src/canopen/PdoState.cpp",
        "src/Capabilities.cpp", "src/Native.cpp", "src/ActionOperation.cpp", "src/Endpoint.cpp", "src/Discovery.cpp", "src/can/Frame.cpp", "src/Units.cpp", "src/Axis.cpp", "src/AxisSession.cpp", "src/canopen/Sdo.cpp", "src/canopen/Network.cpp", "src/canopen/Sync.cpp", "src/canopen/Pdo.cpp", "src/profiles/lichuan_c/Reads.cpp", "src/profiles/lichuan_c/Settings.cpp", "src/profiles/lichuan_c/State.cpp", "src/profiles/lichuan_c/Actions.cpp", "src/profiles/lichuan_c/Position.cpp", "src/profiles/lichuan_c/Velocity.cpp", "src/profiles/lichuan_c/Homing.cpp", "CMakeLists.txt", "library.json",
        "cmake/MotorControlCANConfig.cmake.in", "LICENSE", "README.md", "CHANGELOG.md",
        "docs/getting_started.md", "docs/commissioning.md", "docs/units_status.md", "docs/axis_contract.md", "docs/canopen_services.md", "docs/sync.md", "docs/reads.md", "docs/drive_actions.md", "docs/position_parameters.md", "docs/driver_settings.md", "docs/io_settings.md", "docs/tuning.md"}
    with zipfile.ZipFile(archive) as package:
        require(len(package.namelist()) == len(expected) and set(package.namelist()) == expected,
                package.namelist())
        for name in expected:
            require(package.read(name) == (ROOT / name).read_bytes(), name)
        check_archive_links(package)
        package.extractall(source)
    fixture = work / "consumer source"
    shutil.copytree(ROOT / "test/installed_consumer", fixture)
    # Keep the native and installed record admission cases identical. Neither needs
    # a private library header or the repository's bench data.
    shutil.copyfile(ROOT / "test/record_checks_test.cpp", work / "record_checks_test.cpp")
    (work / "support").mkdir()
    shutil.copyfile(ROOT / "test/support/MotionLimitsRig.h", work / "support/MotionLimitsRig.h")
    version = json.loads((source / "library.json").read_text(encoding="utf-8"))["version"]
    base = [cmake, "--no-warn-unused-cli", "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
            "-DCMAKE_CXX_COMPILER=" + compiler, "-DCMAKE_MAKE_PROGRAM=" + ninja,
            "-DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE", "-DFETCHCONTENT_FULLY_DISCONNECTED=ON",
            "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF", "-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF"]

    def consumer(build, *options, success=True):
        run(*base, "-S", str(fixture), "-B", str(build), *options)
        output = run(cmake, "--build", str(build), success=success)
        if success:
            run(str(Path(cmake).with_name("ctest.exe" if os.name == "nt" else "ctest")),
                "--test-dir", str(build), "--output-on-failure", "--no-tests=error")
        return output

    consumer(work / "source consumer", "-DMOTORCONTROLCAN_SOURCE_DIR=" + str(source),
             "-DMOTORCONTROLCAN_HEADERS_DIR=" + str(source / "include"))
    prefix = work / "install prefix"
    build = work / "library build"
    strict = "/WX" if Path(compiler).name.lower() == "cl.exe" else "-Werror -pedantic-errors"
    run(*base, "-S", str(source), "-B", str(build), "-DBUILD_TESTING=OFF",
        "-DCMAKE_CXX_FLAGS=" + strict, "-DCMAKE_INSTALL_PREFIX=" + str(prefix),
        "-DCMAKE_INSTALL_INCLUDEDIR=sdk/include", "-DCMAKE_INSTALL_LIBDIR=lib",
        "-DCMAKE_INSTALL_DATADIR=share")
    run(cmake, "--build", str(build))
    run(cmake, "--install", str(build))
    relocated = work / "relocated prefix"
    prefix.rename(relocated)
    installed = {p.relative_to(relocated).as_posix() for p in relocated.rglob("*") if p.is_file()}
    installed_headers = {"sdk/include/" + h for h in HEADERS}
    cmake_files = {"lib/cmake/MotorControlCAN/" + name for name in (
        "MotorControlCANConfig.cmake", "MotorControlCANConfigVersion.cmake",
        "MotorControlCANTargets.cmake", "MotorControlCANTargets-release.cmake")}
    library = "lib/MotorControlCAN.lib" if Path(compiler).name.lower() == "cl.exe" else "lib/libMotorControlCAN.a"
    expected_install = installed_headers | cmake_files | {library, "share/MotorControl-CAN/LICENSE"}
    require(installed == expected_install, installed)
    for path in relocated.rglob("*.cmake"):
        require(str(ROOT).replace("\\", "/") not in path.read_text(encoding="utf-8"), path)
    options = ("-DCMAKE_PREFIX_PATH=" + str(relocated),
               "-DMOTORCONTROLCAN_EXPECTED_VERSION=" + version,
               "-DMOTORCONTROLCAN_HEADERS_DIR=" + str(relocated / "sdk/include"))
    consumer(work / "installed consumer", *options)
    # Compile the actual shipped README instructions, not a separately maintained copy.
    readme = (source / "README.md").read_text(encoding="utf-8")
    quickstart = source / "consumer"
    quickstart.mkdir()
    for language, filename in (("cpp", "main.cpp"), ("cmake", "CMakeLists.txt")):
        blocks = re.findall(r"```" + language + r"[ \t]*\n(.*?)\n```", readme, flags=re.DOTALL)
        require(len(blocks) == 1, "README must contain one {} quickstart block".format(language))
        (quickstart / filename).write_text(blocks[0] + "\n", encoding="utf-8")
    # Execute the published shell commands too: constructed argv above cannot
    # detect PowerShell splitting an unquoted -DNAME=./path after the equals sign.
    env["CXXFLAGS"] = strict
    shell = (str(Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe")
             if os.name == "nt" else "/bin/sh")

    def readme_command(command):
        if os.name == "nt":
            if command == ".build/consumer/quickstart":
                command += ".exe"
            return run(shell, "-NoProfile", "-NonInteractive", "-Command",
                       command + "; exit $LASTEXITCODE", cwd=source)
        return run(shell, "-c", command, cwd=source)

    command_blocks = re.findall(r"```text[ \t]*\n(.*?)\n```", readme, flags=re.DOTALL)
    require(len(command_blocks) >= 2, "README install and consumer commands are missing")
    install_commands = command_blocks[0].splitlines()
    consumer_commands = command_blocks[1].splitlines()
    require(len(install_commands) == 3 and len(consumer_commands) == 3,
            "README must provide three install and three consumer commands")
    readme_command(install_commands[0])
    # Check before installation: a broken command must never install outside
    # this test's isolated exported tree, even on an unrestricted developer host.
    cache = (source / ".build/core/CMakeCache.txt").read_text(encoding="utf-8")
    prefix = re.search(r"^CMAKE_INSTALL_PREFIX:PATH=(.*)$", cache, flags=re.MULTILINE)
    require(prefix and Path(prefix.group(1)).resolve() == (source / ".install/core").resolve(),
            "README install prefix escaped the isolated tree: " + (prefix.group(1) if prefix else "missing"))
    for command in install_commands[1:]:
        readme_command(command)
    readme_command(consumer_commands[0])
    cache = (source / ".build/consumer/CMakeCache.txt").read_text(encoding="utf-8")
    package_dir = re.search(r"^MotorControlCAN_DIR:PATH=(.*)$", cache, flags=re.MULTILINE)
    require(package_dir and (source / ".install/core").resolve() in Path(package_dir.group(1)).resolve().parents,
            "README consumer found a package outside its installation")
    for command in consumer_commands[1:]:
        readme_command(command)
    # A separate application copied alone: no test headers, proof, stack or SDK files.
    module = work / "fieldcore source"
    shutil.copytree(ROOT / "examples/fieldcore_consumer", module)
    module_build = work / "fieldcore build"
    run(*base, "-S", str(module), "-B", str(module_build),
        "-DCMAKE_PREFIX_PATH=" + str(relocated), "-DCMAKE_CXX_FLAGS=" + strict)
    run(cmake, "--build", str(module_build))
    module_exe = module_build / ("fieldcore_consumer.exe" if os.name == "nt" else "fieldcore_consumer")
    run(str(module_exe))

    bus = check_bus(run, base, work, relocated, version, strict, check_archive_links)
    owner_work = (tempfile.TemporaryDirectory(prefix="MotorControlCAN owner ")
                  if work == ROOT or ROOT in work.parents else contextlib.nullcontext(work))
    with owner_work as owner_directory:
        check_owner_preview(run, base, Path(owner_directory).resolve(), relocated, bus)
    # Copy only application front ends. Every library comes from a relocated install.
    probe = work / "native probe consumer"
    for directory in ("common", "native_probe", "device_evidence", "discovery_preview", "units_preview",
                      "position_preview", "angle_preview", "velocity_preview", "reads_preview",
                      "pdo_configuration_preview", "action_preview", "driver_settings_preview",
                      "io_settings_preview", "owner_preview"):
        destination = probe / directory
        destination.mkdir(parents=True)
        for path in (ROOT / "examples" / directory).iterdir():
            if path.name == "CMakeLists.txt" or path.suffix in (".h", ".cpp"):
                shutil.copyfile(path, destination / path.name)
    shutil.copyfile(ROOT / "test/installed_examples/CMakeLists.txt", probe / "CMakeLists.txt")
    probe_build = work / "native probe build"
    run(*base, "-S", str(probe), "-B", str(probe_build), "-DCMAKE_PREFIX_PATH=" + str(relocated) + ";" + str(bus))
    run(cmake, "--build", str(probe_build))
    run(str(Path(cmake).with_name("ctest.exe" if os.name == "nt" else "ctest")),
        "--test-dir", str(probe_build), "--output-on-failure", "--no-tests=error")
    # Profile numeric metadata has no required descriptive catalogue dependency.
    catalogue = relocated / "sdk/include/MotorControlCAN/profiles/lichuan_c/Catalogue.h"
    original_catalogue = catalogue.read_bytes()
    catalogue.unlink()
    try:
        consumer(work / "no catalogue consumer", *options)
    finally:
        catalogue.write_bytes(original_catalogue)
    # A real direct public dependency must fail in a fresh consumer build.
    required_header = relocated / "sdk/include/MotorControlCAN/Status.h"
    original_header = required_header.read_bytes()
    required_header.unlink()
    try:
        failure = consumer(work / "missing header consumer", *options, success=False)
        require("Status.h" in failure, failure)
    finally:
        required_header.write_bytes(original_header)
    # Exercise the optional component CMake branch without pretending to build firmware.
    component = work / "idf boundary"
    component.mkdir()
    (component / "CMakeLists.txt").write_text(
        'cmake_minimum_required(VERSION 3.19)\nproject(ComponentBoundary LANGUAGES CXX)\n'
        'function(idf_component_register)\n'
        'cmake_parse_arguments(IDF "" "" "SRCS;INCLUDE_DIRS" ${ARGN})\n'
        'add_library(component STATIC ${IDF_SRCS})\n'
        'target_include_directories(component PUBLIC ${IDF_INCLUDE_DIRS})\n'
        'set(COMPONENT_LIB component PARENT_SCOPE)\nendfunction()\n'
        'add_subdirectory("' + source.as_posix() + '" core)\n', encoding="utf-8")
    run(*base, "-S", str(component), "-B", str(work / "idf build"))
    run(cmake, "--build", str(work / "idf build"))
    print("PASS: exported source/Markdown links, README workflow, independent headers, "
          "C++11/C++17/no-RTTI, relocated install, "
          "bus component installs, isolated two-axis motion consumer and owner preview, native applications, "
          "capacity mismatch, missing dependency, IDF CMake boundary")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--compiler", default="c++")
    parser.add_argument("--work-dir", type=Path,
                        help="retain commands, logs, archive and builds in a new or empty directory")
    args = parser.parse_args()
    if args.work_dir:
        work = args.work_dir.resolve()
        if work.exists() and (not work.is_dir() or any(work.iterdir())):
            parser.error("--work-dir must be a new or empty directory: " + str(work))
        work.mkdir(parents=True, exist_ok=True)
        context = contextlib.nullcontext(work)
    else:
        context = tempfile.TemporaryDirectory(prefix="MotorControlCAN package ")
    with context as directory:
        work = Path(directory)
        (work / "logs").mkdir()
        summary = {"status": "FAIL", "python": sys.version, "artifact": str(work), "commands": []}
        try:
            check_package(args, work, summary)
            summary["status"] = "PASS"
        except (AssertionError, OSError, ValueError, subprocess.SubprocessError) as error:
            summary["error"] = str(error)
            print("Package check failed: " + str(error), file=sys.stderr)
        finally:
            (work / "summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        return 0 if summary["status"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
