#!/usr/bin/env python3
"""Build exported and relocated installed packages outside the checkout.

Only this developer harness uses Python. The CMake subprocesses have no test,
SDK, reference or sibling files, no Python package discovery and no downloads.
"""

import argparse
import contextlib
import json
import os
from pathlib import Path
import posixpath
import re
import shutil
import subprocess
import sys
import tempfile
import time
from urllib.parse import unquote, urlsplit
import zipfile

ROOT = Path(__file__).resolve().parents[1]
HEADERS = {"MotorControlCAN/Capabilities.h", "MotorControlCAN/Native.h", "MotorControlCAN/profiles/lichuan_c/Communication.h", "MotorControlCAN/Discovery.h", "MotorControlCAN/Status.h", "MotorControlCAN/AxisSession.h", "MotorControlCAN/Axis.h", "MotorControlCAN/Units.h", "MotorControlCAN/Endpoint.h",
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


def check_package(args, work, summary):
    cmake = str(Path(shutil.which(args.cmake) or args.cmake).resolve())
    # Preserve clang++ driver identity when it is a symlink to clang.
    compiler = str(Path(shutil.which(args.compiler) or args.compiler).absolute())
    ninja = shutil.which("ninja")
    require(ninja, "Ninja is required for the package consumer check")
    env = os.environ.copy()
    for name in ("CPATH", "CPLUS_INCLUDE_PATH", "CMAKE_PREFIX_PATH", "CMAKE_TOOLCHAIN_FILE",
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
        "src/profiles/lichuan_c/NodeSetting.cpp",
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

    # Copy only the application/adapter fixture and its pinned stack. Portable
    # headers/library must come from the relocated install, never the checkout.
    probe = work / "native probe consumer"
    copied = {
        "owner": ("adapters/owner", ["LichuanAxisSession.h", "LichuanAxisSession.cpp", "LichuanAxisProfile.h", "LichuanAxisProfile.cpp", "CanBusTypes.h", "CanBusOwner.h", "CanBusOwner.cpp", "CanBusDiagnostics.cpp", "OwnerCounters.h"]),
        "common": ("examples/common", ["AxisSession.h", "ProbeApp.h", "ProbeApp.cpp", "ProbeAppLocal.cpp", "ProbeConsole.h", "ProbeConsole.cpp", "ProbeSync.h", "ProbeSync.cpp", "GroupStop.h", "GroupStop.cpp", "WiredStopOutput.h", "WiredStopOutput.cpp", "ProbeConsoleMotion.cpp", "ProbeConsoleRecords.cpp", "RecordStore.h", "RecordStore.cpp", "ProbeConsoleText.h", "ProbeMotion.h", "ProbeMotion.cpp", "SelectedAxis.h", "MotionIntent.h", "MotionIntent.cpp", "ProbeDevice.h", "ProbeDevice.cpp", "ProbeSettings.h", "ProbeSettings.cpp", "ProbeCommissioning.h", "ProbeCommissioning.cpp", "ProbePlatform.h", "ProbePlatform.cpp",
                    "DeviceEvidence.h", "DeviceEvidence.cpp", "DiscoveryScan.h", "DiscoveryScan.cpp",
                    "ConfigurationRestore.h", "ConfigurationRestore.cpp"]),
        "native": ("examples/native_probe", ["FakeTransport.h", "FakeTransport.cpp", "main.cpp"]),
        "evidence": ("examples/device_evidence", ["main.cpp"]),
        "discovery": ("examples/discovery_preview", ["main.cpp"]),
        "units": ("examples/units_preview", ["main.cpp"]),
        "position": ("examples/position_preview", ["main.cpp"]),
        "angle": ("examples/angle_preview", ["main.cpp"]),
        "velocity": ("examples/velocity_preview", ["main.cpp"]),
        "reads": ("examples/reads_preview", ["main.cpp"]),
        "pdo": ("examples/pdo_configuration_preview", ["main.cpp"]),
        "action": ("examples/action_preview", ["main.cpp"]),
        "adapter": ("adapters/canopennode", ["Capacity.h", "SdoClient.h", "SdoClient.cpp", "NetworkState.h", "Network.cpp",
                     "Nmt.h", "Nmt.cpp", "PdoState.h", "Pdo.cpp", "CO_driver_target.h", "Driver.cpp"]),
    }
    for destination, (relative, names) in copied.items():
        (probe / destination).mkdir(parents=True)
        for name in names:
            shutil.copyfile(ROOT / relative / name, probe / destination / name)
    shutil.copytree(ROOT / "experiments/canopen_service_fit/vendor/CANopenNode", probe / "stack")
    (probe / "CMakeLists.txt").write_text('''cmake_minimum_required(VERSION 3.19)
project(IsolatedProbe LANGUAGES C CXX)
find_package(MotorControlCAN CONFIG REQUIRED)
add_library(stack STATIC stack/301/CO_SDOclient.c stack/301/CO_NMT_Heartbeat.c
    stack/301/CO_ODinterface.c stack/301/CO_fifo.c adapter/Driver.cpp)
target_include_directories(stack PUBLIC stack adapter)
add_library(adapter STATIC adapter/SdoClient.cpp adapter/Network.cpp adapter/Nmt.cpp adapter/Pdo.cpp)
target_include_directories(adapter PUBLIC adapter)
target_link_libraries(adapter PUBLIC MotorControlCAN::MotorControlCAN stack)
add_library(owner STATIC owner/LichuanAxisSession.cpp owner/LichuanAxisProfile.cpp owner/CanBusOwner.cpp owner/CanBusDiagnostics.cpp)
target_include_directories(owner PUBLIC owner)
target_link_libraries(owner PUBLIC adapter)
add_library(app STATIC common/ProbeApp.cpp common/ProbeAppLocal.cpp common/ProbeConsole.cpp common/ProbeSync.cpp common/GroupStop.cpp common/WiredStopOutput.cpp common/ProbeConsoleMotion.cpp common/ProbeConsoleRecords.cpp common/RecordStore.cpp common/ProbeMotion.cpp common/MotionIntent.cpp common/ProbeDevice.cpp common/ProbeSettings.cpp common/ProbeCommissioning.cpp common/ProbePlatform.cpp common/DeviceEvidence.cpp common/DiscoveryScan.cpp common/ConfigurationRestore.cpp)
target_include_directories(app PUBLIC common)
target_link_libraries(app PUBLIC owner)
add_executable(native_probe native/main.cpp native/FakeTransport.cpp)
target_link_libraries(native_probe PRIVATE app)
add_executable(device_evidence evidence/main.cpp native/FakeTransport.cpp)
target_include_directories(device_evidence PRIVATE native)
target_link_libraries(device_evidence PRIVATE app)
add_executable(discovery_preview discovery/main.cpp native/FakeTransport.cpp)
target_include_directories(discovery_preview PRIVATE native)
target_link_libraries(discovery_preview PRIVATE app)
add_executable(units_preview units/main.cpp)
target_link_libraries(units_preview PRIVATE MotorControlCAN::MotorControlCAN)
add_executable(position_preview position/main.cpp)
target_link_libraries(position_preview PRIVATE MotorControlCAN::MotorControlCAN)
add_executable(angle_preview angle/main.cpp)
target_link_libraries(angle_preview PRIVATE MotorControlCAN::MotorControlCAN)
add_executable(velocity_preview velocity/main.cpp)
target_link_libraries(velocity_preview PRIVATE MotorControlCAN::MotorControlCAN)
add_executable(reads_preview reads/main.cpp)
target_link_libraries(reads_preview PRIVATE MotorControlCAN::MotorControlCAN)
add_executable(pdo_configuration_preview pdo/main.cpp)
target_link_libraries(pdo_configuration_preview PRIVATE MotorControlCAN::MotorControlCAN)
add_executable(action_preview action/main.cpp)
target_link_libraries(action_preview PRIVATE app)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/app_header.cpp" "#include <ProbeApp.h>\\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/console_header.cpp" "#include <ProbeConsole.h>\\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/motion_header.cpp" "#include <ProbeMotion.h>\\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/intent_header.cpp" "#include <MotionIntent.h>\\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/platform_header.cpp" "#include <ProbePlatform.h>\\n")
add_library(probe_headers OBJECT "${CMAKE_CURRENT_BINARY_DIR}/app_header.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/platform_header.cpp" "${CMAKE_CURRENT_BINARY_DIR}/console_header.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/motion_header.cpp" "${CMAKE_CURRENT_BINARY_DIR}/intent_header.cpp")
target_link_libraries(probe_headers PRIVATE app)
foreach(target stack adapter owner app native_probe device_evidence discovery_preview units_preview position_preview angle_preview velocity_preview reads_preview
        pdo_configuration_preview action_preview probe_headers)
    set_target_properties(${target} PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4;/WX>)
    else()
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror;-pedantic-errors>)
    endif()
endforeach()
enable_testing()
add_test(NAME native_probe COMMAND native_probe --fake)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/console.txt" "@1 version\n@2 axis config set command 1\n@3 prepare absolute 9007199254740993 steps native\n")
add_test(NAME native_console COMMAND native_probe --console-fake "${CMAKE_CURRENT_BINARY_DIR}/console.txt")
add_test(NAME device_evidence COMMAND device_evidence --fake-only)
add_test(NAME discovery_preview COMMAND discovery_preview)
add_test(NAME units_preview COMMAND units_preview)
add_test(NAME position_preview COMMAND position_preview)
add_test(NAME angle_preview COMMAND angle_preview)
add_test(NAME velocity_preview COMMAND velocity_preview)
add_test(NAME reads_preview COMMAND reads_preview)
add_test(NAME pdo_configuration_preview COMMAND pdo_configuration_preview)
add_test(NAME action_preview COMMAND action_preview)
set_tests_properties(native_probe device_evidence discovery_preview units_preview position_preview angle_preview velocity_preview reads_preview
    pdo_configuration_preview action_preview PROPERTIES TIMEOUT 10)
''', encoding="utf-8")
    probe_build = work / "native probe build"
    run(*base, "-S", str(probe), "-B", str(probe_build), "-DCMAKE_PREFIX_PATH=" + str(relocated))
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
          "isolated native applications, missing dependency, IDF CMake boundary")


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
