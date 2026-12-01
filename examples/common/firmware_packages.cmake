# The checkout examples consume the same two archives available to other firmware.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
get_filename_component(firmware_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(firmware_packages "${CMAKE_BINARY_DIR}/published")
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${firmware_root}/scripts/stage_firmware_packages.py" "${firmware_packages}"
    OUTPUT_VARIABLE firmware_package_inputs OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE "\r" "" firmware_package_inputs "${firmware_package_inputs}")
string(REPLACE "\n" ";" firmware_package_inputs "${firmware_package_inputs}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${firmware_package_inputs})
list(APPEND EXTRA_COMPONENT_DIRS "${firmware_packages}/MotorControlCAN" "${firmware_packages}/MotorControlCANBus")
