#!/usr/bin/env python3
"""Check the implemented package and explicit test inventory without network I/O.

Reference integrity and maintained Markdown links belong to check_promptset.py.
Pass CTest's JSON listing after configuring/building to also check real commands.
"""

import argparse
import json
import os
from pathlib import Path
import re
import sys

from generate_version import version_header


ROOT = Path(__file__).resolve().parents[1]
EXPORTS = {
    "include/", "src/", "cmake/", "CMakeLists.txt", "library.json", "LICENSE",
    "README.md", "CHANGELOG.md", "docs/getting_started.md", "docs/units_status.md", "docs/axis_contract.md", "docs/canopen_services.md", "docs/sync.md", "docs/reads.md", "docs/drive_actions.md", "docs/position_parameters.md", "docs/driver_settings.md", "docs/io_settings.md", "docs/tuning.md", "docs/commissioning.md",
}
REQUIRED = {
    "examples/s2_bench/BenchRouteNmt.h", "examples/s2_bench/BenchRouteNmt.cpp",
    "scripts/sync_watch.py", "test/sync_watch_test.py",
    "test/combined_contract_test.cpp", "test/installed_consumer/core.cpp",
    "include/MotorControlCAN/Capabilities.h",
    "include/MotorControlCAN/Native.h",
    "src/Capabilities.cpp",
    "src/Native.cpp",
    "src/ActionOperation.cpp",
    "scripts/check_lichuan_operations.py",
    "test/lichuan_operations_test.py",
    "docs/reference/lichuan_operations.json",
    "examples/fieldcore_consumer/MotorModule.h",
    "examples/fieldcore_consumer/MotorModule.cpp",
    "examples/fieldcore_consumer/FakeOwner.h",
    "examples/fieldcore_consumer/main.cpp",
    "examples/fieldcore_consumer/CMakeLists.txt",
    "examples/fieldcore_consumer/README.md",
    "test/fieldcore_consumer_test.cpp",

    "scripts/bench_motion.py", "scripts/bench_repeat.py", "scripts/bench_scenarios.py", "scripts/bench_session.py",
    "docs/bench_scenarios.md", "test/bench_campaign_plans_test.py",
    "test/bench_campaign_adversarial_test.py", "test/bench_session_test.py",
    "scripts/bench_probe.py", "scripts/_bench_evidence.py", "docs/runners.md",
    "test/bench_console_test.py", "test/bench_console_adversarial_test.py",
    "test/bench_probe_cli_test.py", "test/bench_evidence_test.py", "test/bench_console_native_test.py",
    "include/MotorControlCAN/profiles/lichuan_c/Persistence.h", "src/profiles/lichuan_c/Persistence.cpp",
    "test/persistence_test.cpp", "test/configuration_restore_test.cpp",
    "include/MotorControlCAN/profiles/lichuan_c/Records.h", "src/profiles/lichuan_c/Records.cpp",
    "test/records_test.cpp", "src/profiles/lichuan_c/RecordChecks.cpp", "test/record_checks_test.cpp",
    "test/reviewed_records_test.cpp", "docs/records/lichuan_c_enable_mode1.record",
    "docs/records/lichuan_c_enable_mode1.md", "docs/records/lichuan_c_position_relative.record",
    "docs/records/lichuan_c_position_relative.md", "docs/records/lichuan_c_velocity_forward.record",
    "docs/records/lichuan_c_velocity_forward.md",
    "test/probe_records_test.cpp",
    "examples/common/ConfigurationRestore.h", "examples/common/ConfigurationRestore.cpp",
    "include/MotorControlCAN/profiles/lichuan_c/Communication.h",
    "src/profiles/lichuan_c/Communication.cpp", "src/profiles/lichuan_c/HeartbeatCommunication.cpp",
    "src/profiles/lichuan_c/NodeSetting.cpp", "test/node_setting_test.cpp",
    "include/MotorControlCAN/profiles/lichuan_c/MotionLimits.h", "src/profiles/lichuan_c/MotionLimits.cpp", "test/motion_limits_test.cpp",
    "include/MotorControlCAN/profiles/lichuan_c/InputSettings.h", "src/profiles/lichuan_c/InputSettings.cpp", "test/input_settings_test.cpp",
    "include/MotorControlCAN/profiles/lichuan_c/StopInput.h", "src/profiles/lichuan_c/StopInput.cpp", "test/stop_input_test.cpp",
    "test/communication_test.cpp", "test/heartbeat_communication_test.cpp",
    "CMakeLists.txt", "cmake/MotorControlCANConfig.cmake.in", "library.json",
    "LICENSE", "README.md", "CHANGELOG.md", "CONTRIBUTING.md", "SECURITY.md",
    "Doxyfile", ".clang-format", ".github/workflows/verify.yml",
    "docs/README.md", "docs/getting_started.md", "docs/verification.md", "docs/units_status.md", "docs/axis_contract.md", "docs/canopen_services.md", "docs/sync.md", "docs/reads.md", "docs/drive_actions.md", "docs/driver_settings.md", "docs/io_settings.md", "docs/tuning.md",
    "docs/native_application.md",
    "platformio.ini",
    "scripts/check_firmware.py",
    "scripts/pio_firmware.py",
    "docs/firmware_examples.md",
    "docs/adapters/esp_platform_sources.json",
    "test/firmware_probe_test.cpp",
    "test/esp_probe_platform_test.cpp",
    "test/firmware_build_test.py",
    "examples/common/firmware_sources.json",
    "examples/common/HardwareWatchdog.h",
    "examples/common/ApplicationIo.h",
    "examples/common/DriveIo.h",
    "examples/common/EspApplicationIo.h",
    "examples/common/EspWatchdog.h",
    "test/runtime_node_table_test.cpp", "examples/common/RuntimeNodeTable.h",
    "test/hardware_watchdog_test.cpp",
    "test/application_io_test.cpp",
    "test/board_io_runtime_test.cpp",
    "examples/common/HardwareWatchdog.cpp",
    "examples/common/RuntimeNodeTable.cpp",
    "examples/common/ProbeConsoleNodes.cpp",
    "examples/common/NodeSupervisor.cpp",
    "examples/common/SupervisedTransfer.cpp",
    "examples/common/SupervisorRecovery.cpp",
    "examples/common/CanRuntimeRepair.cpp",
    "examples/common/ProbeConsoleRepair.cpp",
    "examples/common/NodeSupervisor.h",
    "examples/common/SupervisedTransfer.h",
    "examples/common/SupervisorRecovery.h",
    "test/node_supervisor_test.cpp",
    "test/supervised_transfer_test.cpp",
    "test/supervisor_recovery_test.cpp",
    "examples/common/ApplicationIo.cpp",
    "examples/common/DriveIo.cpp",
    "examples/common/ProbeConsoleBoardIo.cpp",
    "examples/common/CanRuntimeBoardIo.cpp",
    "examples/common/EspApplicationIo.cpp",
    "examples/common/EspWatchdog.cpp",
    "examples/common/ProbeSync.h", "examples/common/ProbeSync.cpp", "examples/common/GroupStop.h", "examples/common/GroupStop.cpp", "examples/common/StopLine.h", "examples/common/StopLine.cpp", "test/stop_line_test.cpp", "test/probe_sync_console_test.cpp",
    "examples/common/FirmwareProbe.h",
    "examples/common/FirmwareProbe.cpp",
    "examples/common/FirmwareBoard.h",
    "examples/common/EspProbeMain.h",
    "examples/common/EspProbeMain.cpp",
    "examples/common/EspProbePlatform.h",
    "examples/common/EspProbePlatform.cpp",
    "examples/probe_cli/main.cpp",
    "examples/probe_cli/README.md",
    "examples/probe_idf/CMakeLists.txt",
    "examples/common/firmware_application.cmake",
    "examples/common/firmware_packages.cmake",
    "scripts/stage_firmware_packages.py",
    "examples/probe_idf/main/CMakeLists.txt",
    "examples/probe_idf/main/Kconfig.projbuild",
    "examples/probe_idf/main/main.cpp",
    "examples/probe_idf/README.md",
    "examples/probe_idf/sdkconfig.defaults",
    "test/idf_consumer/CMakeLists.txt",
    "test/idf_consumer/main/CMakeLists.txt",
    "test/idf_consumer/main/main.cpp",
    "test/idf_consumer/README.md",
    "test/idf_consumer/sdkconfig.defaults",
    "test/esp_platform_fake/driver/usb_serial_jtag.h",
    "test/esp_platform_fake/esp_idf_version.h",
    "test/esp_platform_fake/esp_timer.h",
    "test/esp_platform_fake/freertos/FreeRTOS.h",
    "test/esp_platform_fake/freertos/task.h",
    "test/esp_platform_fake/hal/usb_serial_jtag_ll.h",
    "test/esp_platform_fake/sdkconfig.h",
    "adapters/twai/TwaiAdapter.h", "adapters/twai/TwaiAdapter.cpp",
    "adapters/twai/IdfTwaiDriver.h", "adapters/twai/IdfTwaiDriver.cpp",
    "adapters/twai/CMakeLists.txt", "adapters/twai/README.md",
    "docs/adapters/twai_sdk.md", "docs/adapters/twai_sources.json", "scripts/check_twai_sdk.py",
    "test/twai_adapter_test.cpp", "test/twai_driver_test.cpp",
    "test/twai_sdk_compile/CMakeLists.txt", "test/twai_sdk_compile/main/CMakeLists.txt",
    "test/twai_sdk_compile/sdkconfig.defaults",
    "test/twai_sdk_compile/main/sizes.cpp",
    "include/MotorControlCAN/MotorControlCAN.h", "include/MotorControlCAN/Status.h", "include/MotorControlCAN/Timing.h",
    "include/MotorControlCAN/Endpoint.h", "include/MotorControlCAN/Version.h",
    "include/MotorControlCAN/Discovery.h", "src/Discovery.cpp", "test/discovery_test.cpp",
    "test/discovery_scan_test.cpp", "examples/common/DiscoveryScan.h", "examples/common/DiscoveryScan.cpp",
    "examples/discovery_preview/main.cpp", "examples/discovery_preview/CMakeLists.txt",
    "examples/discovery_preview/README.md", "docs/commissioning.md",
    "include/MotorControlCAN/Units.h", "src/Units.cpp", "test/units_test.cpp",
    "include/MotorControlCAN/Axis.h", "src/Axis.cpp", "test/axis_test.cpp", "test/ramp_time_test.cpp",
    "test/acceleration_ramp_test.cpp",
    "examples/units_preview/CMakeLists.txt", "examples/units_preview/main.cpp", "examples/units_preview/README.md",
    "include/MotorControlCAN/can/Frame.h", "src/Endpoint.cpp", "src/can/Frame.cpp",
    "include/MotorControlCAN/canopen/Sdo.h", "src/canopen/Sdo.cpp",
    "include/MotorControlCAN/canopen/SdoTransfer.h", "test/sdo_transfer_test.cpp",
    "src/canopen/SdoEvidence.h", "test/sdo_evidence_test.cpp",
    "src/profiles/lichuan_c/ProfileEvidence.h", "src/profiles/lichuan_c/ReadPlan.h",
    "src/profiles/lichuan_c/DriverReads.cpp", "src/profiles/lichuan_c/Tuning.cpp",
    "test/sdo_reconciliation_test.cpp",
    "include/MotorControlCAN/canopen/Sync.h", "src/canopen/Sync.cpp", "test/sync_test.cpp", "test/sync_owner_test.cpp",
    "include/MotorControlCAN/canopen/Network.h", "src/canopen/Network.cpp", "test/network_codec_test.cpp", "test/network_events_test.cpp",
    "adapters/canopennode/NetworkState.h", "adapters/canopennode/Network.cpp",
    "adapters/canopennode/Nmt.h", "adapters/canopennode/Nmt.cpp", "test/nmt_codec_test.cpp", "test/nmt_services_test.cpp",
    "include/MotorControlCAN/canopen/Pdo.h", "src/canopen/Pdo.cpp",
    "include/MotorControlCAN/canopen/PdoState.h", "include/MotorControlCAN/ReadOperation.h",
    "include/MotorControlCAN/profiles/lichuan_c/Reads.h", "src/profiles/lichuan_c/Reads.cpp",
    "include/MotorControlCAN/profiles/lichuan_c/State.h", "src/profiles/lichuan_c/State.cpp", "test/drive_state_test.cpp",
    "include/MotorControlCAN/ActionOperation.h", "include/MotorControlCAN/profiles/lichuan_c/Actions.h",
    "src/profiles/lichuan_c/Actions.cpp", "test/stop_action_test.cpp", "docs/stop_actions.md",
    "test/reference_action_test.cpp", "docs/fault_reference_actions.md", "test/enable_action_test.cpp",
    "test/alarm_clear_test.cpp", "test/counter_clear_test.cpp",
    "include/MotorControlCAN/profiles/lichuan_c/Position.h", "src/profiles/lichuan_c/Position.cpp",
    "test/position_parameters_test.cpp", "docs/position_parameters.md",
    "include/MotorControlCAN/VelocityOperation.h",
    "include/MotorControlCAN/HomeOperation.h",
    "include/MotorControlCAN/profiles/lichuan_c/Homing.h", "src/profiles/lichuan_c/Homing.cpp",
    "test/homing_test.cpp", "test/homing_action_test.cpp", "test/homing_owner_test.cpp",
    "docs/homing.md",
    "include/MotorControlCAN/profiles/lichuan_c/Velocity.h", "src/profiles/lichuan_c/Velocity.cpp",
    "examples/velocity_preview/main.cpp", "examples/velocity_preview/CMakeLists.txt",
    "examples/velocity_preview/README.md", "test/support/VelocityRig.h",
    "test/velocity_test.cpp", "test/velocity_owner_test.cpp", "test/velocity_change_test.cpp",
    "test/move_replacement_test.cpp", "test/axis_change_test.cpp", "test/motion_change_console_test.cpp", "test/move_change_console_test.cpp",
    "test/mode_probe_test.cpp", "test/position_change_test.cpp", "docs/velocity.md",
    "include/MotorControlCAN/MoveOperation.h", "test/move_absolute_test.cpp",
    "test/move_relative_test.cpp", "test/move_common_test.cpp", "test/support/MoveRig.h",
    "test/move_angle_test.cpp", "examples/angle_preview/main.cpp",
    "examples/angle_preview/CMakeLists.txt", "examples/angle_preview/README.md",
    "examples/position_preview/main.cpp", "examples/position_preview/CMakeLists.txt", "examples/position_preview/README.md",
    "adapters/owner/CanBusTypes.h", "adapters/owner/CanBusOwner.h", "adapters/owner/CanBusOwner.cpp", "adapters/owner/CMakeLists.txt", "adapters/owner/README.md", "examples/common/CMakeLists.txt",
    "adapters/owner/CanBusDiagnostics.cpp", "adapters/owner/OwnerCounters.h", "test/can_bus_health_test.cpp",
    "adapters/owner/IdentifierPlan.h", "test/mixed_protocol_test.cpp",
    "examples/common/DeviceEvidence.h", "examples/common/DeviceEvidence.cpp",
    "examples/device_evidence/CMakeLists.txt", "examples/device_evidence/main.cpp", "examples/device_evidence/README.md",
    "test/device_evidence_test.cpp",
    "examples/common/ProbeApp.h", "examples/common/ProbeApp.cpp",
    "examples/common/ProbeAppLocal.cpp", "examples/common/ProbeConsole.h", "examples/common/ProbeConsole.cpp",
    "examples/common/AxisSettingsStore.h", "examples/common/AxisSettingsStore.cpp", "examples/common/StartupChecks.h",
    "examples/common/StartupChecks.cpp", "examples/common/ApplicationEventLog.h", "examples/common/ApplicationEventLog.cpp",
    "examples/common/EspApplicationStore.h", "examples/common/EspApplicationStore.cpp", "examples/common/ProbeConsoleStartup.cpp",
    "test/prompt70_settings_test.cpp", "test/application_event_log_test.cpp", "test/startup_checks_test.cpp", "test/prompt70_console_test.cpp",
    "examples/common/ProbeConsoleRecords.cpp", "examples/common/RecordStore.h", "examples/common/RecordStore.cpp", "examples/common/EspRecordStore.h", "examples/common/EspRecordStore.cpp", "test/record_console_test.cpp",
    "examples/common/ProbeConsoleMotion.cpp", "examples/common/ProbeConsoleText.h", "examples/common/ProbeMotion.h", "examples/common/ProbeMotion.cpp", "examples/common/MotionIntent.h", "examples/common/MotionIntent.cpp", "test/motion_console_test.cpp", "test/motion_intent_test.cpp", "test/probe_motion_actions_test.cpp",
    "examples/common/ProbeDevice.h", "examples/common/ProbeDevice.cpp", "examples/common/ProbeSettings.h", "examples/common/ProbeSettings.cpp", "examples/common/ProbeCommissioning.h", "examples/common/ProbeCommissioning.cpp", "test/probe_commissioning_app_test.cpp", "test/probe_device_console_test.cpp", "test/probe_settings_app_test.cpp",
    "docs/cli_contract.md", "test/probe_app_local_test.cpp", "test/probe_console_test.cpp", "test/console_protocol_test.py",
    "examples/common/ProbePlatform.h", "examples/common/ProbePlatform.cpp", "test/probe_app_test.cpp",
    "examples/native_probe/CMakeLists.txt", "examples/native_probe/main.cpp", "examples/native_probe/README.md",
    "examples/native_probe/FakeTransport.h", "examples/native_probe/FakeTransport.cpp",
    "examples/owner_preview/main.cpp", "examples/owner_preview/CMakeLists.txt", "examples/owner_preview/README.md",
    "examples/action_preview/main.cpp", "examples/action_preview/CMakeLists.txt", "examples/action_preview/README.md",
    "test/can_bus_owner_test.cpp", "test/can_bus_recovery_test.cpp",
    "test/reads_test.cpp", "test/driver_settings_test.cpp", "test/io_settings_test.cpp", "test/settings_write_test.cpp", "test/settings_owner_test.cpp", "test/tuning_test.cpp",
    "include/MotorControlCAN/profiles/lichuan_c/Tuning.h",
    "include/MotorControlCAN/profiles/lichuan_c/IoSettings.h", "include/MotorControlCAN/profiles/lichuan_c/Settings.h", "src/profiles/lichuan_c/Settings.cpp",
    "examples/io_settings_preview/main.cpp", "examples/io_settings_preview/CMakeLists.txt", "examples/io_settings_preview/README.md",
    "examples/pdo_configuration_preview/main.cpp", "examples/pdo_configuration_preview/CMakeLists.txt", "examples/pdo_configuration_preview/README.md",
    "include/MotorControlCAN/profiles/lichuan_c/DriverSettings.h",
    "examples/driver_settings_preview/main.cpp", "examples/driver_settings_preview/CMakeLists.txt", "examples/driver_settings_preview/README.md", "examples/reads_preview/main.cpp", "examples/reads_preview/CMakeLists.txt", "examples/reads_preview/README.md",
    "include/MotorControlCAN/profiles/lichuan_c/Pdo.h", "adapters/canopennode/PdoState.h",
    "adapters/canopennode/Pdo.cpp", "test/pdo_codec_test.cpp", "test/pdo_observations_test.cpp",
    "adapters/canopennode/CMakeLists.txt", "adapters/canopennode/SdoClient.h",
    "adapters/canopennode/SdoClient.cpp", "adapters/canopennode/CO_driver_target.h",
    "adapters/canopennode/Driver.cpp",
    "test/frame_test.cpp", "test/sdo_codec_test.cpp", "test/sdo_adapter_test.cpp",
    "scripts/verify.py", "scripts/check_repository.py", "scripts/generate_version.py",
    "scripts/export_package.py", "scripts/check_promptset.py", "scripts/hil.py",
    "scripts/hil_campaign.py", "scripts/hil_instruments.py", "scripts/hil_observations.py",
    "scripts/hil_plan.py", "scripts/hil_rehearsal.py", "test/hil_campaign_test.py",
    "scripts/check_lichuan_ledger.py", "scripts/doxygen_filter.py",
    "scripts/generate_lichuan_objects.py", "scripts/generate_lichuan_objects_test.py",
    "docs/reference/lichuan_objects.json", "docs/reference/lichuan_generated.md",
    "include/MotorControlCAN/profiles/lichuan_c/Types.h",
    "include/MotorControlCAN/profiles/lichuan_c/Objects.h",
    "include/MotorControlCAN/profiles/lichuan_c/Catalogue.h", "test/objects_test.cpp",
    "scripts/check_promptset_test.py", "scripts/check_lichuan_ledger_test.py",
    "test/support/OwnerRig.h", "test/support/ReferenceRig.h",
    "test/CMakeLists.txt", "test/core_test.cpp", "test/api_ownership_test.cpp",
    "test/multidrive_contract_test.cpp", "test/version_test.py", "test/package_test.py",
    "test/repository_test.py", "test/verification_test.py", "test/documentation_test.py",
    "test/installed_consumer/CMakeLists.txt",
    "test/installed_consumer/main.cpp", "experiments/canopen_service_fit/CMakeLists.txt",
}
CHECKS = {
    "lichuan_operations": ("scripts/check_lichuan_operations.py", []),
    "version_generated": ("scripts/generate_version.py", ["check"]),
    "objects_generated": ("scripts/generate_lichuan_objects.py", ["--check"]),
    "repository_checks": ("scripts/check_repository.py", []),
    "planning_integrity": ("scripts/check_promptset.py", []),
}


def read(path, errors):
    try:
        return path.read_text(encoding="utf-8")
    except (OSError, UnicodeError) as error:
        errors.append(f"{path}: {error}")
        return ""


def metadata_checks(root, errors):
    try:
        metadata = json.loads((root / "library.json").read_text(encoding="utf-8"))
        if not isinstance(metadata, dict):
            raise ValueError("must contain a JSON object")
        expected = version_header(metadata)
    except (OSError, UnicodeError, ValueError) as error:
        errors.append(f"library.json: {error}")
        return
    if read(root / "include/MotorControlCAN/Version.h", errors) != expected:
        errors.append("Version.h is missing or stale; run python scripts/generate_version.py sync")
    for field, expected_value in (("name", "MotorControl-CAN"), ("license", "MIT"),
                                  ("platforms", "*"), ("frameworks", "*")):
        if metadata.get(field) != expected_value:
            errors.append(f"library.json: {field} must be {expected_value!r}")
    for section, expected_value in (
            ("build", {"includeDir": "include", "srcDir": "src"}),
            ("homepage", "https://github.com/janhavelka/MotorControl-CAN"),
            ("repository", {"type": "git", "url": "https://github.com/janhavelka/MotorControl-CAN.git"})):
        if metadata.get(section) != expected_value:
            errors.append(f"library.json: invalid {section} identity/layout")
    if metadata.get("headers") != ["MotorControlCAN/MotorControlCAN.h"]:
        errors.append("library.json: headers must name the implemented umbrella header")
    if metadata.get("authors") != [
            {"name": "THYMOS Solution s.r.o.", "email": "info@thymos.cz",
             "url": "https://www.thymos.cz"},
            {"name": "Jan Havelka", "email": "info@thymos.cz",
             "url": "https://www.thymos.cz", "maintainer": True}]:
        errors.append("library.json: authors must be THYMOS Solution s.r.o. and "
                      "Jan Havelka (maintainer) with info@thymos.cz and https://www.thymos.cz")
    export = metadata.get("export")
    entries = export.get("include") if isinstance(export, dict) else None
    if (not isinstance(entries, list) or any(not isinstance(item, str) for item in entries)
            or len(entries) != len(EXPORTS) or set(entries) != EXPORTS
            or set(export) != {"include"}):
        errors.append("library.json: export.include must contain exactly the reviewed core allowlist")
    else:
        for entry in entries:
            if not (root / entry).exists():
                errors.append(f"library.json: missing exported package path {entry}")


def test_sources(root):
    return sorted((root / "test").glob("*_test.cpp")), sorted(
        [*(root / "test").glob("*_test.py"), *(root / "scripts").glob("*_test.py")])


def registration_checks(root, errors):
    # This is the repository's explicit NAME/COMMAND convention, not a CMake
    # interpreter. The generated CTest inventory is checked separately below.
    cmake = read(root / "test/CMakeLists.txt", errors)
    cmake = re.sub(r"#[^\n]*", "", cmake)
    registrations = re.findall(r"add_test\s*\(\s*NAME\s+(\w+)\s+COMMAND\s+([^)]*)\)", cmake)
    by_name = dict(registrations)
    if len(by_name) != len(registrations):
        errors.append("test/CMakeLists.txt: duplicate test names")
    native, python = test_sources(root)
    for source in native:
        target = source.stem
        name = target[:-5]
        if not re.search(r"add_executable\s*\(\s*" + re.escape(target) + r"\s+" +
                         re.escape(source.name) + r"\s*\)", cmake):
            errors.append(f"test/CMakeLists.txt: missing explicit executable for {source.name}")
        if by_name.get(name, "").strip(' \n\r\t"') not in (target, "$<TARGET_FILE:" + target + ">"):
            errors.append(f"test/CMakeLists.txt: missing or wrong native registration {name}")
    for source in python:
        if not any(source.name in command for _, command in registrations):
            errors.append(f"test/CMakeLists.txt: unregistered Python test {source.relative_to(root).as_posix()}")
    for name, (script, _) in CHECKS.items():
        if Path(script).name not in by_name.get(name, ""):
            errors.append(f"test/CMakeLists.txt: missing required registration {name}")


def inventory_checks(root, listing, build, errors):
    if not isinstance(listing, dict) or not isinstance(listing.get("tests"), list):
        errors.append("CTest inventory: expected a JSON object containing tests")
        return
    tests = listing["tests"]
    if not tests or any(not isinstance(test, dict) or not isinstance(test.get("name"), str)
                        or not isinstance(test.get("command"), list)
                        or not all(isinstance(arg, str) for arg in test["command"])
                        or not isinstance(test.get("properties", []), list) for test in tests):
        errors.append("CTest inventory: missing or malformed tests/commands/properties")
        return
    by_name = {test["name"]: test for test in tests}
    if len(by_name) != len(tests):
        errors.append("CTest inventory: duplicate test names")
    for test in tests:
        labels = []
        for prop in test.get("properties", []):
            if not isinstance(prop, dict) or "name" not in prop or "value" not in prop:
                errors.append(f"CTest inventory: malformed property on {test['name']}")
                continue
            if prop["name"] == "LABELS":
                if not isinstance(prop["value"], list) or not all(isinstance(label, str) for label in prop["value"]):
                    errors.append(f"CTest inventory: malformed LABELS on {test['name']}")
                else:
                    labels.extend(prop["value"])
            if ((prop["name"] in ("DISABLED", "WILL_FAIL", "PASS_REGULAR_EXPRESSION",
                                  "SKIP_REGULAR_EXPRESSION") and prop["value"])
                    or prop["name"] == "SKIP_RETURN_CODE"):
                errors.append(f"CTest inventory: {test['name']} bypasses failures with {prop['name']}")
            if prop["name"] in ("ENVIRONMENT", "ENVIRONMENT_MODIFICATION"):
                values = prop["value"] if isinstance(prop["value"], list) else str(prop["value"]).split(";")
                if any(str(value).partition("=")[0].upper() == "PYTHONOPTIMIZE" for value in values):
                    errors.append(f"CTest inventory: {test['name']} overrides PYTHONOPTIMIZE")
        requires_full = test["name"] in ("package_contract", "documentation_contract")
        if ("full" in labels) != requires_full:
            errors.append(f"CTest inventory: full label is required only on package_contract and "
                          f"documentation_contract; wrong labels on {test['name']}")
    native, python = test_sources(root)
    suffix = ".exe" if sys.platform == "win32" else ""
    binaries = {path.stem[:-5]: build / "test" / (path.stem + suffix) for path in native}
    binaries["canopen_service_fit"] = build / "test/fit_stack" / ("canopen_service_fit" + suffix)

    def same_path(argument, expected):
        # A literal match needs no filesystem walk. Resolve aliases when the
        # spellings differ, including paths in relocated build directories.
        return argument == str(expected) or Path(argument).resolve() == expected.resolve()

    for name, path in binaries.items():
        command = by_name.get(name, {}).get("command", [])
        if len(command) != 1 or not same_path(command[0], path):
            errors.append(f"CTest inventory: missing or wrong native command for {name}: expected {path}")

    def python_command(test, script, arguments):
        command = test.get("command", [])
        correct = (len(command) >= 2 and same_path(command[0], Path(sys.executable))
                   and same_path(command[1], script))
        if not correct or (arguments is not None and command[2:] != arguments):
            errors.append(f"CTest inventory: missing or wrong Python command for {script.relative_to(root).as_posix()}")

    # Keep duplicate registrations visible without resolving every command
    # again for each Python source.
    by_script = {}
    for test in tests:
        command = test["command"]
        if len(command) > 1:
            by_script.setdefault(Path(command[1]).resolve(), []).append(test)
    for source in python:
        matches = by_script.get(source.resolve(), [])
        if len(matches) != 1:
            errors.append(f"CTest inventory: expected exactly one registration for {source.relative_to(root).as_posix()}")
            continue
        if source.name == "package_test.py":
            python_command(matches[0], source, None)
            args = matches[0]["command"][2:]
            if len(args) != 4 or args[::2] != ["--cmake", "--compiler"]:
                errors.append("CTest inventory: package_test.py requires explicit --cmake and --compiler")
        elif source.name == "sync_watch_test.py":
            producer = build / "test" / ("pdo_watch_test" + suffix)
            python_command(matches[0], source, None)
            arguments = matches[0]["command"][2:]
            if len(arguments) != 1 or Path(arguments[0]).resolve() != producer.resolve():
                errors.append("CTest inventory: missing or wrong Python command for test/sync_watch_test.py")
        elif source.name == "bench_console_native_test.py":
            native_probe = next((test["command"][0] for test in tests
                                 if test["name"] == "native_probe" and test["command"]), "")
            if not native_probe:
                errors.append("CTest inventory: Python client requires native_probe producer")
            python_command(matches[0], source, [native_probe])
        elif source.name == "console_protocol_test.py":
            # Transcript validation must invoke the actual built shared console.
            native_probe = next((test["command"][0] for test in tests
                                 if test["name"] == "native_probe" and test["command"]), "")
            if not native_probe:
                errors.append("CTest inventory: console transcript requires native_probe")
            python_command(matches[0], source, None)
            arguments = matches[0]["command"][2:]
            producer = build / "test" / ("probe_console_test" + suffix)
            motion = build / "test" / ("motion_console_test" + suffix)
            if (len(arguments) != 3 or Path(arguments[0]).resolve() != producer.resolve()
                    or not native_probe or Path(arguments[1]).resolve() != Path(native_probe).resolve()
                    or Path(arguments[2]).resolve() != motion.resolve()):
                errors.append("CTest inventory: missing or wrong Python command for test/console_protocol_test.py")
        else:
            python_command(matches[0], source, [])
    for name, (script, arguments) in CHECKS.items():
        python_command(by_name.get(name, {}), root / script, arguments)


# Prompt 58: the console reaches measured records only through ProbeMotion's record API, never through
# the record storage it attaches. These names belong to that storage and to ProbeMotion's implementation.
RECORD_STORAGE_NAMES = ("AxisRecords", "RecordEntry", "records_", ".slots[")


def record_api_checks(root, errors):
    for path in sorted((root / "examples/common").glob("ProbeConsole*.cpp")):
        code = re.sub(r"//[^\n]*|/\*[\s\S]*?\*/", " ", read(path, errors))
        for name in RECORD_STORAGE_NAMES:
            if name in code:
                errors.append(f"{path.relative_to(root).as_posix()}: the console names record storage "
                              f"({name}); use ProbeMotion's record API")


# Prompt 60: the console and its shared intent place the library's ramp conversion and never compute
# their own; prepareAccelerationRamp holds the measured law's gates.
CONVERSION_NAMES = ("prepareRampTime", "convertAcceleration")


def conversion_api_checks(root, errors):
    paths = sorted((root / "examples/common").glob("ProbeConsole*.cpp")) + [root / "examples/common/MotionIntent.cpp"]
    for path in paths:
        if not path.is_file():
            continue
        code = re.sub(r"//[^\n]*|/\*[\s\S]*?\*/", " ", read(path, errors))
        for name in CONVERSION_NAMES:
            if name in code:
                errors.append(f"{path.relative_to(root).as_posix()}: the console converts an acceleration itself "
                              f"({name}); use LICHUAN_C::prepareAccelerationRamp")


def missing_files(root):
    """Read each required directory once per check, including after a fixture edit."""
    directories = {}
    for relative in REQUIRED:
        directory, _, name = relative.rpartition("/")
        directories.setdefault(directory, set()).add(name)
    missing = []
    for directory, names in directories.items():
        parent = root / directory
        try:
            with os.scandir(parent) as entries:
                for entry in entries:
                    if entry.name in names and entry.is_file():
                        names.remove(entry.name)
        except OSError:
            # A directory can be searchable without allowing enumeration.
            pass
        # Preserve the filesystem's case and symlink semantics on a miss.
        for name in names:
            if not (parent / name).is_file():
                missing.append(f"{directory}/{name}" if directory else name)
    return sorted(missing)


def check(root, listing=None, build=None):
    """Return actionable diagnostics; never mutate source or generated output."""
    root = Path(root).resolve()
    errors = [f"missing required repository/package file: {relative}" for relative in missing_files(root)]
    metadata_checks(root, errors)
    registration_checks(root, errors)
    record_api_checks(root, errors)
    conversion_api_checks(root, errors)
    if listing is not None:
        if build is None:
            errors.append("CTest inventory: --build-dir is required with --ctest-json")
        else:
            inventory_checks(root, listing, Path(build).resolve(), errors)
    return errors


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--ctest-json", type=Path)
    parser.add_argument("--build-dir", type=Path)
    args = parser.parse_args(argv)
    try:
        listing = json.loads(args.ctest_json.read_text(encoding="utf-8")) if args.ctest_json else None
        if args.ctest_json and not isinstance(listing, dict):
            raise ValueError("CTest inventory must be a JSON object")
        errors = check(args.root, listing, args.build_dir)
    except (OSError, UnicodeError, ValueError) as error:
        errors = [f"repository check input: {error}"]
    for error in errors:
        print(error, file=sys.stderr)
    print(f"Repository checks: {'FAIL' if errors else 'PASS'}")
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
