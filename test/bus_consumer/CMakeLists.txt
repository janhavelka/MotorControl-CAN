cmake_minimum_required(VERSION 3.19)
project(InstalledBusConsumer LANGUAGES CXX)

set(targets first second)
set(component my_application)
find_package(MotorControlCANBus ${EXPECTED_VERSION} EXACT CONFIG REQUIRED
    COMPONENTS ${COMPONENT} PATHS "${BUS_PREFIX}" NO_DEFAULT_PATH)
if(NOT targets STREQUAL "first;second" OR NOT component STREQUAL "my_application")
    message(FATAL_ERROR "MotorControlCANBus changed the application's target or component variables")
endif()
if(NOT COMPONENT)
    return() # Package discovery without a requested component.
endif()
if(FORBIDDEN_COMPONENT AND TARGET MotorControlCAN::${FORBIDDEN_COMPONENT})
    message(FATAL_ERROR "Imported absent component ${FORBIDDEN_COMPONENT}")
endif()
add_executable(bus_consumer ${COMPONENT}.cpp capacity.cpp)
if(MISMATCH)
    set_source_files_properties(capacity.cpp PROPERTIES COMPILE_DEFINITIONS TEST_WRONG_CAPACITY=1)
endif()
set_target_properties(bus_consumer PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF)
target_link_libraries(bus_consumer PRIVATE MotorControlCAN::${COMPONENT})
