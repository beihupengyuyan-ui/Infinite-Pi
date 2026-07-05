cmake_minimum_required(VERSION 3.20)
project(InfinitePi)

set(CMAKE_CXX_STANDARD 20)

find_package(Threads REQUIRED)

add_executable(InfinitePi main.cpp)

target_link_libraries(InfinitePi PRIVATE Threads::Threads)
