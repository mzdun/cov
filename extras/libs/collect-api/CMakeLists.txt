set(SOURCES
    src/ci.cc
    src/ci.hh
    src/cmake_profiles.cc
    src/cmake_profiles.hh
    src/gnu.cc
    src/llvm.cc
    src/ms_coverage.cc
    src/ms_coverage.hh
    src/ms_functions.cc
    src/ms_functions.hh
    src/msvc.cc
    src/occ_xml.cc
    src/occ_xml.hh
    src/queue.hh
    src/report.cc
    src/report.hh
    src/symbols.cc
    src/symbols.hh
    src/toolkit.cc
    src/toolkit.hh
    src/task_watcher.cc
    src/task_watcher.hh
    src/thread_pool.cc
    src/thread_pool.hh
    src/walk.cc
    src/walk.hh
)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})

add_cov_library(collect-api ${SOURCES})
target_link_libraries(collect-api PUBLIC app ext_native mbits::args fmt::fmt)
if (WIN32)
  target_link_libraries(collect-api PUBLIC dbghelp)
endif()

if (COV_TESTING)
  enable_testing()

  file(GLOB COLLECT_TEST_SRCS_CC tests/*.cc)
  source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/tests FILES ${COLLECT_TEST_SRCS_CC} tests/temp_dir.hh)

  add_cov_test(collect-api ${COLLECT_TEST_SRCS_CC} tests/temp_dir.hh)
  target_link_libraries(collect-api-test PRIVATE collect-api testing-lib)
  # toolkit-tests.cc stages these mock compilers and tools, see extras/tests
  add_dependencies(collect-api-test
    mock-gcc mock-gcov mock-clang mock-llvm-cov mock-llvm-profdata mock-cl mock-occ mock-ms-coverage mock-echo mock-failing
  )

  add_test(NAME collect-api COMMAND collect-api-test "--gtest_output=xml:${TEST_REPORT_DIR}/libcollect-api/${TEST_REPORT_FILE}")
endif()

set_parent_scope()
