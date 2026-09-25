cmake_minimum_required(VERSION 3.16)
project(cider_terminal_lyrics VERSION 2.1 LANGUAGES CXX)

add_executable(cider-lyrics src/main.cpp)
target_compile_features(cider-lyrics PRIVATE cxx_std_17)

find_package(Threads REQUIRED)
target_link_libraries(cider-lyrics PRIVATE Threads::Threads)

if(MSVC)
    target_compile_options(cider-lyrics PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(cider-lyrics PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_link_libraries(cider-lyrics PRIVATE ws2_32)
endif()
