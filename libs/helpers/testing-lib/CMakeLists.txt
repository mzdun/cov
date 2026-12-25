if (COV_TESTING)
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dirs.cc.in
        ${CMAKE_CURRENT_BINARY_DIR}/src/dirs.cc
        @ONLY)

    set(SOURCES
        src/path.cc
        src/tar.cc
        include/dirs.hh
        include/path.hh
        include/tar.hh
    )
    set(GEN_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/src/dirs.cc)
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})
    source_group(TREE ${CMAKE_CURRENT_BINARY_DIR} FILES ${GEN_SOURCES} PREFIX gen)

    add_cov_library(testing-lib ${SOURCES} ${GEN_SOURCES})
    target_link_libraries(testing-lib PUBLIC GTest::gmock_main fmt::fmt)
    set_target_properties(testing-lib PROPERTIES FOLDER tests/libs)
endif()

set_parent_scope()
