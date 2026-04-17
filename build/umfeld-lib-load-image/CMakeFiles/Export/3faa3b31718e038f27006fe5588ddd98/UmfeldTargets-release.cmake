#----------------------------------------------------------------
# Generated CMake target import file for configuration "Release".
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "Umfeld::umfeld-lib" for configuration "Release"
set_property(TARGET Umfeld::umfeld-lib APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(Umfeld::umfeld-lib PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "C;CXX"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/libumfeld-lib.a"
  )

list(APPEND _cmake_import_check_targets Umfeld::umfeld-lib )
list(APPEND _cmake_import_check_files_for_Umfeld::umfeld-lib "${_IMPORT_PREFIX}/lib/libumfeld-lib.a" )

# Import target "Umfeld::glad" for configuration "Release"
set_property(TARGET Umfeld::glad APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(Umfeld::glad PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "C"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/libglad.a"
  )

list(APPEND _cmake_import_check_targets Umfeld::glad )
list(APPEND _cmake_import_check_files_for_Umfeld::glad "${_IMPORT_PREFIX}/lib/libglad.a" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
