cmake_minimum_required(VERSION 3.22)
project(win-super-key VERSION 0.1.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(WSK_BUILD_TESTS "Build unit tests for platform-independent core" ON)

if(MSVC)
    # Size over speed: the hooks do trivial work, and the exe links the CRT statically.
    string(REPLACE "/O2" "/O1" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

add_library(win_super_key_core STATIC
    src/core/config.cpp
    src/core/geometry.cpp
    src/core/state.cpp
)

target_include_directories(win_super_key_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(MSVC)
    target_compile_options(win_super_key_core PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(win_super_key_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    add_executable(win-super-key WIN32
        src/win32/main.cpp
        src/win32/hooks.cpp
        src/win32/window.cpp
        src/win32/worker.cpp
        src/win32/tray.cpp
        src/win32/settings_dlg.cpp
        src/win32/system.cpp
        assets/app.rc
    )

    # The VERSIONINFO block in assets/app.rc takes the version from here; it needs all four numbers.
    set(WSK_VERSION_TWEAK 0)
    if(PROJECT_VERSION_TWEAK)
        set(WSK_VERSION_TWEAK ${PROJECT_VERSION_TWEAK})
    endif()
    file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/version.h CONTENT [[
#define WSK_VERSION_MAJOR @PROJECT_VERSION_MAJOR@
#define WSK_VERSION_MINOR @PROJECT_VERSION_MINOR@
#define WSK_VERSION_PATCH @PROJECT_VERSION_PATCH@
#define WSK_VERSION_TWEAK @WSK_VERSION_TWEAK@
#define WSK_VERSION_STR "@PROJECT_VERSION@"
]] @ONLY)
    target_include_directories(win-super-key PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

    target_link_libraries(win-super-key PRIVATE
        win_super_key_core
        user32
        dwmapi
        shell32
        ole32
        advapi32
        comctl32
        gdi32
    )

    target_compile_definitions(win-super-key PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=0x0A00
    )

    if(MSVC)
        target_compile_options(win-super-key PRIVATE /W4 /permissive- /utf-8)
        target_link_options(win-super-key PRIVATE /MANIFEST:NO)
        set_property(TARGET win-super-key PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        set_property(TARGET win_super_key_core PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    else()
        target_compile_options(win-super-key PRIVATE -Wall -Wextra -Wpedantic -municode)
        target_link_options(win-super-key PRIVATE -municode -static -static-libgcc -static-libstdc++)
    endif()
endif()

if(WSK_BUILD_TESTS)
    enable_testing()

    add_executable(win_super_key_tests
        tests/test_core.cpp
    )

    target_link_libraries(win_super_key_tests PRIVATE win_super_key_core)

    if(MSVC)
        target_compile_options(win_super_key_tests PRIVATE /W4 /permissive- /utf-8)
        set_property(TARGET win_super_key_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    else()
        target_compile_options(win_super_key_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME core_tests COMMAND win_super_key_tests)
endif()
