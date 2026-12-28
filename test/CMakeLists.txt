set(runner "${PROJECT_SOURCE_DIR}/script")
set(tidy "${AOBUS_TIDY_EXECUTABLE}" "$<TARGET_FILE:AobusTidy>")

function(add_fixture source standard)
  get_filename_component(variant "${source}" NAME_WE)
  if(variant MATCHES "^aobus-")
    set(alias "${variant}")
    set(variant default)
  else()
    get_filename_component(directory "${source}" DIRECTORY)
    get_filename_component(alias "${directory}" NAME)
  endif()
  if(variant MATCHES "^(since-)?cxx")
    set(variant language)
  endif()
  set(name "${alias}/${variant}-cxx${standard}")
  if(ARGV2 STREQUAL "--silent")
    string(APPEND name "-silent")
  elseif(ARGV2 STREQUAL "--silent-without")
    string(APPEND name "-without-${ARGV3}")
  endif()
  set(includes ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
  if(alias STREQUAL "aobus-include-convention" AND variant STREQUAL "custom")
    list(APPEND includes "${CMAKE_CURRENT_SOURCE_DIR}/input/system")
  endif()
  add_test(NAME "${name}" COMMAND Python3::Interpreter "${runner}/verify.py" ${tidy}
           ${ARGN} "${CMAKE_CURRENT_SOURCE_DIR}/${source}" "-std=c++${standard}" ${includes})
  set_tests_properties("${name}" PROPERTIES LABELS "${alias}")
endfunction()

file(GLOB fixtures RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
     "*/aobus-*.cpp" "*/aobus-*.h" "*/aobus-*/default.cpp" "*/aobus-*/default.h"
     "*/aobus-*/custom.cpp" "*/aobus-*/custom.h")
foreach(source IN LISTS fixtures)
  if(source MATCHES "/aobus-implicit-bool-conversion-in-init[./]")
    add_fixture("${source}" 17)
  elseif(source MATCHES "/aobus-modernize-use-(starts-with|ranges-any-of|ranges-min-max|ranges-projection|erase-if|std-to-array)[./]")
    add_fixture("${source}" 20)
  else()
    add_fixture("${source}" 23)
  endif()
endforeach()

# A since-cxxNN input must compile on both sides of the language gate.
set(previous_11 03)
set(previous_14 11)
set(previous_17 14)
set(previous_20 17)
set(previous_23 20)
set(previous_26 23)
file(GLOB modes RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
     "*/aobus-*/cxx*.cpp" "*/aobus-*/since-cxx*.cpp")
foreach(source IN LISTS modes)
  if(NOT source MATCHES "/(since-)?cxx([0-9]+)\\.cpp$")
    message(FATAL_ERROR "Invalid language test: ${source}")
  endif()
  set(standard "${CMAKE_MATCH_2}")
  if(CMAKE_MATCH_1)
    add_fixture("${source}" "${previous_${standard}}" --silent)
  endif()
  add_fixture("${source}" "${standard}")
endforeach()

# Reuse the regular input when its triggering code also compiles in another mode.
add_fixture(readability/aobus-readability-use-if-init-statement/default.cpp 14 --silent)
add_fixture(readability/aobus-readability-use-if-init-statement/default.cpp 17)
add_fixture(algorithm/aobus-modernize-use-erase-if/default.cpp 17 --silent)
add_fixture(algorithm/aobus-modernize-use-ranges-min-max.cpp 17 --silent)
add_fixture(algorithm/aobus-modernize-use-ranges-projection/default.cpp 23)
add_fixture(algorithm/aobus-modernize-use-starts-with.cpp 17 --silent)
add_fixture(initialization/aobus-modernize-use-std-to-array.cpp 17 --silent)
add_fixture(modernize/aobus-modernize-lambda-params.cpp 20 --silent)
add_fixture(algorithm/aobus-modernize-use-ranges-contains.cpp 20 --silent)
add_fixture(modernize/aobus-modernize-lambda-params.cpp 26)
add_fixture(header/aobus-license-header/custom.cpp 23 --silent-without RequiredLicense)
add_fixture(portability/aobus-portability-explicit-path-conversion/custom.cpp 23 --silent-without IncludedPathPattern)

file(GLOB scenarios CONFIGURE_DEPENDS "*/aobus-*/scenario.txt")
foreach(source IN LISTS scenarios)
  get_filename_component(directory "${source}" DIRECTORY)
  get_filename_component(alias "${directory}" NAME)
  add_test(NAME "${alias}/scenario" COMMAND Python3::Interpreter "${runner}/scenario.py" ${tidy}
           "${source}" ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
  set_tests_properties("${alias}/scenario" PROPERTIES LABELS "${alias}")
endforeach()
set_property(TEST aobus-strict-forward-declaration/scenario APPEND PROPERTY LABELS
             aobus-readability-header-function-definition)
set_property(TEST aobus-readability-std-c-library-qualification/scenario APPEND PROPERTY LABELS
             aobus-readability-redundant-namespace-qualification)
add_test(NAME c-input COMMAND Python3::Interpreter "${runner}/scenario.py" ${tidy}
         "${CMAKE_CURRENT_SOURCE_DIR}/c-input.txt" ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
set_property(TEST c-input PROPERTY LABELS
             aobus-include-convention aobus-license-header
             aobus-readability-control-block-spacing aobus-readability-pointer-naming-convention)

set(cxx23_flags -xc++ -std=c++23 -ferror-limit=0)
foreach(directory IN LISTS CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES)
  list(APPEND cxx23_flags "-isystem${directory}")
endforeach()

# Clang leaves the types in this code open, and a check that expects them crashes. The advice shows that all checks ran.
add_test(NAME dependent-code
  COMMAND Python3::Interpreter "${runner}/verify.py" ${tidy} --dependent
          "--config={}" "--checks=-*,aobus-*" "--header-filter=.*"
          "${CMAKE_CURRENT_SOURCE_DIR}/dependent/code.h" -- ${cxx23_flags})

add_test(NAME strict-policy
  COMMAND "${AOBUS_TIDY_EXECUTABLE}" "--load=$<TARGET_FILE:AobusTidy>" "--config-file=${PROJECT_SOURCE_DIR}/.clang-tidy"
          "--warnings-as-errors=*" "${CMAKE_CURRENT_SOURCE_DIR}/strict.cpp" -- ${cxx23_flags})
set_tests_properties(strict-policy PROPERTIES FAIL_REGULAR_EXPRESSION "-load request ignored")

function(add_strict_fixture name check)
  add_test(NAME "strict-${name}"
    COMMAND Python3::Interpreter "${runner}/verify.py" ${tidy} --strict
            "--config-file=${PROJECT_SOURCE_DIR}/.clang-tidy"
            "${CMAKE_CURRENT_SOURCE_DIR}/strict/${check}.cpp" -std=c++23
            ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
endfunction()

add_strict_fixture(unused-return-value bugprone-unused-return-value)
add_strict_fixture(identifier-naming readability-identifier-naming)

add_test(NAME registry COMMAND Python3::Interpreter "${runner}/verify.py" ${tidy} --registry)
add_test(NAME manual COMMAND Python3::Interpreter "${runner}/manual.py" ${tidy})
