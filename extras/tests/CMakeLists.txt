macro(mock_ex name source linkname)
    add_executable(mock-${name} mock_${source}.cc)
    set_target_properties(mock-${name} PROPERTIES OUTPUT_NAME ${linkname})
    target_link_libraries(mock-${name} PRIVATE fmt::fmt mbits::args app)
    set_target_properties(mock-${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/mocks")
    fix_vs_modules(mock-${name})

    foreach(BUILD_TYPE DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(
            mock-${name}
            PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${BUILD_TYPE} "${CMAKE_BINARY_DIR}/mocks"
        )
    endforeach()
endmacro()

macro(mock name linkname)
    string(REPLACE "-" "_" SAFE ${name})
    mock_ex(${name} ${SAFE} ${linkname})
endmacro()

if(COV_TESTING)
    mock(gcc hal9000-lcars-GLaDOS-g++-17)
    mock(gcov hal9000-lcars-GLaDOS-gcov-17)
    mock(clang clang++-17)
    mock(clang_2 clang++-18)
    mock(llvm-cov llvm-cov-17)
    mock(llvm-profdata llvm-profdata-17)
    mock(cl cl)
    mock(occ OpenCppCoverage)
    mock(ms-coverage Microsoft.CodeCoverage.Console)
    mock(observable ctest)
    mock(echo echo-input)
    mock(failing failing-tool)

    set_target_properties(mock-cl mock-ms-coverage PROPERTIES SUFFIX ".exe")

    enable_testing()

    set(TEST_SRCS
        run-test.cc
    )
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${TEST_SRCS})

    add_cov_test(mocks ${TEST_SRCS})
    target_link_libraries(mocks-test PRIVATE ext_native app testing-lib)
    add_dependencies(mocks-test mock-echo mock-observable)
    add_test(NAME mocks-run COMMAND mocks-test "--gtest_output=xml:${TEST_REPORT_DIR}/mocks/${TEST_REPORT_FILE}")
endif()
