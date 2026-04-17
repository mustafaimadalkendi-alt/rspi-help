# Install script for directory: /mnt/c/users/malke/uni/TSCGPFDAA2/umfeld/external/portmidi

# Set the install prefix
if(NOT DEFINED CMAKE_INSTALL_PREFIX)
  set(CMAKE_INSTALL_PREFIX "/usr/local")
endif()
string(REGEX REPLACE "/$" "" CMAKE_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")

# Set the install configuration name.
if(NOT DEFINED CMAKE_INSTALL_CONFIG_NAME)
  if(BUILD_TYPE)
    string(REGEX REPLACE "^[^A-Za-z0-9_]+" ""
           CMAKE_INSTALL_CONFIG_NAME "${BUILD_TYPE}")
  else()
    set(CMAKE_INSTALL_CONFIG_NAME "Release")
  endif()
  message(STATUS "Install configuration: \"${CMAKE_INSTALL_CONFIG_NAME}\"")
endif()

# Set the component getting installed.
if(NOT CMAKE_INSTALL_COMPONENT)
  if(COMPONENT)
    message(STATUS "Install component: \"${COMPONENT}\"")
    set(CMAKE_INSTALL_COMPONENT "${COMPONENT}")
  else()
    set(CMAKE_INSTALL_COMPONENT)
  endif()
endif()

# Install shared libraries without execute permission?
if(NOT DEFINED CMAKE_INSTALL_SO_NO_EXE)
  set(CMAKE_INSTALL_SO_NO_EXE "1")
endif()

# Is this installation the result of a crosscompile?
if(NOT DEFINED CMAKE_CROSSCOMPILING)
  set(CMAKE_CROSSCOMPILING "TRUE")
endif()

# Set default install directory permissions.
if(NOT DEFINED CMAKE_OBJDUMP)
  set(CMAKE_OBJDUMP "/usr/bin/aarch64-linux-gnu-objdump")
endif()

if(NOT CMAKE_INSTALL_LOCAL_ONLY)
  # Include the install script for the subdirectory.
  include("/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld-examples/Basics/load-image/build/umfeld-lib-load-image/external/portmidi/pm_common/cmake_install.cmake")
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" TYPE STATIC_LIBRARY FILES "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld-examples/Basics/load-image/build/libportmidi.a")
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/include" TYPE FILE FILES
    "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld/external/portmidi/pm_common/portmidi.h"
    "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld/external/portmidi/pm_common/pmutil.h"
    "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld/external/portmidi/porttime/porttime.h"
    )
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/pkgconfig" TYPE FILE FILES "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld-examples/Basics/load-image/build/umfeld-lib-load-image/external/portmidi/packaging/portmidi.pc")
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  if(EXISTS "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib/cmake/PortMidi/PortMidiTargets.cmake")
    file(DIFFERENT _cmake_export_file_changed FILES
         "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib/cmake/PortMidi/PortMidiTargets.cmake"
         "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld-examples/Basics/load-image/build/umfeld-lib-load-image/external/portmidi/CMakeFiles/Export/60170655fa19098b1540a3358d19e0d7/PortMidiTargets.cmake")
    if(_cmake_export_file_changed)
      file(GLOB _cmake_old_config_files "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib/cmake/PortMidi/PortMidiTargets-*.cmake")
      if(_cmake_old_config_files)
        string(REPLACE ";" ", " _cmake_old_config_files_text "${_cmake_old_config_files}")
        message(STATUS "Old export file \"$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib/cmake/PortMidi/PortMidiTargets.cmake\" will be replaced.  Removing files [${_cmake_old_config_files_text}].")
        unset(_cmake_old_config_files_text)
        file(REMOVE ${_cmake_old_config_files})
      endif()
      unset(_cmake_old_config_files)
    endif()
    unset(_cmake_export_file_changed)
  endif()
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/cmake/PortMidi" TYPE FILE FILES "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld-examples/Basics/load-image/build/umfeld-lib-load-image/external/portmidi/CMakeFiles/Export/60170655fa19098b1540a3358d19e0d7/PortMidiTargets.cmake")
  if(CMAKE_INSTALL_CONFIG_NAME MATCHES "^([Rr][Ee][Ll][Ee][Aa][Ss][Ee])$")
    file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/cmake/PortMidi" TYPE FILE FILES "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld-examples/Basics/load-image/build/umfeld-lib-load-image/external/portmidi/CMakeFiles/Export/60170655fa19098b1540a3358d19e0d7/PortMidiTargets-release.cmake")
  endif()
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/cmake/PortMidi" TYPE FILE FILES
    "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld-examples/Basics/load-image/build/umfeld-lib-load-image/external/portmidi/packaging/PortMidiConfig.cmake"
    "/mnt/c/users/malke/uni/TSCGPFDAA2/umfeld-examples/Basics/load-image/build/umfeld-lib-load-image/external/portmidi/packaging/PortMidiConfigVersion.cmake"
    )
endif()

