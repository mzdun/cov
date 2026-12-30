set(JSON_TESTING OFF CACHE BOOL "Compile and/or run self-tests")
set(JSON_INSTALL OFF CACHE BOOL "Install the library")

# libmstch:
set(WITH_INSTALLER OFF CACHE BOOL "enable installer")

add_subdirectory(json)
add_subdirectory(libmstch)
add_subdirectory(semver-workaround)

# libgit2: a static library working only on local repositories. The options are
# regular variables, so they do not leak to other projects; it takes the
# policies below for libgit2 to see them, as it asks for an older CMake.
block()
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)

  set(BUILD_SHARED_LIBS OFF)
  set(BUILD_TESTS OFF)
  set(BUILD_CLI OFF)
  set(DEPRECATE_HARD ON)
  set(STATIC_CRT OFF)
  set(USE_HTTP OFF)
  set(USE_HTTPS OFF)
  set(USE_SSH OFF)
  set(USE_REGEX builtin)
  if (WIN32)
    # another find_package(Threads) makes libgit2 choose pthreads here
    set(USE_THREADS win32)
  endif()

  # leave out the flags added by cov_setup_coverage()
  set(CMAKE_C_FLAGS "$CACHE{CMAKE_C_FLAGS}")

  # nothing from here is installed
  add_subdirectory(libgit2 EXCLUDE_FROM_ALL SYSTEM)
endblock()

# the target has no usage requirements outside of the installed package
target_include_directories(libgit2package SYSTEM
  INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libgit2/include>)
target_compile_definitions(libgit2package INTERFACE GIT_STATIC GIT_DEPRECATE_HARD)
add_library(libgit2::libgit2 ALIAS libgit2package)

set_target_properties(json mstch PROPERTIES FOLDER libs)
foreach(TGT libgit2 libgit2package util llhttp pcre2 reftable)
  if (TARGET ${TGT})
    set_target_properties(${TGT} PROPERTIES FOLDER libs/libgit2)
  endif()
endforeach()
target_include_directories(mstch
  INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libmstch/include>)

fix_vs_modules(json)
fix_vs_modules(mstch)

set_parent_scope()
