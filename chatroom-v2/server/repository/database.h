/**
 * @file database.h
 * @brief MySQL 数据库连接管理——RAII 封装
 *
 * 为什么需要封装？
 *   直接使用 MySQL C API 的 MYSQL* 指针有几个问题：
 *     1. 忘记 mysql_close() → 连接泄漏 → 数据库连接数耗尽
 *     2. 异常退出时跳过清理代码 → 同上
 *     3. 每次操作都要传 MYSQL* → 函数签名臃肿
 *
 * RAII (Resource Acquisition Is Initialization)：
 *   C++ 的核心资源管理哲学：在构造函数中获取资源，在析构函数中释放资源。
 *   Database 对象创建时 mysql_init+mysql_real_connect，
 *   对象销毁时自动 mysql_close，永远不会忘记释放。
 *
 * 当前设计：单连接模型
 *   配合 epoll 单线程事件循环，所有数据库操作串行执行。
 *   单连接的 QPS 上限约 1000-2000（取决于查询复杂度），
 *   对于聊天室场景完全够用。
 *
 * 未来扩展：连接池
 *   如果引入多线程处理业务逻辑，需要连接池保证线程安全。
 *   MySQL C API 的 mysql_real_connect 非线程安全，
 *   每个线程需要独立连接。可以扩展为：
 *     - 预先创建 N 个连接放入队列
 *     - 每次使用时从队列取、用完放回
 *     - 用 std::mutex + std::condition_variable 保护队列
 */

#ifndef CHATROOM_REPOSITORY_DATABASE_H_
#define CHATROOM_REPOSITORY_DATABASE_H_

#include <mysql/mysql.h>
#include <string>
#include "common/config.h"

class Database {
public:
    /**
     * @brief 打开数据库连接
     *
     * 执行 mysql_init → mysql_real_connect 流程。
     * 会自动设置 utf8mb4 字符集（支持 emoji 和全 Unicode）。
     *
     * @param cfg 数据库配置（host/port/user/password/dbname）
     * @return true 连接成功, false 失败（失败原因通过 spdlog 输出）
     */
    bool connect(const ServerConfig& cfg);

    /**
     * @brief 析构函数——自动关闭连接
     *
     * mysql_close() 是幂等操作（重复调用安全），
     * 但为了保险仍然检查 conn_ != nullptr。
     */
    ~Database();

    /// 获取原始 MYSQL* 句柄（供 repository 层使用）
    MYSQL* handle() { return conn_; }

    /**
     * @brief 检查连接是否有效
     *
     * mysql_ping() 会尝试向服务器发送 ping 命令，
     * 如果连接已断开会自动重连（前提是 mysql_options 设置了 MYSQL_OPT_RECONNECT）。
     *
     * @return true 连接正常, false 连接失效且无法恢复
     */
    bool is_connected();

private:
    MYSQL* conn_ = nullptr;  ///< MySQL 连接句柄，nullptr 表示未连接
};

#endif  // CHATROOM_REPOSITORY_DATABASE_H_
