set(SOURCES
  json_report.cc
  json_report.hh
  parser.cc
  parser.hh
  stage.cc
  stage.hh
)
add_cov_ext(export)
target_link_libraries(cov-export PRIVATE app_main ext_native web json)
target_sources(cov-export PRIVATE ${SOURCES})

set_parent_scope()
