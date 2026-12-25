cmake_minimum_required(VERSION 3.25)
project(Terracube VERSION 1.0.0 LANGUAGES CXX RC)

if(NOT MSVC)
  message(FATAL_ERROR "Terracube is a Windows tool and builds with MSVC")
endif()

option(TERRACUBE_SANITIZE "Build with AddressSanitizer" OFF)
include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8> $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
if(TERRACUBE_SANITIZE)
  add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/fsanitize=address> $<$<COMPILE_LANGUAGE:CXX>:/Zi>)
  add_link_options(/INCREMENTAL:NO /DEBUG /OPT:REF)
endif()

add_library(terracube_core STATIC
  src/analysis.cpp
  src/application.cpp
  src/arguments.cpp
  src/compare.cpp
  src/console.cpp
  src/duplicates.cpp
  src/file_facts.cpp
  src/hash.cpp
  src/json.cpp
  src/json_sections.cpp
  src/model.cpp
  src/output_file.cpp
  src/report.cpp
  src/scanner.cpp
  src/snapshot.cpp
  src/text.cpp
  src/windows_api.cpp)
target_include_directories(terracube_core PUBLIC src)
target_compile_definitions(terracube_core
  PUBLIC _WIN32_WINNT=0x0A00 WINVER=0x0A00 NTDDI_VERSION=0x0A000010 UNICODE _UNICODE
  PRIVATE TERRACUBE_VERSION="${PROJECT_VERSION}")
target_compile_options(terracube_core PUBLIC /W4 /WX /permissive- /sdl /guard:cf /MP3)
target_link_libraries(terracube_core PUBLIC bcrypt)

include(cmake/ReportPage.cmake)

add_executable(terracube
  src/main.cpp
  src/terracube.manifest
  ${CMAKE_CURRENT_BINARY_DIR}/report_page.rc)
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/report_page.rc
  PROPERTIES OBJECT_DEPENDS ${TERRACUBE_REPORT_PAGE})
add_dependencies(terracube terracube_report_page)
target_link_libraries(terracube PRIVATE terracube_core)
target_link_options(terracube PRIVATE /guard:cf)

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
