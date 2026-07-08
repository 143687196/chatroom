cmake_minimum_required(VERSION 3.16)
project(chatroom-v2 VERSION 2.0.0
    DESCRIPTION "C++ 多人聊天室 v2"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 默认 Debug 构建（不加 -DCMAKE_BUILD_TYPE 时自动用 Debug）
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "构建类型: Debug/Release" FORCE)
endif()

set(CMAKE_CXX_FLAGS_DEBUG "-g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
add_compile_options(-Wall -Wextra)

add_subdirectory(server)
add_subdirectory(client_terminal)
