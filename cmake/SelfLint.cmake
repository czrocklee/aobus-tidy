set_property(TARGET AobusTidy PROPERTY EXPORT_COMPILE_COMMANDS ON)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/lint-tools.txt"
  CONTENT "${AOBUS_TIDY_EXECUTABLE}\n$<TARGET_FILE:AobusTidy>\n$<JOIN:${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES},\n>\n")

add_custom_target(self-lint
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/script/lint.py" -p "${CMAKE_CURRENT_BINARY_DIR}"
  DEPENDS AobusTidy
  COMMENT "Checking plugin sources and standalone headers with the built plugin"
  USES_TERMINAL VERBATIM)

add_custom_target(check
  COMMAND "${CMAKE_CTEST_COMMAND}" --output-on-failure --no-tests=error --parallel 4
  DEPENDS self-lint
  USES_TERMINAL VERBATIM)
