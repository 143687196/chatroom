# ==================== 查找依赖 ====================

# spdlog (header-only 或编译库)
find_package(spdlog REQUIRED)

# nlohmann-json (header-only)
find_package(nlohmann_json REQUIRED)

# OpenSSL (需要 SHA256)
find_package(OpenSSL REQUIRED)

# MySQL C API
find_path(MYSQL_INCLUDE_DIR mysql/mysql.h)
find_library(MYSQL_LIBRARY mysqlclient)
if(NOT MYSQL_INCLUDE_DIR OR NOT MYSQL_LIBRARY)
    message(FATAL_ERROR "MySQL client library not found. Install: sudo apt install libmysqlclient-dev")
endif()

# 客户端源文件（复用server中的common+protocol）
set(CLIENT_SOURCES
    main.cpp
    chat_client.cpp

    # 复用服务端的 common 和 protocol 源码（不重复编译）
    ${CMAKE_SOURCE_DIR}/server/common/logger.cpp
    ${CMAKE_SOURCE_DIR}/server/common/config.cpp
    ${CMAKE_SOURCE_DIR}/server/common/utils.cpp
    ${CMAKE_SOURCE_DIR}/server/protocol/binary_codec.cpp
    ${CMAKE_SOURCE_DIR}/server/protocol/json_codec.cpp
)

add_executable(chat_client ${CLIENT_SOURCES})

target_include_directories(chat_client PRIVATE
    ${CMAKE_SOURCE_DIR}/server  # 让#include "protocol/xxx.h" 能找到
)

target_link_libraries(chat_client PRIVATE
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    OpenSSL::SSL
    OpenSSL::Crypto
    pthread
)