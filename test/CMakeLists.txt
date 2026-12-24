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

add_test(NAME registry
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/verify.py"
          "${AOBUS_TIDY_EXECUTABLE}" "$<TARGET_FILE:AobusTidy>" --registry)
