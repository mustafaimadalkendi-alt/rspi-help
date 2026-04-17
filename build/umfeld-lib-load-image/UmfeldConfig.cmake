# UmfeldConfig.cmake — works for both system and local (prefix) installs
#
# System install  : umfeld.pc is already on the global pkg-config path
# Local install   : we detect the co-located lib/pkgconfig and prepend it

if(NOT TARGET Umfeld::umfeld-lib)
    find_package(PkgConfig REQUIRED)

    # Resolve the install prefix from this file's location
    #   <prefix>/lib/cmake/Umfeld/UmfeldConfig.cmake  →  <prefix>
    get_filename_component(_UMFELD_PREFIX "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

    # If a local umfeld.pc exists next to us, make pkg-config see it
    if(EXISTS "${_UMFELD_PREFIX}/lib/pkgconfig/umfeld.pc")
        set(ENV{PKG_CONFIG_PATH} "${_UMFELD_PREFIX}/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
    endif()

    pkg_check_modules(UMFELD REQUIRED IMPORTED_TARGET umfeld)

    # Create convenient alias targets
    add_library(Umfeld::umfeld-lib INTERFACE IMPORTED)
    set_target_properties(Umfeld::umfeld-lib PROPERTIES
        INTERFACE_LINK_LIBRARIES PkgConfig::UMFELD
        INTERFACE_COMPILE_DEFINITIONS "GLM_ENABLE_EXPERIMENTAL"
    )

    add_library(Umfeld::umfeld-lib-interface INTERFACE IMPORTED)
    set_target_properties(Umfeld::umfeld-lib-interface PROPERTIES
        INTERFACE_LINK_LIBRARIES PkgConfig::UMFELD
        INTERFACE_COMPILE_DEFINITIONS "GLM_ENABLE_EXPERIMENTAL"
    )

    unset(_UMFELD_PREFIX)
endif()

if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/UmfeldHelpers.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/UmfeldHelpers.cmake")
endif()
