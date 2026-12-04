if(NOT TARGET MotorControlCAN::CanBusOwner)
    find_package(MotorControlCANBus CONFIG REQUIRED COMPONENTS CanBusOwner)
endif()
# Application/platform code is optional and never installed with the portable core.
add_library(MotorControlCANProbeApp STATIC ProbeApp.cpp ProbeAppLocal.cpp ProbeConsole.cpp ProbeSync.cpp ProbeConsoleMotion.cpp ProbeConsoleRecords.cpp RecordStore.cpp ProbeMotion.cpp MotionIntent.cpp ProbeDevice.cpp ProbeSettings.cpp ProbeCommissioning.cpp ProbePlatform.cpp
            DeviceEvidence.cpp DiscoveryScan.cpp ConfigurationRestore.cpp GroupStop.cpp StopLine.cpp
            RuntimeNodeTable.cpp ProbeConsoleNodes.cpp ApplicationIo.cpp HardwareWatchdog.cpp DriveIo.cpp ProbeConsoleBoardIo.cpp CanRuntimeBoardIo.cpp
            CanRuntime.cpp CanRuntimeMotion.cpp ProbeConsoleRuntime.cpp HeadlessJob.cpp
            NodeSupervisor.cpp SupervisedTransfer.cpp SupervisorRecovery.cpp CanRuntimeRepair.cpp ProbeConsoleRepair.cpp
            AxisSettingsStore.cpp ApplicationEventLog.cpp StartupChecks.cpp ProbeConsoleStartup.cpp)
target_include_directories(MotorControlCANProbeApp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(MotorControlCANProbeApp PUBLIC MotorControlCAN::CanBusOwner)
set_target_properties(MotorControlCANProbeApp PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF)
