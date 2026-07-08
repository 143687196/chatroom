/**
 * @file user_repo.cpp
 * @brief 用户数据访问实现
 *
 * MySQL C API 查询标准流程：
 *
 *   1. 构造 SQL 字符串（本节用字符串拼接）
 *      ↓
 *   2. mysql_query(conn, sql)
 *      执行 SQL，结果存储在服务端。
 *      返回 0 = 成功，非 0 = 语法错误/权限不足等。
 *      ↓
 *   3. mysql_store_result(conn)
 *      将服务端结果集下载到客户端内存（MYSQL_RES）。
 *      对于 SELECT 必须调用，对于 INSERT/UPDATE/DELETE 可跳过
 *      （用 mysql_affected_rows 获取影响行数即可）。
 *      ↓
 *   4. mysql_fetch_row(result)
 *      逐行读取结果。每调用一次返回下一行，读到末尾返回 nullptr。
 *      MYSQL_ROW 是 char** 类型（字符串数组，每列一个 char*）。
 *      ↓
 *   5. mysql_free_result(result)
 *      释放结果集内存。如果不调会内存泄漏。
 *      注意：只释放客户端内存，服务端资源在 mysql_store_result 时就释放了。
 *
 * 关于 SQL 注入的说明：
 *   当前代码用字符串拼接构造 SQL，存在 SQL 注入风险。
 *   例如：用户的昵称如果是 "Alice'; DROP TABLE users; --"
 *   这会把 SQL 变成：INSERT INTO users (..., nickname) VALUES (..., 'Alice'; DROP TABLE users; --')
 *   生产环境必须使用 prepared statement：
 *     mysql_stmt_init → mysql_stmt_prepare → mysql_stmt_bind_param → mysql_stmt_execute
 *   学习项目中用户输入的昵称和消息内容不经过外部攻击，可以接受简单拼接。
 */

#include "repository/user_repo.h"
#include <spdlog/spdlog.h>
#include <cstring>     // std::strlen (但当前未直接用)
#include <sstream>     // std::ostringstream

// ==================== 行转对象 ====================

/**
 * MYSQL_ROW 是 char** 类型，每个元素是 SELECT 结果的一列。
 * row[0] = 第 1 列（id），row[1] = 第 2 列（account），依此类推。
 * 列的顺序由 SQL 中的 SELECT 子句决定。
 *
 * 每个列值可能为 NULL——此时 row[i] == nullptr。
 * 如果直接用 std::string(row[i])，nullptr 会导致未定义行为（通常崩溃）。
 * 所以每个赋值前都要检查 row[i] != nullptr。
 */
User UserRepo::row_to_user(MYSQL_ROW row) {
    User u;
    u.id            = row[0] ? std::stoi(row[0]) : 0;   // std::stoi: string → int
    u.account       = row[1] ? row[1] : "";             // 三目运算符: nullptr → ""
    u.password_hash = row[2] ? row[2] : "";
    u.salt          = row[3] ? row[3] : "";
    u.nickname      = row[4] ? row[4] : "";
    u.status        = row[5] ? std::stoi(row[5]) : 0;
    u.last_login    = row[6] ? row[6] : "";
    u.created_at    = row[7] ? row[7] : "";
    return u;
}

// ==================== 按账号查找 ====================

std::optional<User> UserRepo::find_by_account(const std::string& account) {
    // 构造 SELECT 语句
    // 注意：account 字段来自服务端生成，不是用户输入，所以不存在注入风险
    std::ostringstream sql;
    sql << "SELECT id, account, password, salt, nickname, status, last_login, created_at "
        << "FROM users WHERE account='" << account << "'";

    // 执行查询
    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("find_by_account 查询失败: {}", mysql_error(conn_));
        return std::nullopt;
    }

    // 获取结果集
    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) {
        // mysql_store_result 返回 nullptr：
        //   可能是结果集太大（内存不足）或查询不是 SELECT
        return std::nullopt;
    }

    // 读取第一行（account 是 UNIQUE 的，最多一行）
    MYSQL_ROW row = mysql_fetch_row(result);
    if (!row) {
        // 没有匹配的行 → 用户不存在
        mysql_free_result(result);
        return std::nullopt;
    }

    User user = row_to_user(row);
    mysql_free_result(result);
    return user;  // std::optional 自动包装
}

// ==================== 按 ID 查找 ====================

std::optional<User> UserRepo::find_by_id(int id) {
    std::ostringstream sql;
    // id 是 int，没有注入风险（不可能包含 SQL 关键字）
    sql << "SELECT id, account, password, salt, nickname, status, last_login, created_at "
        << "FROM users WHERE id=" << id;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("find_by_id 查询失败: {}", mysql_error(conn_));
        return std::nullopt;
    }

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return std::nullopt;

    MYSQL_ROW row = mysql_fetch_row(result);
    if (!row) {
        mysql_free_result(result);
        return std::nullopt;
    }

    User user = row_to_user(row);
    mysql_free_result(result);
    return user;
}

// ==================== 创建用户 ====================

User UserRepo::create(const std::string& password_hash, const std::string& salt,
                      const std::string& account, const std::string& nickname) {
    // 构造 INSERT 语句
    // status=1：注册后默认在线
    std::ostringstream sql;
    sql << "INSERT INTO users (account, password, salt, nickname, status) VALUES ('"
        << account << "', '"
        << password_hash << "', '"
        << salt << "', '"
        << nickname << "', 1)";

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("create user 失败: {}", mysql_error(conn_));
        return User{};  // 返回 id=0 的空 User 表示失败
    }

    // mysql_insert_id：返回最近一次 INSERT 产生的自增 id
    // 必须在同一个连接中立即调用（在其他查询之前）
    int new_id = mysql_insert_id(conn_);

    // 回查刚创建的完整记录
    auto user = find_by_id(new_id);
    return user.value_or(User{});
}

// ==================== 更新状态 ====================

void UserRepo::update_status(int user_id, int status) {
    std::ostringstream sql;
    sql << "UPDATE users SET status=" << status << " WHERE id=" << user_id;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("update_status 失败 (user_id={}): {}", user_id, mysql_error(conn_));
    }
}

void UserRepo::update_last_login(int user_id) {
    // NOW() — MySQL 内置函数，返回当前 DATETIME
    std::ostringstream sql;
    sql << "UPDATE users SET last_login=NOW() WHERE id=" << user_id;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("update_last_login 失败 (user_id={}): {}", user_id, mysql_error(conn_));
    }
}

// ==================== 其他查询 ====================

bool UserRepo::account_exists(const std::string& account) {
    // COUNT(*) 比 SELECT * 高效——不需要传输所有列数据
    std::ostringstream sql;
    sql << "SELECT COUNT(*) FROM users WHERE account='" << account << "'";

    if (mysql_query(conn_, sql.str().c_str()) != 0) return false;

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return false;

    MYSQL_ROW row = mysql_fetch_row(result);
    // COUNT(*) 始终返回一行，row[0] 是计数字符串
    bool exists = row && std::stoi(row[0]) > 0;
    mysql_free_result(result);
    return exists;
}

std::vector<User> UserRepo::get_online_users() {
    std::vector<User> users;

    // status=1 = 在线
    const char* sql = "SELECT id, account, password, salt, nickname, status, last_login, created_at FROM users WHERE status=1";

    if (mysql_query(conn_, sql) != 0) {
        spdlog::error("get_online_users 失败: {}", mysql_error(conn_));
        return users;
    }

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return users;

    // 逐行读取：mysql_fetch_row 每次返回下一行，读完返回 nullptr
    MYSQL_ROW row;
    while ((row = mysql_fetch_row(result))) {
        users.push_back(row_to_user(row));
    }

    mysql_free_result(result);
    return users;
}
