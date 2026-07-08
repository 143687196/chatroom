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

# ==================== 头文件路径 ====================
# 让 #include "common/logger.h" 自动从 server/ 目录查找
include_directories(${CMAKE_CURRENT_SOURCE_DIR})
include_directories(${MYSQL_INCLUDE_DIR})

# ==================== 源文件 ====================
set(COMMON_SOURCES
    common/logger.cpp
    common/config.cpp
    common/utils.cpp
)

set(REPOSITORY_SOURCES
    repository/database.cpp
    repository/user_repo.cpp
    repository/message_repo.cpp
    repository/group_repo.cpp
    repository/friend_repo.cpp
)

set(SERVICE_SOURCES
    service/auth_service.cpp
    service/chat_service.cpp
    service/group_service.cpp
    service/friend_service.cpp
)

set(PROTOCOL_SOURCES
    protocol/binary_codec.cpp
    protocol/json_codec.cpp
    protocol/ws_frame.cpp
)

set(TRANSPORT_SOURCES
    transport/tcp_session.cpp
    transport/tcp_acceptor.cpp
    transport/ws_session.cpp
    transport/ws_acceptor.cpp
)

set(HANDLER_SOURCES
    handler/message_handler.cpp
)

set(SERVER_SOURCES
    main.cpp
    ${COMMON_SOURCES}
    ${REPOSITORY_SOURCES}
    ${SERVICE_SOURCES}
    ${PROTOCOL_SOURCES}
    ${TRANSPORT_SOURCES}
    ${HANDLER_SOURCES}
)


add_executable(chat_server ${SERVER_SOURCES})

# ==================== 链接 ====================
target_link_libraries(chat_server PRIVATE
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    OpenSSL::SSL
    OpenSSL::Crypto
    ${MYSQL_LIBRARY}
    pthread
)

# ==================== 构建信息 ====================
message(STATUS "========================================")
message(STATUS "  chatroom-v2 v${CMAKE_PROJECT_VERSION}")
message(STATUS "  C++ 标准: C++17")
message(STATUS "========================================")
