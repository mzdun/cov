# CMakeDeps creates one CONAN_LIB::<package>_<lib>_<CONFIG> target per installed
# configuration and sets only IMPORTED_LOCATION_<CONFIG> on it. Linking reaches
# those targets through $<$<CONFIG:...>:...> guards, so a build only ever uses the
# matching one. The File API codemodel (requested by IDEs such as VS Code's
# CMake Tools) resolves all of them in every configuration, though, and fails
# with "IMPORTED_LOCATION not set for imported target ..._RELEASE configuration
# Debug". Copying the per-config location to the config-less fallback property
# satisfies the codemodel without changing what gets linked.
function(conan_set_fallback_locations)
  get_property(targets DIRECTORY PROPERTY IMPORTED_TARGETS)
  foreach(target IN LISTS targets)
    if (NOT target MATCHES "^CONAN_LIB::.+_([A-Z]+)$")
      continue()
    endif()
    set(config "${CMAKE_MATCH_1}")
    foreach(property IMPORTED_LOCATION IMPORTED_IMPLIB)
      get_target_property(value ${target} ${property}_${config})
      if (value)
        set_target_properties(${target} PROPERTIES ${property} "${value}")
      endif()
    endforeach()
  endforeach()
endfunction()
