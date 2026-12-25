# In-tree builds of mbits-semver, mbits-utfconv, mbits-diags and mbits-lngs.
# Replaces the ConanCenter packages (semver 0.1.1 does not compile with
# recent MSVC STL; lngs pins utfconv 1.0.3, which Conan 2 treats as a conflict).

# Mirror the options of the ConanCenter recipes.
set(SEMVER_TESTING OFF CACHE BOOL "" FORCE)
set(SEMVER_INSTALL OFF CACHE BOOL "" FORCE)
set(UTFCONV_TESTING OFF CACHE BOOL "" FORCE)
set(UTFCONV_INSTALL OFF CACHE BOOL "" FORCE)
set(DIAGS_TESTING OFF CACHE BOOL "" FORCE)
set(DIAGS_INSTALL OFF CACHE BOOL "" FORCE)
set(LNGS_TESTING OFF CACHE BOOL "" FORCE)
set(LNGS_INSTALL OFF CACHE BOOL "" FORCE)
set(LNGS_LITE OFF CACHE BOOL "" FORCE)
set(LNGS_APP ON CACHE BOOL "" FORCE)
set(LNGS_LINKED_RESOURCES ON CACHE BOOL "" FORCE)
set(LNGS_NO_PKG_CONFIG ON CACHE BOOL "" FORCE)

# Subprojects still call find_package() on their siblings (lngs: mstch,
# utfconv, diags). Satisfy those calls with the in-tree targets.
foreach(PKG mbits-semver mbits-utfconv mbits-diags mbits-mstch)
  file(WRITE "${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/${PKG}-config.cmake"
    "# provided by external/semver-workaround\n")
endforeach()

# The libraries do not define the mbits:: namespaced names themselves;
# the installed exports did.
add_subdirectory(semver)
add_library(mbits::semver ALIAS semver)

add_subdirectory(utfconv)
add_library(mbits::utfconv ALIAS utfconv)

add_subdirectory(diags)
add_library(mbits::diags ALIAS diags)

# lngs links mbits::mstch; reuse the copy from external/libmstch
# instead of a second one from Conan.
if (NOT TARGET mbits::mstch)
  add_library(mbits::mstch ALIAS mstch)
endif()

add_subdirectory(lngs)
add_library(mbits::liblngs ALIAS liblngs)
add_executable(mbits::lngs ALIAS lngs)

# Build-time tools, neither installed nor signed: keep them out of bin/.
foreach(TGT lngs lngs0)
  if (TARGET ${TGT})
    set_target_properties(${TGT} PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/tools"
    )
    foreach(BUILD_TYPE DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
      set_target_properties(${TGT} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${BUILD_TYPE} "${CMAKE_BINARY_DIR}/bin/tools"
      )
    endforeach()
  endif()
endforeach()

foreach(TGT semver utfconv diags liblngs lngs lngs_app)
  if (TARGET ${TGT})
    set_target_properties(${TGT} PROPERTIES FOLDER libs/semver-workaround)
  endif()
endforeach()
