cmake_minimum_required(VERSION 3.24)
file(STRINGS VERSION NOOKLET_VERSION LIMIT_COUNT 1)
project(Nooklet VERSION ${NOOKLET_VERSION} LANGUAGES CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED YES)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/permissive-;/EHsc;/Zc:__cplusplus>")
endif()

# Some localized MSVC installations report /showIncludes in a code page
# different from Ninja's. Track our small set of ABI headers explicitly so
# a change in the Window or Task layout can never leave a stale caller.
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
  set(headers
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/task.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/storage/store.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/windows/window.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/windows/paint.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/windows/geometry.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/windows/platform.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/windows/selection.hpp")
  set_property(SOURCE src/core/task.cpp src/storage/store.cpp src/cli/main.cpp
    src/windows/main.cpp src/windows/platform.cpp src/windows/window.cpp
    src/windows/list.cpp src/windows/calendar.cpp src/windows/geometry.cpp src/windows/paint.cpp
    src/windows/form.cpp src/windows/selection.cpp tests/desktop_tests.cpp tests/core_tests.cpp
    tests/store_tests.cpp tests/windows_smoke.cpp APPEND PROPERTY OBJECT_DEPENDS "${headers}")
  set_property(SOURCE tests/desktop_tests.cpp tests/core_tests.cpp tests/store_tests.cpp
    tests/windows_smoke.cpp APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/check.hpp")
  set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/app.rc" APPEND PROPERTY
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/nooklet.ico")
endif()
add_library(nooklet_core src/core/task.cpp)
target_include_directories(nooklet_core PUBLIC src)
target_compile_definitions(nooklet_core PUBLIC NOOKLET_VERSION="${PROJECT_VERSION}")

add_library(nooklet_store src/storage/store.cpp)
target_link_libraries(nooklet_store PUBLIC nooklet_core)
if(WIN32)
  enable_language(RC)
  add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
  target_link_libraries(nooklet_store PRIVATE winsqlite3)
  add_library(nooklet_windows src/windows/platform.cpp)
  target_link_libraries(nooklet_windows PUBLIC nooklet_store PRIVATE shell32 ole32 advapi32)
  configure_file(assets/app.rc.in app.rc @ONLY)
  add_executable(nooklet src/cli/main.cpp "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
  target_link_libraries(nooklet PRIVATE nooklet_windows)
  add_library(desktop_ui src/windows/geometry.cpp src/windows/paint.cpp
    src/windows/list.cpp src/windows/calendar.cpp src/windows/form.cpp src/windows/window.cpp src/windows/selection.cpp)
  target_link_libraries(desktop_ui PUBLIC nooklet_windows
    PRIVATE comctl32 dwmapi gdiplus shcore ole32 oleaut32)
  add_executable(NookletDesktop WIN32 src/windows/main.cpp assets/nooklet.manifest
    "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
  target_link_libraries(NookletDesktop PRIVATE desktop_ui)
else()
  find_package(SQLite3 REQUIRED)
  target_link_libraries(nooklet_store PRIVATE SQLite::SQLite3)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(core_tests tests/core_tests.cpp)
  target_link_libraries(core_tests PRIVATE nooklet_core)
  add_test(NAME core COMMAND core_tests)
  add_executable(store_tests tests/store_tests.cpp)
  target_link_libraries(store_tests PRIVATE nooklet_store)
  add_test(NAME storage COMMAND store_tests)
  if(WIN32)
    add_executable(desktop_tests tests/desktop_tests.cpp assets/nooklet.manifest
      "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
    target_link_libraries(desktop_tests PRIVATE desktop_ui)
    add_test(NAME desktop COMMAND desktop_tests)
    set_tests_properties(desktop PROPERTIES TIMEOUT 35)
    add_executable(windows_smoke tests/windows_smoke.cpp assets/nooklet.manifest)
    target_link_libraries(windows_smoke PRIVATE desktop_ui psapi)
    find_package(Python3 3.9 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
      add_test(NAME cli COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_tests.py" $<TARGET_FILE:nooklet>)
      add_test(NAME selection COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/selection_tests.py")
    endif()
  endif()
endif()
