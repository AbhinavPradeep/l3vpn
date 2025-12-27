cmake_minimum_required(VERSION 3.28.3)

project(l3vpn)

add_executable(l3vpn 
    src/main.cpp
    src/tunnel.cpp
    src/util.cpp
)

target_include_directories(l3vpn
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include/l3vpn
)

