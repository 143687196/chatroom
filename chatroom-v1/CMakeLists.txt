# ============================================================
#  Linux C++ 多人 TCP 聊天室 — CMake 构建配置 (最终版)
#
#  使用方法：
#    Debug:   cd build && cmake .. -DCMAKE_BUILD_TYPE=Debug && make -j$(nproc)
#    Release: cd build && cmake .. -DCMAKE_BUILD_TYPE=Release && make -j$(nproc)
#
#  环境要求：
#    - CMake >= 3.10
#    - g++ (支持 C++11)
#    - Linux 操作系统 (内核 >= 2.6.17 支持 epoll)
#
#  生成产物：
#    - build/chat_server  聊天室服务端 (epoll 事件驱动 + 心跳)
#    - build/chat_client  聊天室客户端 (协议 + 终端原始模式)
# ============================================================
cmake_minimum_required(VERSION 3.10)

project(chatroom
    VERSION 4.0.0
    DESCRIPTION "Linux C++ 多人 TCP 聊天室（epoll + 心跳版）"
    LANGUAGES CXX
)

# ==================== C++ 标准 ====================
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ==================== 编译选项 ====================
# Debug: 调试符号 + 无优化 + DEBUG 宏启用调试日志
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -DDEBUG")

# Release: O2 优化 + NDEBUG 关闭 assert 和调试日志
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")

# 所有构建类型开启常用警告
add_compile_options(-Wall -Wextra)

# pthread: std::thread 需要（同时定义 _REENTRANT 等线程安全宏）
find_package(Threads REQUIRED)

# ==================== 头文件搜索路径 ====================
include_directories(${CMAKE_SOURCE_DIR}/include)

# ==================== 源文件列表 ====================
# 公共源文件
set(COMMON_SOURCES
    src/common.cpp      # 日志实现
    src/protocol.cpp    # 协议编解码 + recv_all/send_all
)

# 服务端源文件 (epoll 事件驱动 + 心跳检测)
set(SERVER_SOURCES
    src/server_main.cpp
    src/chat_server.cpp
    ${COMMON_SOURCES}
)

# 客户端源文件 (协议收发 + 终端原始模式 + UTF-8 安全输入)
set(CLIENT_SOURCES
    src/client_main.cpp
    src/chat_client.cpp
    ${COMMON_SOURCES}
)

# ==================== 生成可执行文件 ====================
add_executable(chat_server ${SERVER_SOURCES})
add_executable(chat_client ${CLIENT_SOURCES})

# 链接 pthread（chat_client 使用 std::thread）
target_link_libraries(chat_server Threads::Threads)
target_link_libraries(chat_client Threads::Threads)

# ==================== 构建信息输出 ====================
message(STATUS "========================================")
message(STATUS "  聊天室项目 v${PROJECT_VERSION}")
message(STATUS "  C++ 标准: C++${CMAKE_CXX_STANDARD}")
message(STATUS "  构建类型: ${CMAKE_BUILD_TYPE}")
message(STATUS "========================================")
