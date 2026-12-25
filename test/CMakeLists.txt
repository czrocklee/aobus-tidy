function(add_fixture name case standard)
  set(includes ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
  if(case STREQUAL "aobus-include-convention.cpp")
    list(APPEND includes "${CMAKE_CURRENT_SOURCE_DIR}/headers/system")
  endif()
  add_test(NAME "${name}"
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/verify.py"
            "${AOBUS_TIDY_EXECUTABLE}" "$<TARGET_FILE:AobusTidy>"
            ${ARGN} "${CMAKE_CURRENT_SOURCE_DIR}/${case}" "-std=c++${standard}"
            ${includes})
endfunction()

file(GLOB fixtures RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
     "aobus-*.cpp" "aobus-*.h" "defaults/aobus-*.cpp" "defaults/aobus-*.h")
foreach(case IN LISTS fixtures)
  get_filename_component(alias "${case}" NAME_WE)
  set(standard 23)
  if(alias STREQUAL "aobus-implicit-bool-conversion-in-init")
    set(standard 17)
  elseif(alias MATCHES "^aobus-modernize-use-(starts-with|ranges-any-of|ranges-min-max|ranges-projection|erase-if|std-to-array)$")
    set(standard 20)
  endif()
  add_fixture("${case}" "${case}" ${standard})
endforeach()

add_fixture(language/cxx03-c-library language/cxx11/aobus-readability-std-c-library-qualification.cpp 03 --silent)
add_fixture(language/cxx03-c-library-math language/cxx03/aobus-readability-std-c-library-qualification.cpp 03)
add_fixture(language/cxx11-c-library language/cxx11/aobus-readability-std-c-library-qualification.cpp 11)
add_fixture(language/cxx14-c-library language/aobus-readability-std-c-library-qualification.cpp 14 --silent)
add_fixture(language/cxx17-c-library language/aobus-readability-std-c-library-qualification.cpp 17)
add_fixture(language/cxx20-c-library language/cxx20/aobus-readability-std-c-library-qualification.cpp 20)

# Each source is valid in both standards, so only the check's own condition keeps it silent.
function(add_language_gate alias before since)
  add_fixture("language/${alias}-cxx${before}" "language/${alias}.cpp" ${before} --silent)
  add_fixture("language/${alias}-cxx${since}" "language/${alias}.cpp" ${since})
endfunction()
add_language_gate(aobus-modernize-braced-initialization 03 11)
add_language_gate(aobus-modernize-concrete-final 03 11)
add_language_gate(aobus-modernize-use-sized-integer-types 03 11)
add_language_gate(aobus-implicit-bool-conversion-in-init 14 17)
add_language_gate(aobus-modernize-local-initialization-style 14 17)
add_language_gate(aobus-modernize-nodiscard-usage 14 17)
add_language_gate(aobus-modernize-use-ctad 14 17)
add_language_gate(aobus-portability-explicit-path-conversion 14 17)
add_language_gate(aobus-readability-unused-suppression-style 14 17)
add_language_gate(aobus-modernize-use-ranges-any-of 17 20)
add_language_gate(aobus-modernize-use-ranges-projection 17 20)
add_fixture(language/cxx14-threading language/cxx14/aobus-threading-policy.cpp 14)
add_fixture(language/cxx17-threading language/cxx17/aobus-threading-policy.cpp 17)

add_fixture(language/cxx14-if-init defaults/aobus-readability-use-if-init-statement.cpp 14 --silent)
add_fixture(language/cxx17-if-init defaults/aobus-readability-use-if-init-statement.cpp 17)
add_fixture(language/cxx17-erase-if aobus-modernize-use-erase-if.cpp 17 --silent)
add_fixture(language/cxx17-ranges-min-max aobus-modernize-use-ranges-min-max.cpp 17 --silent)
add_fixture(language/cxx17-starts-with aobus-modernize-use-starts-with.cpp 17 --silent)
add_fixture(language/cxx17-std-to-array aobus-modernize-use-std-to-array.cpp 17 --silent)
add_fixture(language/cxx20-lambda-params aobus-modernize-lambda-params.cpp 20 --silent)
add_fixture(language/cxx20-ranges-contains aobus-modernize-use-ranges-contains.cpp 20 --silent)
add_fixture(language/cxx26-lambda-params aobus-modernize-lambda-params.cpp 26)
add_fixture(license/any-identifier aobus-license-header.cpp 23 --silent-without RequiredLicense)
add_fixture(scope/excluded-path aobus-portability-explicit-path-conversion.cpp 23
            --silent-without IncludedPathPattern)

file(GLOB scenarios RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS "scenarios/*.txt")
foreach(case IN LISTS scenarios)
  add_test(NAME "${case}"
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/scenario.py"
            "${AOBUS_TIDY_EXECUTABLE}" "$<TARGET_FILE:AobusTidy>"
            "${CMAKE_CURRENT_SOURCE_DIR}/${case}" ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
endforeach()

# Clang leaves the types in this code open, and a check that expects them crashes. The advice shows that all checks ran.
set(dependent_code_flags -xc++ -std=c++23 -ferror-limit=0)
foreach(directory IN LISTS CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES)
  list(APPEND dependent_code_flags "-isystem${directory}")
endforeach()
add_test(NAME dependent-code
  COMMAND "${AOBUS_TIDY_EXECUTABLE}" "--load=$<TARGET_FILE:AobusTidy>" "--config={}" "--checks=-*,aobus-*"
          "--header-filter=.*" "${CMAKE_CURRENT_SOURCE_DIR}/dependent/code.h" -- ${dependent_code_flags})
set_tests_properties(dependent-code PROPERTIES
  PASS_REGULAR_EXPRESSION "'Complete'[^\n]*aobus-strict-forward-declaration")

add_test(NAME registry
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/verify.py"
          "${AOBUS_TIDY_EXECUTABLE}" "$<TARGET_FILE:AobusTidy>" --registry)
