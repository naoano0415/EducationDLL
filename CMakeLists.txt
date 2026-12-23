cmake_minimum_required(VERSION 3.20)
project(EducationDLL LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_executable(EducationDLL WIN32
    src/main.cpp
)
target_link_libraries(EducationDLL PRIVATE ole32 advapi32 shell32)
target_compile_definitions(EducationDLL PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
if(MSVC)
    target_compile_options(EducationDLL PRIVATE /W4 /utf-8)
endif()

add_executable(option WIN32
    src/option.cpp
    src/mod_manifest.cpp
    src/option.manifest
)
target_include_directories(option PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(option PRIVATE
    user32
    gdi32
    gdiplus
    comctl32
    comdlg32
    shell32
    ole32
    uuid
    uxtheme
    dwmapi
    winhttp
    bcrypt
)
target_compile_definitions(option PRIVATE UNICODE _UNICODE NOMINMAX)
if(MSVC)
    target_compile_options(option PRIVATE /W4 /utf-8)
endif()
