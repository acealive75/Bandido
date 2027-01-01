cmake_minimum_required(VERSION 3.21)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

project(bandido VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)
include(CTest)

set(CLAP_SDK_ROOT "" CACHE PATH "Optional existing CLAP SDK source directory")
set(CLAP_BUILD_TESTS OFF CACHE BOOL "" FORCE)

if(CLAP_SDK_ROOT)
    add_subdirectory("${CLAP_SDK_ROOT}" "${CMAKE_BINARY_DIR}/clap-sdk" EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(
        clap-sdk
        URL "https://github.com/free-audio/clap/archive/refs/tags/1.2.2.tar.gz"
        URL_HASH "SHA256=1472bfe3b9f4eac3d7aca57d4a528f0c39709a2af82900253ce6a5b86e0b60e1"
    )
    FetchContent_MakeAvailable(clap-sdk)
endif()

add_library(bandido_lib STATIC
    src/plugin.cpp
    src/plugin_params.cpp
    src/plugin_gui.cpp
)

target_include_directories(bandido_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(bandido_lib PUBLIC clap)

if(WIN32)
    target_sources(bandido_lib PRIVATE src/gui_win32.cpp)
    target_link_libraries(bandido_lib PRIVATE user32 gdi32 comdlg32)
    target_compile_definitions(bandido_lib PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
else()
    target_sources(bandido_lib PRIVATE src/gui_stub.cpp)
endif()

if(MSVC)
    target_compile_options(bandido_lib PRIVATE /W4 /permissive- /utf-8)
    set_property(TARGET bandido_lib PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_compile_options(bandido_lib PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_library(bandido MODULE src/entry.cpp)
target_link_libraries(bandido PRIVATE bandido_lib)
set_target_properties(bandido PROPERTIES
    PREFIX ""
    SUFFIX ".clap"
    OUTPUT_NAME "Bandido"
)

if(MSVC)
    target_compile_options(bandido PRIVATE /W4 /permissive- /utf-8)
    set_property(TARGET bandido PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_compile_options(bandido PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(BUILD_TESTING)
    add_executable(bandido_filter_tests tests/filter_test_main.cpp)
    target_link_libraries(bandido_filter_tests PRIVATE bandido_lib)
    add_test(NAME bandido_filter_tests COMMAND bandido_filter_tests)

    add_executable(bandido_plugin_tests
        tests/plugin_test_main.cpp
        src/entry.cpp
    )
    target_link_libraries(bandido_plugin_tests PRIVATE bandido_lib)
    add_test(NAME bandido_plugin_tests COMMAND bandido_plugin_tests)

    foreach(target bandido_filter_tests bandido_plugin_tests)
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
            set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endforeach()
endif()

install(TARGETS bandido
    LIBRARY DESTINATION .
    RUNTIME DESTINATION .
)
install(FILES README.md LICENSE.txt THIRD_PARTY_NOTICES.md CLAP-LICENSE.txt OPENLADDER-LICENSE.txt DESTINATION .)
