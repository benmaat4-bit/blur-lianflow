cmake_minimum_required(VERSION 3.20)

set(VCPKG_LIBRARY_LINKAGE static)
if(WIN32)
  set(VCPKG_TARGET_TRIPLET
      "x64-windows-static"
      CACHE STRING "")
endif()

# Force static runtime on Windows
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(blur LANGUAGES C CXX)

# global settings
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY
    ${PROJECT_SOURCE_DIR}/bin/${CMAKE_BUILD_TYPE})
set(CMAKE_BINARY_DIR ${PROJECT_SOURCE_DIR}/build/${CMAKE_BUILD_TYPE})

# packages
find_package(nlohmann_json CONFIG REQUIRED)
find_package(cpr CONFIG REQUIRED)
find_package(Boost REQUIRED COMPONENTS system filesystem)
find_package(CLI11 CONFIG REQUIRED)
if(WIN32)
  find_package(Freetype REQUIRED)
endif()
find_package(GTest CONFIG REQUIRED)
find_package(tl-expected CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)

# source files
file(GLOB_RECURSE COMMON_SOURCES "src/common/*.cpp")
file(GLOB_RECURSE CLI_SOURCES "src/cli/*.cpp")
file(GLOB_RECURSE GUI_SOURCES "src/gui/*.cpp")
file(GLOB_RECURSE CLI_TEST_SOURCES "tests/cli/*.cpp")
list(FILTER CLI_TEST_SOURCES EXCLUDE REGEX
     "^.*/tests/plot_weighting_functions/.*$")

# Create CLI sources without main for tests
set(CLI_SOURCES_NO_MAIN ${CLI_SOURCES})
list(FILTER CLI_SOURCES_NO_MAIN EXCLUDE REGEX ".*main\\.cpp$")

file(GLOB_RECURSE RESOURCES "resources/*")

# common
add_library(blur-common STATIC ${COMMON_SOURCES})
target_include_directories(blur-common PUBLIC src)
target_link_libraries(
  blur-common
  PUBLIC nlohmann_json::nlohmann_json
         cpr::cpr
         Boost::system
         Boost::filesystem
         Threads::Threads
         tl::expected
         spdlog::spdlog)
target_precompile_headers(blur-common PUBLIC src/common/common_pch.h)
target_compile_definitions(
  blur-common PUBLIC NOMINMAX BOOST_FILESYSTEM_NO_LIB
                     BOOST_FILESYSTEM_STATIC_LINK=1 SPDLOG_NO_EXCEPTIONS)

# common settings
function(setup_target target)
  target_include_directories(${target} PRIVATE src)
  target_link_libraries(
    ${target}
    PRIVATE nlohmann_json::nlohmann_json
            cpr::cpr
            Boost::system
            Boost::filesystem
            Threads::Threads
            tl::expected
            spdlog::spdlog)
  target_compile_definitions(${target} PRIVATE NOMINMAX BOOST_FILESYSTEM_NO_LIB
                                               BOOST_FILESYSTEM_STATIC_LINK=1)
  if(WIN32)
    set(${target} resources/resources_win32.rc)
  endif()
  if(APPLE)
    target_link_libraries(${target} PRIVATE "-framework CoreFoundation")

    get_target_property(is_bundle ${target} MACOSX_BUNDLE)

    if(is_bundle)
      set(BUILD_RESOURCES_DIR
          "$<TARGET_BUNDLE_DIR:${target}>/Contents/Resources")
    else()
      set(BUILD_RESOURCES_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
    endif()
  else()
    set(BUILD_RESOURCES_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
  endif()

  # copy vapoursynth scripts
  add_custom_command(
    TARGET ${target}
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${BUILD_RESOURCES_DIR}/lib
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PROJECT_SOURCE_DIR}/src/vapoursynth" ${BUILD_RESOURCES_DIR}/lib)
endfunction()

if(CMAKE_BUILD_TYPE STREQUAL Debug)
  add_definitions(-DDEBUGMODE -D_DEBUG)
else()
  add_definitions(-DNDEBUG)
endif()

# cli
add_executable(blur-cli ${CLI_SOURCES} ${RESOURCES})
target_link_libraries(blur-cli PRIVATE blur-common CLI11::CLI11)
target_precompile_headers(blur-cli PRIVATE src/cli/cli_pch.h)
setup_target(blur-cli)

# gui (Windows only: ImGui "LianFlow" frontend, Win32 + DirectX 11)
if(WIN32)
  find_package(cppwinrt CONFIG REQUIRED)
  set(LIANFLOW_DIR ${PROJECT_SOURCE_DIR}/dependencies/lianflow)

  add_library(
    lianflow STATIC
    ${LIANFLOW_DIR}/imgui.cpp
    ${LIANFLOW_DIR}/imgui_draw.cpp
    ${LIANFLOW_DIR}/imgui_tables.cpp
    ${LIANFLOW_DIR}/imgui_widgets.cpp
    ${LIANFLOW_DIR}/misc/freetype/imgui_freetype.cpp
    ${LIANFLOW_DIR}/backends/imgui_impl_win32.cpp
    ${LIANFLOW_DIR}/backends/imgui_impl_dx11.cpp
    ${LIANFLOW_DIR}/examples/example_win32_directx11/custom_widgets.cpp)
  target_include_directories(
    lianflow
    PUBLIC ${LIANFLOW_DIR} ${LIANFLOW_DIR}/backends
           ${LIANFLOW_DIR}/examples/example_win32_directx11)
  target_compile_definitions(lianflow PUBLIC NOMINMAX)
  target_link_libraries(lianflow PUBLIC Freetype::Freetype d3d11 dxgi
                                        d3dcompiler dwmapi)
  if(MSVC)
    target_compile_options(lianflow PRIVATE /utf-8 /w)
  endif()

  add_executable(blur WIN32 ${GUI_SOURCES} ${RESOURCES})

  # name the executable blur-gui on windows to stop nvidia from detecting it as
  # a game (blur 2010)
  set_target_properties(blur PROPERTIES OUTPUT_NAME "blur-gui")

  target_include_directories(blur PRIVATE src/gui)
  target_link_libraries(
    blur
    PRIVATE blur-common
            lianflow
            Shcore
            Shell32
            Ole32
            windowscodecs
            Microsoft::CppWinRT
            windowsapp)
  if(MSVC)
    target_compile_options(blur PRIVATE /utf-8)
  endif()

  target_precompile_headers(blur PRIVATE src/gui/gui_pch.h)
  setup_target(blur)
else()
  message(STATUS "The ImGui (LianFlow) GUI is Windows-only; building CLI and tests only.")
endif()

# tests
enable_testing()
add_executable(blur-tests ${CLI_SOURCES_NO_MAIN} ${CLI_TEST_SOURCES})
target_link_libraries(blur-tests PRIVATE blur-common GTest::gtest
                                         GTest::gtest_main CLI11::CLI11)
target_precompile_headers(blur-tests PRIVATE tests/cli/cli_test_pch.h)
setup_target(blur-tests)

include(CTest)
include(GoogleTest)
gtest_discover_tests(blur-tests)
