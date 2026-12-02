# The desktop port drives the same fake CAN server used by the native motion regressions.
add_executable(minimal_axis main.cpp ../../test/support/MinimalAxisBoard.cpp)
target_link_libraries(minimal_axis PRIVATE MotorControlCANProbeApp)
target_include_directories(minimal_axis PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
set_target_properties(minimal_axis PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF)
