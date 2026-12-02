cmake_minimum_required(VERSION 3.19)

set(MOTORCONTROLCAN_SOURCES src/Endpoint.cpp src/Discovery.cpp src/Capabilities.cpp src/AxisSession.cpp src/Native.cpp src/ActionOperation.cpp src/can/Frame.cpp src/Units.cpp src/Axis.cpp src/canopen/Sdo.cpp src/canopen/Network.cpp src/canopen/Sync.cpp src/canopen/Pdo.cpp src/canopen/PdoState.cpp src/profiles/lichuan_c/Reads.cpp src/profiles/lichuan_c/Communication.cpp src/profiles/lichuan_c/HeartbeatCommunication.cpp src/profiles/lichuan_c/NodeSetting.cpp src/profiles/lichuan_c/DriverReads.cpp src/profiles/lichuan_c/Tuning.cpp src/profiles/lichuan_c/Settings.cpp src/profiles/lichuan_c/StopInput.cpp src/profiles/lichuan_c/MotionLimits.cpp src/profiles/lichuan_c/InputSettings.cpp src/profiles/lichuan_c/State.cpp src/profiles/lichuan_c/Actions.cpp src/profiles/lichuan_c/Position.cpp src/profiles/lichuan_c/Velocity.cpp src/profiles/lichuan_c/Homing.cpp src/profiles/lichuan_c/PdoConfiguration.cpp)

list(APPEND MOTORCONTROLCAN_SOURCES src/profiles/lichuan_c/Persistence.cpp src/profiles/lichuan_c/Records.cpp src/profiles/lichuan_c/RecordChecks.cpp)

# ESP-IDF supplies this command; ordinary native builds never load an SDK.
if(COMMAND idf_component_register)
    list(TRANSFORM MOTORCONTROLCAN_SOURCES PREPEND "${CMAKE_CURRENT_LIST_DIR}/")
    idf_component_register(SRCS ${MOTORCONTROLCAN_SOURCES}
        INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")
    target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_11)
    set_target_properties(${COMPONENT_LIB} PROPERTIES
        CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF)
    return()
endif()

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/library.json" metadata)
string(JSON package_version GET "${metadata}" version)
if(NOT package_version MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
    message(FATAL_ERROR "library.json version must be MAJOR.MINOR.PATCH")
endif()
project(MotorControlCAN VERSION ${package_version} LANGUAGES CXX)

add_library(MotorControlCAN STATIC ${MOTORCONTROLCAN_SOURCES})
add_library(MotorControlCAN::MotorControlCAN ALIAS MotorControlCAN)
target_compile_features(MotorControlCAN PUBLIC cxx_std_11)
set_target_properties(MotorControlCAN PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF)
include(GNUInstallDirs)
target_include_directories(MotorControlCAN PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
if(MSVC)
    target_compile_options(MotorControlCAN PRIVATE /W4)
else()
    target_compile_options(MotorControlCAN PRIVATE -Wall -Wextra -Wpedantic)
endif()

option(MOTORCONTROLCAN_BUILD_EXAMPLES "Build offline native examples" OFF)
if(MOTORCONTROLCAN_BUILD_EXAMPLES)
    add_subdirectory(examples/units_preview)
    add_subdirectory(examples/fieldcore_consumer)
    add_subdirectory(examples/position_preview)
    add_subdirectory(examples/angle_preview)
    add_subdirectory(examples/velocity_preview)
    add_subdirectory(examples/reads_preview)
    add_subdirectory(examples/driver_settings_preview)
    add_subdirectory(examples/io_settings_preview)
    add_subdirectory(examples/pdo_configuration_preview)
endif()

option(MOTORCONTROLCAN_BUILD_CANOPENNODE "Build the optional application-side CANopenNode adapter" OFF)
if(MOTORCONTROLCAN_BUILD_CANOPENNODE)
    file(TO_CMAKE_PATH "${MOTORCONTROLCAN_CANOPENNODE_DIR}" MOTORCONTROLCAN_CANOPENNODE_DIR)
    set(bus_sources "${CMAKE_CURRENT_SOURCE_DIR}/adapters")
    set(bus_package "${CMAKE_CURRENT_SOURCE_DIR}/packaging/bus")
    set(bus_license "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    set(pin_manifest "${CMAKE_CURRENT_SOURCE_DIR}/experiments/canopen_service_fit/UPSTREAM.json")
    add_subdirectory(adapters/canopennode)
    add_subdirectory(adapters/owner)
    add_subdirectory(adapters/twai)
    include("${bus_package}/install.cmake")
endif()
if(MOTORCONTROLCAN_BUILD_EXAMPLES AND MOTORCONTROLCAN_BUILD_CANOPENNODE)
    add_subdirectory(examples/common)
    add_subdirectory(examples/owner_preview)
    add_subdirectory(examples/action_preview)
    add_subdirectory(examples/native_probe)
    add_subdirectory(examples/minimal_axis)
    add_subdirectory(examples/discovery_preview)
    add_subdirectory(examples/device_evidence)
endif()

# Source distributions omit repository tests and never need Python or the stack.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/test")
    include(CTest)
    if(BUILD_TESTING)
        add_subdirectory(test)
    endif()
endif()

include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/MotorControlCANConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/MotorControlCANConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/MotorControlCAN")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/MotorControlCANConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
install(TARGETS MotorControlCAN EXPORT MotorControlCANTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(FILES include/MotorControlCAN/MotorControlCAN.h include/MotorControlCAN/Status.h include/MotorControlCAN/Timing.h include/MotorControlCAN/ReadOperation.h
    include/MotorControlCAN/ActionOperation.h include/MotorControlCAN/MoveOperation.h include/MotorControlCAN/VelocityOperation.h include/MotorControlCAN/HomeOperation.h
    include/MotorControlCAN/Units.h include/MotorControlCAN/Axis.h include/MotorControlCAN/AxisSession.h
    include/MotorControlCAN/Capabilities.h include/MotorControlCAN/Native.h
    include/MotorControlCAN/Endpoint.h include/MotorControlCAN/Discovery.h include/MotorControlCAN/Version.h
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/MotorControlCAN")
install(FILES include/MotorControlCAN/can/Frame.h
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/MotorControlCAN/can")
install(FILES include/MotorControlCAN/canopen/Sdo.h include/MotorControlCAN/canopen/SdoTransfer.h
    include/MotorControlCAN/canopen/Sync.h
    include/MotorControlCAN/canopen/Network.h
    include/MotorControlCAN/canopen/Pdo.h
    include/MotorControlCAN/canopen/PdoState.h
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/MotorControlCAN/canopen")
install(FILES include/MotorControlCAN/profiles/lichuan_c/Types.h
    include/MotorControlCAN/profiles/lichuan_c/Objects.h
    include/MotorControlCAN/profiles/lichuan_c/Catalogue.h
    include/MotorControlCAN/profiles/lichuan_c/Pdo.h
    include/MotorControlCAN/profiles/lichuan_c/Reads.h include/MotorControlCAN/profiles/lichuan_c/Communication.h
    include/MotorControlCAN/profiles/lichuan_c/State.h
    include/MotorControlCAN/profiles/lichuan_c/Actions.h
    include/MotorControlCAN/profiles/lichuan_c/Position.h
    include/MotorControlCAN/profiles/lichuan_c/Velocity.h
    include/MotorControlCAN/profiles/lichuan_c/Homing.h
    include/MotorControlCAN/profiles/lichuan_c/Persistence.h
    include/MotorControlCAN/profiles/lichuan_c/Records.h
    include/MotorControlCAN/profiles/lichuan_c/PdoConfiguration.h
    include/MotorControlCAN/profiles/lichuan_c/DriverSettings.h
    include/MotorControlCAN/profiles/lichuan_c/IoSettings.h
    include/MotorControlCAN/profiles/lichuan_c/StopInput.h
    include/MotorControlCAN/profiles/lichuan_c/MotionLimits.h
    include/MotorControlCAN/profiles/lichuan_c/InputSettings.h
    include/MotorControlCAN/profiles/lichuan_c/Settings.h
    include/MotorControlCAN/profiles/lichuan_c/Tuning.h
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/MotorControlCAN/profiles/lichuan_c")
install(EXPORT MotorControlCANTargets NAMESPACE MotorControlCAN::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/MotorControlCAN")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/MotorControlCANConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/MotorControlCANConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/MotorControlCAN")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/MotorControl-CAN")
