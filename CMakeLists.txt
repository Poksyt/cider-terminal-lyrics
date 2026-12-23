cmake_minimum_required(VERSION 3.16)
project(cider_terminal_lyrics VERSION 1.1.0 LANGUAGES CXX)
add_executable(cider-lyrics
    src/main.cpp
    src/app.cpp
    src/cider.cpp
    src/config.cpp
    src/font.cpp
    src/http.cpp
    src/json.cpp
    src/media.cpp
    src/render.cpp
    src/terminal.cpp
    src/text.cpp
    src/ui.cpp)
target_compile_features(cider-lyrics PRIVATE cxx_std_17)
find_package(Threads REQUIRED)
target_link_libraries(cider-lyrics PRIVATE Threads::Threads)
if(MSVC)
    target_compile_options(cider-lyrics PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(cider-lyrics PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow)
endif()
if(WIN32)
    target_link_libraries(cider-lyrics PRIVATE ws2_32 ole32 winhttp windowscodecs mmdevapi)
endif()

option(CIDER_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
if(CIDER_WARNINGS_AS_ERRORS)
    if(MSVC)
        target_compile_options(cider-lyrics PRIVATE /WX)
    else()
        target_compile_options(cider-lyrics PRIVATE -Werror)
    endif()
endif()
