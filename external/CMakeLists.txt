set(JSON_TESTING OFF CACHE BOOL "Compile and/or run self-tests")
set(JSON_INSTALL OFF CACHE BOOL "Install the library")

# libmstch:
set(WITH_INSTALLER OFF CACHE BOOL "enable installer")

add_subdirectory(json)
add_subdirectory(libmstch)
add_subdirectory(semver-workaround)

set_target_properties(json mstch PROPERTIES FOLDER libs)
target_include_directories(mstch
  INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libmstch/include>)

fix_vs_modules(json)
fix_vs_modules(mstch)

set_parent_scope()
