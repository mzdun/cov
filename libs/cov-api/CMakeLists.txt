configure_file(src/cov/version.in.hh ${CMAKE_CURRENT_BINARY_DIR}/include/cov/version.hh @ONLY)

set(GIT2_SOURCES
  src/git2-c++/blob.cc
  src/git2-c++/commit.cc
  src/git2-c++/config.cc
  src/git2-c++/error.cc
  src/git2-c++/global.cc
  src/git2-c++/object.cc
  src/git2-c++/odb.cc
  src/git2-c++/ptr.cc
  src/git2-c++/repository.cc
  src/git2-c++/submodule.cc
  src/git2-c++/transaction.cc
  src/git2-c++/tree.cc
  include/cov/git2/bytes.hh
  include/cov/git2/blob.hh
  include/cov/git2/commit.hh
  include/cov/git2/config.hh
  include/cov/git2/diff.hh
  include/cov/git2/error.hh
  include/cov/git2/global.hh
  include/cov/git2/object.hh
  include/cov/git2/oid.hh
  include/cov/git2/oid_hash.hh
  include/cov/git2/odb.hh
  include/cov/git2/ptr.hh
  include/cov/git2/repository.hh
  include/cov/git2/submodule.hh
  include/cov/git2/transaction.hh
  include/cov/git2/tree.hh
)

set(COV_SOURCES
  src/cov/branch-tag.hh
  src/cov/branch.cc
  src/cov/build.cc
  src/cov/commit_info.cc
  src/cov/counted.cc
  src/cov/db.cc
  src/cov/discover.cc
  src/cov/encoding_impl.hh
  src/cov/encoding.cc
  src/cov/error.cc
  src/cov/files.cc
  src/cov/format/defaults.cc
  src/cov/format/facades.cc
  src/cov/format/internal_environment.hh
  src/cov/format/formatter.cc
  src/cov/format/parser.cc
  src/cov/format/tabular.cc
  src/cov/function_coverage.cc
  src/cov/hash/match.cc
  src/cov/hash/md5.cc
  src/cov/hash/sha1.cc
  src/cov/hash/sha256.cc
  src/cov/init.cc
  src/cov/io/binary.hh
  src/cov/io/build.cc
  src/cov/io/commit_info.cc
  src/cov/io/coverage.cc
  src/cov/io/db_object.cc
  src/cov/io/error.cc
  src/cov/io/file.cc
  src/cov/io/files.cc
  src/cov/io/functions.cc
  src/cov/io/lines.cc
  src/cov/io/read_stream.cc
  src/cov/io/report.cc
  src/cov/io/safe_stream.cc
  src/cov/io/strings.cc
  src/cov/io/text.cc
  src/cov/io/text.hh
  src/cov/io/v1/build.cc
  src/cov/io/v1/db_object.cc
  src/cov/io/v1/files.cc
  src/cov/io/v1/function_coverage.cc
  src/cov/io/v1/line_coverage.cc
  src/cov/io/v1/report.cc
  src/cov/line_coverage.cc
  src/cov/merge.cc
  src/cov/module_config.cc
  src/cov/module.cc
  src/cov/path-utils.hh
  src/cov/projection.cc
  src/cov/ref/internal.hh
  src/cov/ref/reference_list.cc
  src/cov/ref/reference.cc
  src/cov/ref/references.cc
  src/cov/report_impl.hh
  src/cov/build_filter.cc
  src/cov/report_range.cc
  src/cov/report_update.cc
  src/cov/report.cc
  src/cov/repository.cc
  src/cov/revparse.cc
  src/cov/streams.cc
  src/cov/tag.cc
  src/cov/zstream.cc
  include/cov/branch.hh
  include/cov/counted.hh
  include/cov/db.hh
  include/cov/discover.hh
  include/cov/encoding.hh
  include/cov/error.hh
  include/cov/format_args.hh
  include/cov/format.hh
  include/cov/hash/hash.hh
  include/cov/hash/match.hh
  include/cov/hash/md5.hh
  include/cov/hash/sha1.hh
  include/cov/hash/sha256.hh
  include/cov/init.hh
  include/cov/io/build.hh
  include/cov/io/commit_info.hh
  include/cov/io/coverage.hh
  include/cov/io/db_object.hh
  include/cov/io/error.hh
  include/cov/io/file.hh
  include/cov/io/files.hh
  include/cov/io/functions.hh
  include/cov/io/lines.hh
  include/cov/io/read_stream.hh
  include/cov/io/report.hh
  include/cov/io/safe_stream.hh
  include/cov/io/strings.hh
  include/cov/io/types.hh
  include/cov/io/v1/build.hh
  include/cov/io/v1/db_object.hh
  include/cov/io/v1/files.hh
  include/cov/io/v1/function_coverage.hh
  include/cov/io/v1/line_coverage.hh
  include/cov/io/v1/report.hh
  include/cov/memory.hh
  include/cov/module.hh
  include/cov/object.hh
  include/cov/projection.hh
  include/cov/reference.hh
  include/cov/build_filter.hh
  include/cov/report_range.hh
  include/cov/report_update.hh
  include/cov/report.hh
  include/cov/repository.hh
  include/cov/revparse.hh
  include/cov/streams.hh
  include/cov/tabular.hh
  include/cov/tag.hh
  include/cov/zstream.hh
)

if (WIN32)
  list(APPEND COV_SOURCES src/cov/win32/encoding.cc)
else()
  list(APPEND COV_SOURCES src/cov/posix/encoding.cc)
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${GIT2_SOURCES} ${COV_SOURCES})

add_cov_library(cov-api ${GIT2_SOURCES} ${COV_SOURCES})
target_link_libraries(cov-api PUBLIC libgit2::libgit2 fmt::fmt mbits::args json ZLIB::ZLIB PRIVATE hilite)
if (NOT WIN32)
  find_package(Iconv REQUIRED)
  target_link_libraries(cov-api PRIVATE Iconv::Iconv)
endif()
set_target_properties(cov-api PROPERTIES FOLDER libs)

if (COV_TESTING)
  enable_testing()

  file(GLOB GIT2_TEST_SRCS_CC tests/git2-c++/*.cc)
  file(GLOB GIT2_TEST_SRCS_CPP tests/git2-c++/*.cpp)
  file(GLOB GIT2_TEST_SRCS_CXX tests/git2-c++/*.cxx)
  file(GLOB GIT2_STRESS_TEST_SRCS_CC tests/git2-c++/stress/*.cc)
  source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/tests/git2-c++ FILES
    ${GIT2_TEST_SRCS_CC}
    ${GIT2_TEST_SRCS_CPP}
    ${GIT2_TEST_SRCS_CXX}
    ${GIT2_STRESS_TEST_SRCS_CC})

  file(GLOB COV_TEST_SRCS_CC tests/cov/*.cc tests/cov/format/*.cc)
  file(GLOB COV_TEST_SRCS_CPP tests/cov/*.cpp)
  file(GLOB COV_TEST_SRCS_CXX tests/cov/*.cxx)
  file(GLOB COV_STRESS_TEST_SRCS_CC tests/cov/stress/*.cc)
  source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/tests/cov FILES
    ${COV_TEST_SRCS_CC}
    ${COV_TEST_SRCS_CPP}
    ${COV_TEST_SRCS_CXX}
    ${COV_STRESS_TEST_SRCS_CC})

  add_cov_test(git2 ${GIT2_TEST_SRCS_CC} ${GIT2_TEST_SRCS_CPP} ${GIT2_TEST_SRCS_CXX})
  add_cov_test(git2-stress ${GIT2_STRESS_TEST_SRCS_CC} tests/git2-c++/setup.cc)
  add_cov_test(cov ${COV_TEST_SRCS_CC} ${COV_TEST_SRCS_CPP} ${COV_TEST_SRCS_CXX})
  add_cov_test(cov-stress ${COV_STRESS_TEST_SRCS_CC} tests/cov/setup.cc tests/git2-c++/stress/new.cc)

  target_link_libraries(git2-test PRIVATE cov-api testing-lib)
  target_link_libraries(git2-stress-test PRIVATE cov-api testing-lib)
  target_link_libraries(cov-test PRIVATE cov-api testing-lib mbits::args)
  target_link_libraries(cov-stress-test PRIVATE cov-api testing-lib)
  target_include_directories(cov-stress-test
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/tests/git2-c++/stress)

  if (COV_CUTDOWN_OS)
    message(STATUS "cov-api tests: removing some tests on cutdown OS")
    target_compile_options(git2-test PRIVATE -DCUTDOWN_OS=1)
    target_compile_options(git2-stress-test PRIVATE -DCUTDOWN_OS=1)
    target_compile_options(cov-test PRIVATE -DCUTDOWN_OS=1)
    target_compile_options(cov-stress-test PRIVATE -DCUTDOWN_OS=1)
  endif()

  add_test(NAME git2-c++ COMMAND git2-test "--gtest_output=xml:${TEST_REPORT_DIR}/libgit2-c++/${TEST_REPORT_FILE}")
  add_test(NAME git2-stress COMMAND git2-stress-test "--gtest_output=xml:${TEST_REPORT_DIR}/libgit2-c++-stress/${TEST_REPORT_FILE}")
  add_test(NAME cov COMMAND cov-test "--gtest_output=xml:${TEST_REPORT_DIR}/libcov/${TEST_REPORT_FILE}")
  add_test(NAME cov-stress COMMAND cov-stress-test "--gtest_output=xml:${TEST_REPORT_DIR}/libcov-stress/${TEST_REPORT_FILE}")

  # each pair shares one playground in the temp dir (see tests/*/setup.cc)
  set_tests_properties(git2-c++ git2-stress PROPERTIES RESOURCE_LOCK git2-c++-playground)
  set_tests_properties(cov cov-stress PROPERTIES RESOURCE_LOCK libcov-playground)
endif()

install(
  TARGETS cov-api
  COMPONENT libcov
)

install(
  DIRECTORY include/ "${CMAKE_CURRENT_BINARY_DIR}/include/"
  TYPE INCLUDE
  COMPONENT libcov
)

cpack_add_component(libcov
  DISPLAY_NAME "libcov-api"
  DEPENDS lighter
  GROUP devel
)

set_parent_scope()
