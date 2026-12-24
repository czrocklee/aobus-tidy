cmake_minimum_required(VERSION 3.30)
project(TidyConsumer LANGUAGES CXX)

include(FetchContent)
if(NOT AOBUS_TIDY_URL OR NOT AOBUS_TIDY_SHA256)
  message(FATAL_ERROR "Set AOBUS_TIDY_URL and AOBUS_TIDY_SHA256 to pin the source archive")
endif()
FetchContent_Declare(aobus_tidy
  URL "${AOBUS_TIDY_URL}"
  URL_HASH "SHA256=${AOBUS_TIDY_SHA256}"
)
FetchContent_MakeAvailable(aobus_tidy)

set(checks
  aobus-implicit-bool-conversion-in-init
  aobus-modernize-use-starts-with
  aobus-modernize-use-ranges-any-of
  aobus-readability-async-function-naming
)
list(JOIN checks "," checks_csv)
set(tidy_args
  "--load=$<TARGET_FILE:AobusTidy>"
  "--config-file=${CMAKE_CURRENT_SOURCE_DIR}/.clang-tidy"
  "--checks=-*,${checks_csv}"
  "--warnings-as-errors=${checks_csv}"
  "--use-color=false"
  -p "${CMAKE_BINARY_DIR}"
)
foreach(dir IN LISTS CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES)
  list(APPEND tidy_args "--extra-arg=-isystem${dir}")
endforeach()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
foreach(sample IN ITEMS good bad)
  add_library(${sample} OBJECT ${sample}.cpp)
  set_target_properties(${sample} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
                        CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES OFF)
  target_compile_definitions(${sample} PRIVATE CONSUMER_FLAG=1)
  add_custom_target(lint-${sample}
    COMMAND ${AOBUS_TIDY_LAUNCHER} "${AOBUS_TIDY_EXECUTABLE}" ${tidy_args}
            "${CMAKE_CURRENT_SOURCE_DIR}/${sample}.cpp"
    VERBATIM
  )
  add_dependencies(lint-${sample} AobusTidy ${sample})
endforeach()
