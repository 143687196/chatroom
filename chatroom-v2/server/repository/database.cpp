/**
 * @file database.cpp
 * @brief MySQL 连接管理实现
 *
 * MySQL C API 连接标准流程：
 *   mysql_init() → mysql_options() → mysql_real_connect() → [使用] → mysql_close()
 *
 * mysql_init 做了什么？
 *   分配并初始化 MYSQL 结构体。
 *   这个结构体是 MySQL C API 的核心——所有后续操作（query/fetch/close）
 *   都需要这个句柄作为第一个参数。
 *   类似 Linux 的 fd 概念：一个整数/指针代表一个打开的资源。
 *
 * mysql_real_connect 参数说明：
 *   第 1 参数：MYSQL* 句柄（mysql_init 的返回值）
 *   第 2 参数：host（"localhost" 用 Unix socket 连接，比 TCP 更快）
 *   第 3 参数：user（不能是 root，否则违反最小权限原则）
 *   第 4 参数：password
 *   第 5 参数：database（连接同时指定数据库，省去 USE 语句）
 *   第 6 参数：port（0 表示用默认端口 3306）
 *   第 7 参数：unix_socket（nullptr = 用 TCP 连接，"localhost" 自动转 socket）
 *   第 8 参数：flags（0 = 无特殊标志）
 *
 * 为什么设置 utf8mb4？
 *   MySQL 默认字符集 latin1 不支持中文和 emoji。
 *   utf8mb4 是真正的 UTF-8（MySQL 的 "utf8" 是残缺版，只支持 3 字节），
 *   支持所有 Unicode 字符包括 emoji（4 字节 UTF-8）。
 *   每次连接都设置一次，防止服务器全局配置不一致。
 */

#include "repository/database.h"
#include <spdlog/spdlog.h>

bool Database::connect(const ServerConfig& cfg) {
    // ==================== 第 1 步：分配 MYSQL 句柄 ====================
    // nullptr 参数：mysql_init 自动调用 malloc 分配内存
    conn_ = mysql_init(nullptr);
    if (!conn_) {
        spdlog::error("mysql_init 失败——可能是内存不足");
        return false;
    }

    // ==================== 第 2 步：设置连接选项 ====================
    // MYSQL_SET_CHARSET_NAME: 强制 utf8mb4 字符集
    // 效果等同于连接后执行 SET NAMES utf8mb4
    mysql_options(conn_, MYSQL_SET_CHARSET_NAME, "utf8mb4");

    // ==================== 第 3 步：建立数据库连接 ====================
    // mysql_real_connect 返回值：
    //   MYSQL* (非 NULL) → 连接成功（值等于 conn_，所以通常不保存）
    //   NULL → 连接失败，用 mysql_error() 获取错误描述
    if (!mysql_real_connect(conn_,
                            cfg.db_host.c_str(),
                            cfg.db_user.c_str(),
                            cfg.db_password.c_str(),
                            cfg.db_name.c_str(),
                            cfg.db_port,
                            nullptr,  // unix_socket: nullptr = 用 TCP/IP
                            0)) {     // client_flag: 0 = 无特殊需求
        spdlog::error("MySQL 连接失败: {}", mysql_error(conn_));
        // mysql_error(conn_) 返回最近一次操作的错误描述，
        // 如 "Access denied for user 'chat'@'localhost'"
        return false;
    }

    spdlog::info("MySQL 连接成功: {}@{}:{}/{}",
                 cfg.db_user, cfg.db_host, cfg.db_port, cfg.db_name);
    return true;
}

Database::~Database() {
    if (conn_) {
        mysql_close(conn_);
        // 注意：析构函数中不调用 spdlog，因为全局 logger 可能已经析构。
        // 这就是"静态对象析构顺序问题"——C++ 不保证不同编译单元中
        // 静态对象的析构顺序。如果 spdlog 的全局 logger 比 Database
        // 先析构，这里打日志就会崩溃。
        conn_ = nullptr;
    }
}

bool Database::is_connected() {
    if (!conn_) return false;

    // mysql_ping: 检查连接是否存活
    // 返回 0 = 连接正常
    // 返回非 0 = 连接断开，且自动重连失败（或未设置自动重连）
    return mysql_ping(conn_) == 0;
}
