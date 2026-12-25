include(FetchContent)
FetchContent_Declare(doctest
  URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.12.zip
  URL_HASH SHA256=7a7afb5f70d0b749d49ddfcb8a454299a8fcd53e9db9c131abe99b456e88a1fe
  DOWNLOAD_EXTRACT_TIMESTAMP ON
  SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(doctest)

add_executable(terracube_tests
  unit/main.cpp
  unit/analysis_test.cpp
  unit/arguments_test.cpp
  unit/cloud_test.cpp
  unit/compare_test.cpp
  unit/duplicates_test.cpp
  unit/report_test.cpp
  unit/scanner_test.cpp
  unit/snapshot_test.cpp
  unit/temporary_tree.cpp
  unit/text_test.cpp)
target_include_directories(terracube_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
target_compile_options(terracube_tests PRIVATE /external:W0)
target_link_libraries(terracube_tests PRIVATE terracube_core cldapi)

get_filename_component(COMPILER_DIR ${CMAKE_CXX_COMPILER} DIRECTORY)
add_test(NAME unit COMMAND terracube_tests)
set_tests_properties(unit PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${COMPILER_DIR}")

find_package(Python3 3.13 REQUIRED COMPONENTS Interpreter)
foreach(suite tree special read_only cli report)
  add_test(NAME integration_${suite}
    COMMAND Python3::Interpreter -B -m unittest -v test_${suite}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/integration)
  set_tests_properties(integration_${suite} PROPERTIES
    ENVIRONMENT "TERRACUBE_EXE=$<TARGET_FILE:terracube>"
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${COMPILER_DIR}")
endforeach()
