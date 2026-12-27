# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

# This file is copied to .flow/cmake by `./flow cov setup`.

# Finds the tool installed with the compiler. Before Visual Studio 2026, it
# worked only in the Enterprise edition, so older versions are left out.
macro(cov_find_ms_coverage)
  if (MSVC_VERSION GREATER_EQUAL 1950)
    string(REGEX REPLACE "/VC/Tools/MSVC/.*$" "" __VS_DIR "${CMAKE_CXX_COMPILER}")
    find_program(COV_MS_COVERAGE_TOOL Microsoft.CodeCoverage.Console
      HINTS "${__VS_DIR}/Common7/IDE/Extensions/Microsoft/CodeCoverage.Console"
    )
  endif()
endmacro()

# While `cov collect --observe` runs, the instrumented programs need a DLL next
# to them. The tool puts it in the build directory only for that time; this adds
# it to the programs installed then. It is not there for a regular install.
function(cov_install_ms_coverage_runtime TARGET)
  if (NOT COV_MS_COVERAGE_TOOL)
    return()
  endif()
  install(FILES "$<TARGET_FILE_DIR:${TARGET}>/static_covrun64.dll" ${ARGN} OPTIONAL)
endfunction()

# Adds the compiler and linker flags needed to gather the coverage to all the
# targets created afterwards in the calling directory and below. For MSVC, looks
# for Microsoft.CodeCoverage.Console and sets COV_MS_COVERAGE_TOOL to its path,
# to be used as msvc.coverage-tool in .covcollect. Without it, OpenCppCoverage
# is used, which needs only the debug information.
function(cov_setup_coverage)
  if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(__COMPILE "-fprofile-instr-generate -fcoverage-mapping")
    set(__LINK "")
  elseif (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(__COMPILE "-fprofile-arcs -ftest-coverage")
    set(__LINK "--coverage -lgcov")
  elseif (MSVC)
    cov_find_ms_coverage()
    set(COV_MS_COVERAGE_TOOL "${COV_MS_COVERAGE_TOOL}" PARENT_SCOPE)
    if (NOT COV_MS_COVERAGE_TOOL)
      return()
    endif()

    # /PROFILE lets the tool instrument the programs; it rules out /INCREMENTAL
    foreach(__TYPE EXE SHARED)
      foreach(__BUILD_TYPE DEBUG RELWITHDEBINFO)
        set(__VAR CMAKE_${__TYPE}_LINKER_FLAGS_${__BUILD_TYPE})
        string(REGEX REPLACE "/INCREMENTAL(:YES)?( |$)" "/INCREMENTAL:NO\\2" __FLAGS "${${__VAR}}")
        set(${__VAR} "${__FLAGS}" PARENT_SCOPE)
      endforeach()
    endforeach()
    set(__COMPILE "")
    set(__LINK "/PROFILE")
  else()
    return()
  endif()

  if (__COMPILE)
    foreach(__VAR CMAKE_CXX_FLAGS CMAKE_C_FLAGS)
      set(${__VAR} "${${__VAR}} ${__COMPILE}" PARENT_SCOPE)
    endforeach()
  endif()
  if (__LINK)
    foreach(__VAR CMAKE_EXE_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS)
      set(${__VAR} "${${__VAR}} ${__LINK}" PARENT_SCOPE)
    endforeach()
  endif()
endfunction()
