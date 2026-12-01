# Export the application's selected layout to both the adapter and its consumers.
function(motorcontrolcan_capacity_definitions target)
    target_compile_definitions(${target} PUBLIC
        MOTORCONTROLCAN_SDO_CHANNELS=${CONFIG_MOTORCONTROLCAN_SDO_CHANNELS}
        MOTORCONTROLCAN_PDO_ROUTES=${CONFIG_MOTORCONTROLCAN_PDO_ROUTES})
    foreach(setting OWNER_REQUESTS OWNER_PRODUCERS DISCOVERY_TARGETS)
        if(CONFIG_MOTORCONTROLCAN_${setting}) # Zero leaves the derived default.
            target_compile_definitions(${target} PUBLIC
                MOTORCONTROLCAN_${setting}=${CONFIG_MOTORCONTROLCAN_${setting}})
        endif()
    endforeach()
endfunction()
