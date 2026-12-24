set_property(TARGET AobusTidy PROPERTY EXPORT_COMPILE_COMMANDS ON)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/lint-tools.txt"
  CONTENT "${AOBUS_TIDY_EXECUTABLE}\n$<TARGET_FILE:AobusTidy>\n$<JOIN:${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES},\n>\n")

add_custom_target(self-lint
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/script/lint.py" -p "${CMAKE_CURRENT_BINARY_DIR}"
  DEPENDS AobusTidy
  COMMENT "Checking plugin sources and standalone headers with the built plugin"
  USES_TERMINAL VERBATIM)

find_program(AOBUS_TIDY_FORMAT NAMES clang-format-${LLVM_VERSION_MAJOR} clang-format
             HINTS "${CLANG_INSTALL_PREFIX}/bin" "${LLVM_TOOLS_BINARY_DIR}" NAMES_PER_DIR)
if(NOT AOBUS_TIDY_FORMAT)
  set(AOBUS_TIDY_FORMAT clang-format)
endif()
file(GLOB_RECURSE plugin_headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
set(format_args "--style={BasedOnStyle: InheritParentConfig, InsertBraces: true}"
    ${plugin_sources} ${plugin_headers} example/good.cpp example/bad.cpp)
add_custom_target(format
  COMMAND "${AOBUS_TIDY_FORMAT}" -i ${format_args}
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT "Formatting plugin and consumer sources and inserting control-flow braces"
  VERBATIM)
add_custom_target(format-check
  COMMAND "${AOBUS_TIDY_FORMAT}" --dry-run --Werror ${format_args}
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT "Checking plugin and consumer formatting"
  VERBATIM)

add_custom_target(check
  COMMAND "${CMAKE_CTEST_COMMAND}" --output-on-failure --no-tests=error --parallel 4
  DEPENDS format-check self-lint
  USES_TERMINAL VERBATIM)
