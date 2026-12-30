#!/usr/bin/env python3
"""Exercise repository-check failures in small disposable package fixtures."""

import contextlib
import copy
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import check_repository as checker


# Independent fixture inventory: deleting a checker rule must not weaken tests.
FILES = {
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
    "docs/README.md", "docs/getting_started.md", "docs/verification.md", "docs/units_status.md", "docs/axis_contract.md", "docs/canopen_services.md", "docs/sync.md", "docs/reads.md", "docs/drive_actions.md", "docs/driver_settings.md", "docs/io_settings.md", "docs/tuning.md", "docs/commissioning.md",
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
    "examples/common/AxisSettingsStore.h", "examples/common/AxisSettingsStore.cpp", "examples/common/StartupChecks.h",
    "examples/common/StartupChecks.cpp", "examples/common/ApplicationEventLog.h", "examples/common/ApplicationEventLog.cpp",
    "examples/common/EspApplicationStore.h", "examples/common/EspApplicationStore.cpp", "examples/common/ProbeConsoleStartup.cpp",
    "test/prompt70_settings_test.cpp", "test/application_event_log_test.cpp", "test/startup_checks_test.cpp", "test/prompt70_console_test.cpp",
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
    "scripts/verify.py", "scripts/check_repository.py", "scripts/generate_version.py", "scripts/hil.py",
    "scripts/hil_plan.py", "scripts/hil_instruments.py", "scripts/hil_campaign.py",
    "scripts/hil_observations.py", "scripts/hil_rehearsal.py", "test/hil_campaign_test.py",
    "scripts/export_package.py", "scripts/check_promptset.py",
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
EXPORTS = ["include/", "src/", "cmake/", "CMakeLists.txt", "library.json", "LICENSE",
           "README.md", "CHANGELOG.md", "docs/getting_started.md", "docs/units_status.md", "docs/axis_contract.md", "docs/canopen_services.md", "docs/sync.md", "docs/reads.md", "docs/drive_actions.md", "docs/position_parameters.md", "docs/driver_settings.md", "docs/io_settings.md", "docs/tuning.md", "docs/commissioning.md"]


class RepositoryTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="MotorControlCAN checker ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.build = self.root / "isolated build"
        # Each test owns a fresh tree. Create each parent once instead of
        # provoking a mkdir failure and stat for every sibling fixture.
        self.parents = {self.root}
        for relative in FILES:
            self.write(relative, "fixture\n")
        self.metadata = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))
        self.metadata["export"]["include"] = EXPORTS.copy()
        self.write_metadata()
        self.write("include/MotorControlCAN/Version.h",
                   (ROOT / "include/MotorControlCAN/Version.h").read_text(encoding="utf-8"))
        self.registrations = []
        self.tests = []
        suffix = ".exe" if sys.platform == "win32" else ""
        for name in ("node_supervisor", "supervised_transfer", "supervisor_recovery", "mixed_protocol",
                     "core", "velocity_change", "move_replacement", "axis_change", "motion_change_console", "move_change_console", "mode_probe", "position_change", "sync", "sync_owner", "probe_sync_console", "stop_line", "runtime_node_table", "application_io", "board_io_runtime", "hardware_watchdog", "fieldcore_consumer", "combined_contract", "motion_intent", "motion_console", "probe_motion_actions", "probe_commissioning_app", "probe_settings_app", "probe_device_console", "probe_console", "probe_app_local", "persistence", "records", "record_checks", "reviewed_records", "probe_records", "record_console", "configuration_restore", "communication", "heartbeat_communication", "node_setting", "discovery", "discovery_scan", "discovery_preview", "firmware_probe", "esp_probe_platform", "twai_adapter", "twai_driver", "units", "axis", "ramp_time", "acceleration_ramp", "frame", "sdo_codec", "sdo_adapter", "sdo_transfer", "sdo_evidence", "sdo_reconciliation", "network_codec", "network_events", "nmt_codec", "nmt_services", "pdo_codec", "pdo_observations", "reads", "drive_state", "stop_action", "enable_action", "move_absolute", "move_relative", "move_common", "move_angle", "velocity", "velocity_owner", "homing", "homing_action", "homing_owner", "velocity_preview", "angle_preview", "action_preview", "reference_action", "alarm_clear", "counter_clear", "position_parameters", "position_preview", "driver_settings", "io_settings", "stop_input", "motion_limits", "input_settings", "settings_write", "settings_owner", "tuning", "can_bus_owner", "can_bus_recovery", "can_bus_health", "probe_app", "device_evidence", "owner_preview", "io_settings_preview", "driver_settings_preview", "objects", "api_ownership", "multidrive_contract", "prompt70_settings", "application_event_log", "startup_checks", "prompt70_console"):
            self.registrations.append(f"add_executable({name}_test {name}_test.cpp)\n"
                                      f"add_test(NAME {name} COMMAND {name}_test)\n")
            self.tests.append({"name": name, "command": [str(self.build / "test" / (name + "_test" + suffix))]})
        self.tests.append({"name": "native_probe", "command": [str(self.build / "native" / ("native_probe" + suffix)), "--fake"]})
        self.tests.append({"name": "canopen_service_fit", "command": [
            str(self.build / "test/fit_stack" / ("canopen_service_fit" + suffix))]})
        for name, relative, args in (
                ("lichuan_operations", "scripts/check_lichuan_operations.py", []),
                ("lichuan_operations_contract", "test/lichuan_operations_test.py", []),
                ("version_generated", "scripts/generate_version.py", ["check"]),
                ("objects_generated", "scripts/generate_lichuan_objects.py", ["--check"]),
                ("objects_generator_contract", "scripts/generate_lichuan_objects_test.py", []),
                ("repository_checks", "scripts/check_repository.py", []),
                ("planning_integrity", "scripts/check_promptset.py", []),
                ("hil_campaign", "test/hil_campaign_test.py", []),
                ("version_contract", "test/version_test.py", []),
                ("bench_console_native", "test/bench_console_native_test.py", [str(self.build / "native" / ("native_probe" + suffix))]),
                ("sync_watch_contract", "test/sync_watch_test.py", [str(self.build / "test" / ("pdo_watch_test" + suffix))]),
                ("bench_console_contract", "test/bench_console_test.py", []),
                ("bench_console_adversarial", "test/bench_console_adversarial_test.py", []),
                ("bench_probe_cli", "test/bench_probe_cli_test.py", []),
                ("bench_evidence", "test/bench_evidence_test.py", []),
                ("bench_campaign_plans", "test/bench_campaign_plans_test.py", []),
                ("bench_campaign_adversarial", "test/bench_campaign_adversarial_test.py", []),
                ("bench_session", "test/bench_session_test.py", []),
                ("console_protocol", "test/console_protocol_test.py", [str(self.build / "test" / ("probe_console_test" + suffix)), str(self.build / "native" / ("native_probe" + suffix)), str(self.build / "test" / ("motion_console_test" + suffix))]),
                ("repository_contract", "test/repository_test.py", []),
                ("verification_contract", "test/verification_test.py", []),
                ("firmware_build_contract", "test/firmware_build_test.py", []),
                ("documentation_contract", "test/documentation_test.py", []),
                ("planning_validator_contract", "scripts/check_promptset_test.py", []),
                ("ledger_validator_contract", "scripts/check_lichuan_ledger_test.py", []),
                ("package_contract", "test/package_test.py", ["--cmake", "/tools/cmake", "--compiler", "/tools/c++"])):
            self.registrations.append('add_test(NAME ' + name + ' COMMAND "${Python3_EXECUTABLE}" '
                                      '"${PROJECT_SOURCE_DIR}/' + relative + '" ' + ' '.join(args) + ')\n')
            self.tests.append({"name": name, "command": [sys.executable, str(self.root / relative), *args]})
            if name in ("package_contract", "documentation_contract"):
                labels = ["full", "docs"] if name == "documentation_contract" else ["full"]
                self.tests[-1]["properties"] = [{"name": "LABELS", "value": labels}]
        self.write("test/CMakeLists.txt", "".join(self.registrations))

    def write(self, relative, content):
        path = self.root / relative
        if path.parent not in self.parents:
            path.parent.mkdir(parents=True, exist_ok=True)
            self.parents.add(path.parent)
        path.write_text(content, encoding="utf-8")
        return path

    def write_metadata(self):
        self.write("library.json", json.dumps(self.metadata))

    def check(self, inventory=False):
        return checker.check(self.root, {"tests": self.tests} if inventory else None, self.build)

    def assert_failure(self, expected, inventory=False):
        findings = self.check(inventory)
        self.assertTrue(any(expected in finding for finding in findings), findings)

    def test_current_fixture_passes_source_and_actual_command_inventory(self):
        self.assertEqual(self.check(), [])
        self.assertEqual(self.check(True), [])

    def test_console_reaches_records_only_through_the_motion_api(self):
        # Prompt 58: a console route that edits record storage directly is refused; a comment is not code.
        self.write("examples/common/ProbeConsoleRecords.cpp",
                   "// AxisRecords are ProbeMotion's.\nvoid f() { motion->loadRecord(); }\n")
        self.assertEqual(self.check(), [])
        for name in ("AxisRecords", "RecordEntry", "records_", ".slots["):
            self.write("examples/common/ProbeConsoleRecords.cpp", "void f() { x" + name + "; }\n")
            self.assertTrue(any("names record storage (" + name + ")" in e for e in self.check()), name)

    def test_console_converts_accelerations_only_through_the_profile(self):
        # Prompt 60: the console places prepareAccelerationRamp's result; a comment is not code.
        self.write("examples/common/ProbeConsoleMotion.cpp",
                   "// not prepareRampTime\nvoid f() { L::prepareAccelerationRamp(); }\n")
        self.assertEqual(self.check(), [])
        for name in ("prepareRampTime", "convertAcceleration"):
            for path in ("examples/common/ProbeConsoleMotion.cpp", "examples/common/MotionIntent.cpp"):
                with self.subTest(name=name, path=path):
                    self.write(path, "void f() { M::" + name + "(); }\n")
                    self.assertTrue(any("converts an acceleration itself (" + name + ")" in e
                                        for e in self.check()), name)
                    self.write(path, "fixture\n")

    def test_each_required_file_is_enforced_independently(self):
        for relative in sorted(FILES):
            with self.subTest(path=relative):
                path = self.root / relative
                original = path.read_bytes()
                path.unlink()
                self.assert_failure("missing required repository/package file: " + relative)
                path.write_bytes(original)

    def test_stale_version_fails_without_overwriting(self):
        self.metadata["version"] = "0.1.1"
        self.write_metadata()
        path = self.root / "include/MotorControlCAN/Version.h"
        original = path.read_bytes()
        self.assert_failure("Version.h is missing or stale")
        self.assertEqual(path.read_bytes(), original)

    def test_invalid_manifest_values_report_useful_errors(self):
        original = copy.deepcopy(self.metadata)
        cases = (("name", "Other", "name must"), ("version", "1.02.3", "version must"),
                 ("build", [], "invalid build"), ("repository", None, "invalid repository"),
                 ("authors", [None], "maintainer"), ("headers", [], "umbrella header"),
                 ("frameworks", ["arduino"], "frameworks must"),
                 ("platforms", ["espressif32"], "platforms must"),
                 ("export", [], "reviewed core allowlist"),
                 ("export", {"include": [None]}, "reviewed core allowlist"))
        for field, value, expected in cases:
            with self.subTest(field=field, value=value):
                self.metadata = copy.deepcopy(original)
                self.metadata[field] = value
                self.write_metadata()
                self.assert_failure(expected)
        for value in ("[]", "null", "{invalid"):
            self.write("library.json", value)
            self.assert_failure("library.json:")

    def test_export_cannot_omit_or_add_or_duplicate_paths(self):
        for entries in (EXPORTS[1:], EXPORTS + ["docs/reference/"],
                        EXPORTS + ["LICENSE"], ["../outside"]):
            with self.subTest(entries=entries):
                self.metadata["export"]["include"] = entries
                self.write_metadata()
                self.assert_failure("reviewed core allowlist")

    def test_unregistered_native_and_python_files_fail(self):
        self.write("test/new_test.cpp", "int main() {}\n")
        self.assert_failure("new_test.cpp")
        for relative in ("test/new_test.py", "scripts/new_test.py"):
            with self.subTest(relative=relative):
                self.write(relative, "print('test')\n")
                self.assert_failure("unregistered Python test " + relative)

    def test_commented_registration_does_not_count(self):
        self.write("test/CMakeLists.txt", "".join(
            "# " + entry.replace("\n", "\n# ") for entry in self.registrations))
        self.assert_failure("missing or wrong native registration core")
        self.assert_failure("unregistered Python test test/version_test.py")

    def test_actual_inventory_missing_or_misdirected_tests_fail(self):
        original = copy.deepcopy(self.tests)
        for name in ("core", "version_contract", "canopen_service_fit", "planning_integrity"):
            with self.subTest(name=name):
                self.tests = [test for test in original if test["name"] != name]
                self.assertTrue(self.check(True))
        self.tests = copy.deepcopy(original)
        core = next(test for test in self.tests if test["name"] == "core")
        core["command"] = [str(self.build / "core_test")]
        self.assert_failure("wrong native command for core", True)
        self.tests = copy.deepcopy(original)
        generated = next(test for test in self.tests if test["name"] == "version_generated")
        generated["command"][-1] = "sync"
        self.assert_failure("wrong Python command for scripts/generate_version.py", True)

    def test_python_command_must_use_current_interpreter_without_extra_args(self):
        original = copy.deepcopy(self.tests)
        target = next(test for test in self.tests if test["name"] == "version_contract")
        target["command"][0] = str(self.root / "fake-python")
        self.assert_failure("wrong Python command for test/version_test.py", True)
        self.tests = original
        target = next(test for test in self.tests if test["name"] == "version_contract")
        target["command"].append("--skip")
        self.assert_failure("wrong Python command for test/version_test.py", True)

    def test_console_transcript_requires_the_real_built_producer(self):
        target = next(test for test in self.tests if test["name"] == "console_protocol")
        target["command"][2] = str(self.root / "wrong_console_test")
        self.assert_failure("wrong Python command for test/console_protocol_test.py", True)
        target["command"].pop()
        self.assert_failure("wrong Python command for test/console_protocol_test.py", True)

    def test_motion_transcript_requires_the_real_built_producer(self):
        target = next(test for test in self.tests if test["name"] == "console_protocol")
        target["command"][4] = str(self.root / "wrong_motion_test")
        self.assert_failure("wrong Python command for test/console_protocol_test.py", True)

    def test_compact_watch_requires_real_native_producer(self):
        target = next(test for test in self.tests if test["name"] == "sync_watch_contract")
        target["command"][2] = str(self.root / "copied_watch_fixture")
        self.assert_failure("wrong Python command for test/sync_watch_test.py", True)
        target["command"].pop()
        self.assert_failure("wrong Python command for test/sync_watch_test.py", True)

    def test_python_client_requires_real_native_console_producer(self):
        target = next(test for test in self.tests if test["name"] == "bench_console_native")
        target["command"][2] = str(self.root / "copied_success_fixture")
        self.assert_failure("wrong Python command for test/bench_console_native_test.py", True)
        target["command"].pop()
        self.assert_failure("wrong Python command for test/bench_console_native_test.py", True)

    def test_missing_console_producer_has_useful_inventory_diagnostics(self):
        producer = self.root / "test/probe_console_test.cpp"
        producer.unlink()
        self.assert_failure("missing required repository/package file: test/probe_console_test.cpp", True)
        producer.mkdir()
        self.assert_failure("missing required repository/package file: test/probe_console_test.cpp", True)

    def test_duplicate_inventory_names_and_script_registrations_fail(self):
        self.tests.append(copy.deepcopy(self.tests[0]))
        self.assert_failure("duplicate test names", True)
        duplicate = copy.deepcopy(next(test for test in self.tests if test["name"] == "version_contract"))
        duplicate["name"] = "version_again"
        self.tests.append(duplicate)
        self.assert_failure("exactly one registration for test/version_test.py", True)
        duplicate["command"][1] = str(self.root / "scripts" / ".." / "test/version_test.py")
        self.assert_failure("exactly one registration for test/version_test.py", True)

    def test_failure_and_skip_bypasses_are_rejected(self):
        for property_name, value in (("DISABLED", True), ("WILL_FAIL", True),
                                     ("PASS_REGULAR_EXPRESSION", ["PASS"]),
                                     ("SKIP_REGULAR_EXPRESSION", [".*"]), ("SKIP_RETURN_CODE", 77)):
            with self.subTest(property_name=property_name):
                self.tests[0]["properties"] = [{"name": property_name, "value": value}]
                self.assert_failure("bypasses failures with " + property_name, True)
        for property_name in ("ENVIRONMENT", "ENVIRONMENT_MODIFICATION"):
            self.tests[0]["properties"] = [{"name": property_name, "value": ["PYTHONOPTIMIZE=1"]}]
            self.assert_failure("overrides PYTHONOPTIMIZE", True)

    def test_full_label_cannot_hide_quick_contracts(self):
        for name in ("core", "canopen_service_fit", "repository_contract", "verification_contract",
                     "planning_validator_contract", "ledger_validator_contract"):
            with self.subTest(name=name):
                target = next(test for test in self.tests if test["name"] == name)
                target["properties"] = [{"name": "LABELS", "value": ["full"]}]
                self.assert_failure("wrong labels on " + name, True)
                target.pop("properties")

    def test_full_contracts_require_full_label_and_allow_docs_label(self):
        for name in ("package_contract", "documentation_contract"):
            with self.subTest(name=name):
                target = next(test for test in self.tests if test["name"] == name)
                original = target.pop("properties")
                self.assert_failure("wrong labels on " + name, True)
                target["properties"] = original
        self.assertEqual(self.check(True), [])

    def test_malformed_inventory_has_diagnostics(self):
        for listing in ([], {}, {"tests": []}, {"tests": [None]}, {"tests": [{"name": "missing-command"}]}):
            with self.subTest(listing=listing):
                self.assertTrue(checker.check(self.root, listing, self.build))

    def test_cli_returns_nonzero_and_reports_source_failure(self):
        (self.root / "cmake/MotorControlCANConfig.cmake.in").unlink()
        output = io.StringIO()
        with contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
            status = checker.main(["--root", str(self.root)])
        self.assertEqual(status, 1)
        self.assertIn("MotorControlCANConfig.cmake.in", output.getvalue())
        self.assertIn("Repository checks: FAIL", output.getvalue())


if __name__ == "__main__":
    unittest.main()
