# ESP-IDF component entry, included by the package's CMakeLists.txt.
idf_component_register(
    SRCS canopennode/Driver.cpp canopennode/Network.cpp canopennode/Nmt.cpp
         canopennode/Pdo.cpp canopennode/SdoClient.cpp
         owner/CanBusOwner.cpp owner/CanBusDiagnostics.cpp
         owner/LichuanAxisProfile.cpp owner/LichuanAxisSession.cpp
         twai/TwaiAdapter.cpp twai/IdfTwaiDriver.cpp
         stack/301/CO_SDOclient.c stack/301/CO_NMT_Heartbeat.c
         stack/301/CO_ODinterface.c stack/301/CO_fifo.c
    INCLUDE_DIRS canopennode owner twai stack
    REQUIRES MotorControlCAN esp_driver_twai freertos
    PRIV_REQUIRES esp_driver_gpio esp_timer hal esp_hw_support)
idf_component_get_property(core_dir MotorControlCAN COMPONENT_DIR)
set(core_manifest "${core_dir}/library.json")
set(bus_manifest "${CMAKE_CURRENT_LIST_DIR}/library.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${core_manifest}" "${bus_manifest}")
file(READ "${core_manifest}" core_metadata)
file(READ "${bus_manifest}" bus_metadata)
string(JSON installed_version GET "${core_metadata}" version)
string(JSON required_version GET "${bus_metadata}" dependencies "MotorControl-CAN")
if(NOT installed_version STREQUAL required_version)
    message(FATAL_ERROR "MotorControlCANBus requires MotorControl-CAN ${required_version}, found ${installed_version}")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/canopennode/capacity.cmake")
motorcontrolcan_capacity_definitions(${COMPONENT_LIB})
set_target_properties(${COMPONENT_LIB} PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF
    C_STANDARD 99 C_STANDARD_REQUIRED YES)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
