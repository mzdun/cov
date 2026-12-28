set(GRAPHVIZ_GRAPH_HEADER "graph [\n  fontname = \"Montserrat SemiBold\";\n];\nnode [\n  fontsize = \"12\";\n  fontname = \"Montserrat\";\n];\nedge [\n  fontname = \"Montserrat Light\";\n];")
set(GRAPHVIZ_GENERATE_PER_TARGET FALSE)
set(GRAPHVIZ_GENERATE_DEPENDERS FALSE)
set(GRAPHVIZ_IGNORE_TARGETS
    "CONAN_LIB::.*"
    "GTest::.*"
    ".*_DEPS_TARGET"
    ".*-test"
    cov-echo
    cov-pwd
    "mock-.*"
)

# system libraries needed by libgit2
if (WIN32)
  list(APPEND GRAPHVIZ_IGNORE_TARGETS
    ".*32"
    rpcrt4
    winhttp
  )
endif()
