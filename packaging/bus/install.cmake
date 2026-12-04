include(CMakePackageConfigHelpers)
set(config_dir "${CMAKE_INSTALL_LIBDIR}/cmake/MotorControlCANBus")
set(headers "${CMAKE_INSTALL_INCLUDEDIR}/MotorControlCANBus")
set(licenses "${CMAKE_INSTALL_DATADIR}/licenses/MotorControlCANBus")
configure_package_config_file("${bus_package}/MotorControlCANBusConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/MotorControlCANBusConfig.cmake" INSTALL_DESTINATION "${config_dir}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/MotorControlCANBusConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY ExactVersion)

function(install_bus_target target exported component)
    set_target_properties(${target} PROPERTIES EXPORT_NAME ${exported})
    install(TARGETS ${target} EXPORT MotorControlCANBus${component}Targets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT ${component})
endfunction()
install_bus_target(canopennode_sdo CanopenNodeStack CanopenNode)
install_bus_target(MotorControlCANCanopenNode CanopenNode CanopenNode)
install_bus_target(MotorControlCANOwner CanBusOwner CanBusOwner)
install_bus_target(MotorControlCANTwai Twai Twai)
foreach(component CanopenNode CanBusOwner Twai)
    install(EXPORT MotorControlCANBus${component}Targets NAMESPACE MotorControlCAN::
        DESTINATION "${config_dir}" COMPONENT ${component})
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/MotorControlCANBusConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/MotorControlCANBusConfigVersion.cmake"
        DESTINATION "${config_dir}" COMPONENT ${component})
    install(FILES "${bus_license}" "${bus_package}/NOTICE" "${pin_manifest}"
        DESTINATION "${licenses}" COMPONENT ${component})
    install(FILES "${MOTORCONTROLCAN_CANOPENNODE_DIR}/LICENSE" DESTINATION "${licenses}"
        RENAME LICENSE-CANopenNode COMPONENT ${component})
endforeach()
install(FILES ${bus_sources}/canopennode/Capacity.h ${bus_sources}/canopennode/CO_driver_target.h
    ${bus_sources}/canopennode/SdoClient.h ${bus_sources}/canopennode/Nmt.h
    ${bus_sources}/canopennode/NetworkState.h ${bus_sources}/canopennode/PdoState.h
    DESTINATION "${headers}/canopennode" COMPONENT CanopenNode)
file(READ "${pin_manifest}" pin)
string(JSON count LENGTH "${pin}" files)
math(EXPR last "${count} - 1")
foreach(index RANGE 0 ${last})
    string(JSON path GET "${pin}" files ${index} upstream_path)
    if(path MATCHES "^301/.+[.]h$")
        install(FILES "${MOTORCONTROLCAN_CANOPENNODE_DIR}/${path}"
            DESTINATION "${headers}/stack/301" COMPONENT CanopenNode)
    endif()
endforeach()
install(FILES ${bus_sources}/owner/CanBusOwner.h ${bus_sources}/owner/CanBusTypes.h ${bus_sources}/owner/IdentifierPlan.h
    ${bus_sources}/owner/LichuanAxisProfile.h ${bus_sources}/owner/LichuanAxisSession.h
    DESTINATION "${headers}/owner" COMPONENT CanBusOwner)
install(FILES ${bus_sources}/twai/TwaiAdapter.h DESTINATION "${headers}/twai" COMPONENT Twai)
