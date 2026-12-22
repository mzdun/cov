set(SOURCES
    src/cmake_profiles.cc
    src/cmake_profiles.hh
    src/gnu.cc
    src/llvm.cc
    src/msvc.cc
    src/occ_xml.cc
    src/occ_xml.hh
    src/queue.hh
    src/report.cc
    src/report.hh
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
target_link_libraries(collect-api PUBLIC app_main ext_native mbits::args fmt::fmt)

set_parent_scope()
