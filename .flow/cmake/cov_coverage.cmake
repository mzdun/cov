# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

# This file is copied to .flow/cmake by `./flow cov setup`.

# Adds the compiler and linker flags needed to gather the coverage to all the
# targets created afterwards in the calling directory and below. MSVC needs no
# additional flags, only the debug information.
function(cov_setup_coverage)
  if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(__COMPILE "-fprofile-instr-generate -fcoverage-mapping")
    set(__LINK "")
  elseif (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(__COMPILE "-fprofile-arcs -ftest-coverage")
    set(__LINK "--coverage -lgcov")
  else()
    return()
  endif()

  foreach(__VAR CMAKE_CXX_FLAGS CMAKE_C_FLAGS)
    set(${__VAR} "${${__VAR}} ${__COMPILE}" PARENT_SCOPE)
  endforeach()
  if (__LINK)
    foreach(__VAR CMAKE_EXE_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS)
      set(${__VAR} "${${__VAR}} ${__LINK}" PARENT_SCOPE)
    endforeach()
  endif()
endfunction()
