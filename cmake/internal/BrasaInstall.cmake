include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

function(brasa_install_module id)
    get_property(applied GLOBAL PROPERTY BRASA_MODULE_${id}_APPLIED)
    get_property(installed GLOBAL PROPERTY BRASA_MODULE_${id}_INSTALLED)
    if(NOT applied OR installed)
        message(FATAL_ERROR "Brasa ${id}: installation requires exactly one materialized target")
    endif()

    get_property(target GLOBAL PROPERTY BRASA_MODULE_${id}_TARGET)
    get_property(package GLOBAL PROPERTY BRASA_MODULE_${id}_PACKAGE)
    get_property(source GLOBAL PROPERTY BRASA_MODULE_${id}_SOURCE)
    get_property(edges GLOBAL PROPERTY BRASA_MODULE_${id}_ACTIVE_EDGES)
    set(BRASA_PACKAGE_DEPENDENCIES "")

    foreach(edge IN LISTS edges)
        get_property(kind GLOBAL PROPERTY BRASA_EDGE_${edge}_KIND)
        get_property(destination GLOBAL PROPERTY BRASA_EDGE_${edge}_DESTINATION)
        if(kind STREQUAL "MODULE")
            get_property(dependency GLOBAL PROPERTY BRASA_MODULE_${destination}_PACKAGE)
            string(APPEND BRASA_PACKAGE_DEPENDENCIES "find_dependency(${dependency} ${Brasa_VERSION} EXACT CONFIG)\n")
        elseif(kind STREQUAL "EXTERNAL")
            get_property(dependency GLOBAL PROPERTY BRASA_EXTERNAL_${destination}_PACKAGE)
            get_property(version GLOBAL PROPERTY BRASA_EXTERNAL_${destination}_VERSION)
            string(APPEND BRASA_PACKAGE_DEPENDENCIES "find_dependency(${dependency} ${version} EXACT CONFIG)\n")
        else()
            string(APPEND BRASA_PACKAGE_DEPENDENCIES "find_dependency(${destination})\n")
        endif()
    endforeach()

    set(BRASA_PACKAGE "${package}")
    set(BRASA_MODULE_ID "${id}")
    set(destination "${CMAKE_INSTALL_LIBDIR}/cmake/${package}")

    install(
        TARGETS ${target}
        EXPORT ${package}Targets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        FILE_SET HEADERS DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
    install(EXPORT ${package}Targets FILE ${package}Targets.cmake NAMESPACE brasa:: DESTINATION "${destination}")

    configure_package_config_file(
        "${BRASA_SOURCE_DIR}/cmake/templates/BrasaModuleConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/${package}Config.cmake"
        INSTALL_DESTINATION "${destination}"
    )
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/${package}ConfigVersion.cmake"
        VERSION "${Brasa_VERSION}"
        COMPATIBILITY ExactVersion
    )
    install(
        FILES
            "${CMAKE_CURRENT_BINARY_DIR}/${package}Config.cmake"
            "${CMAKE_CURRENT_BINARY_DIR}/${package}ConfigVersion.cmake"
        DESTINATION "${destination}"
    )
    install(FILES "${source}/LICENSE-MIT" "${source}/LICENSE-APACHE" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/${package}")

    set_property(GLOBAL PROPERTY BRASA_MODULE_${id}_INSTALLED TRUE)
endfunction()

function(brasa_install_router)
    get_property(modules GLOBAL PROPERTY BRASA_MODULES)
    set(BRASA_COMPONENT_MAP "")

    foreach(module IN LISTS modules)
        get_property(package GLOBAL PROPERTY BRASA_MODULE_${module}_PACKAGE)
        string(APPEND BRASA_COMPONENT_MAP "set(_Brasa_package_${module} ${package})\n")
    endforeach()

    set(destination "${CMAKE_INSTALL_LIBDIR}/cmake/Brasa")

    configure_package_config_file(
        "${BRASA_SOURCE_DIR}/cmake/templates/BrasaConfig.cmake.in"
        "${BRASA_BINARY_DIR}/BrasaConfig.cmake"
        INSTALL_DESTINATION "${destination}"
    )
    write_basic_package_version_file(
        "${BRASA_BINARY_DIR}/BrasaConfigVersion.cmake"
        VERSION "${Brasa_VERSION}"
        COMPATIBILITY ExactVersion
    )
    install(FILES "${BRASA_BINARY_DIR}/BrasaConfig.cmake" "${BRASA_BINARY_DIR}/BrasaConfigVersion.cmake" DESTINATION "${destination}")
endfunction()
