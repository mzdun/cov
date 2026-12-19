set(BUILD_TZ_LIB ON CACHE BOOL "build/install of TZ library")
set(JSON_TESTING OFF CACHE BOOL "Compile and/or run self-tests")
set(JSON_INSTALL OFF CACHE BOOL "Install the library")
set(ENABLE_DATE_INSTALL OFF CACHE BOOL "Enable unit tests")

# Prefer the OS timezone database, where there is one; download/unpack IANA
# archives only on systems without it (e.g. Windows)
if (NOT WIN32 AND (APPLE OR EXISTS "/usr/share/zoneinfo/UTC"))
  set(COV_SYSTEM_TZ_DB_DEFAULT ON)
else()
  set(COV_SYSTEM_TZ_DB_DEFAULT OFF)
endif()
option(COV_USE_SYSTEM_TZ_DB "Use the operating system's timezone database" ${COV_SYSTEM_TZ_DB_DEFAULT})
# normal variable, overrides date's option() (CMP0077) and any stale cache entry
set(USE_SYSTEM_TZ_DB ${COV_USE_SYSTEM_TZ_DB})
message(STATUS "date: USE_SYSTEM_TZ_DB ${USE_SYSTEM_TZ_DB}")
set(WITH_INSTALLER OFF CACHE BOOL "enable installer")

add_library(arch::deps INTERFACE IMPORTED)
target_link_libraries(arch::deps INTERFACE
  libzip::zip
  ZLIB::ZLIB
  BZip2::BZip2
  LibLZMA::LibLZMA)

add_subdirectory(libarch)
add_subdirectory(date)
add_subdirectory(json)
add_subdirectory(libmstch)
add_subdirectory(semver-workaround)

set_target_properties(json mstch PROPERTIES FOLDER libs)
target_include_directories(mstch
  INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libmstch/include>)

fix_vs_modules(arch)
fix_vs_modules(date-tz)
fix_vs_modules(json)
fix_vs_modules(mstch)

set_parent_scope()
