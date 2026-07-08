/**
 * @file message_repo.cpp
 * @brief 消息数据访问实现
 *
 * SQL 查询优化要点：
 *
 *   1. JOIN users 获取昵称：
 *      消息表只存 sender_id（整数），不存昵称（字符串）。
 *      原因是：用户改昵称时不需要更新所有历史消息。
 *      查询时 JOIN users 表实时获取当前昵称——空间换时间反过来。
 *
 *   2. 索引使用：
 *      idx_private (sender_id, receiver_id, created_at DESC)：
 *        WHERE (sender=A AND receiver=B) OR (sender=B AND receiver=A)
 *        复合索引覆盖了 sender_id 和 receiver_id 的筛选，
 *        created_at DESC 避免额外排序。
 *
 *   3. ORDER BY ... DESC + std::reverse：
 *      数据库按时间倒序查询（利用索引），拿到内存后反转为正序。
 *      如果直接 ORDER BY ASC，MySQL 需要全表扫描找最早的 N 条。
 *
 *   4. LIMIT 50：
 *      不一次加载太多历史——前端滚动到顶时再请求更早的消息。
 *      这是聊天应用的经典"上拉加载更多"模式。
 */

#include "repository/message_repo.h"
#include <spdlog/spdlog.h>
#include <sstream>
#include <algorithm>  // std::reverse

// ==================== 行转对象 ====================

MessageRecord MessageRepo::row_to_record(MYSQL_ROW row) {
    MessageRecord r;
    // SELECT m.id, m.sender_id, u.nickname, m.receiver_id, m.group_id, m.content, m.created_at
    //         [0]      [1]         [2]          [3]           [4]         [5]          [6]
    r.id               = row[0] ? std::stoll(row[0]) : 0;   // stoll: string → long long
    r.sender_id        = row[1] ? std::stoi(row[1])  : 0;
    r.sender_nickname  = row[2] ? row[2] : "";
    r.receiver_id      = row[3] ? std::stoi(row[3])  : 0;
    r.group_id         = row[4] ? std::stoi(row[4])  : 0;
    r.content          = row[5] ? row[5] : "";
    r.created_at       = row[6] ? row[6] : "";
    return r;
}

// ==================== 存储 ====================

MessageRecord MessageRepo::save(int sender_id, int receiver_id, int group_id,
                                const std::string& content) {
    // 构造 INSERT 语句
    // receiver_id 和 group_id 可能为 NULL（私聊设 receiver_id，群聊设 group_id）
    std::ostringstream sql;
    sql << "INSERT INTO messages (sender_id, receiver_id, group_id, content) VALUES ("
        << sender_id << ", ";

    if (receiver_id > 0)
        sql << receiver_id;
    else
        sql << "NULL";    // 非私聊 → receiver_id = NULL

    sql << ", ";

    if (group_id > 0)
        sql << group_id;
    else
        sql << "NULL";    // 非群聊 → group_id = NULL

    sql << ", '" << content << "')";

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("save message 失败: {}", mysql_error(conn_));
        return MessageRecord{};   // 返回空记录（id=0）表示失败
    }

    // 获取自增 ID，回查完整记录（含 JOIN 获取昵称）
    int64_t new_id = mysql_insert_id(conn_);
    std::ostringstream fetch_sql;
    fetch_sql << "SELECT m.id, m.sender_id, u.nickname, m.receiver_id, m.group_id, "
              << "m.content, m.created_at FROM messages m "
              << "JOIN users u ON m.sender_id = u.id WHERE m.id = " << new_id;

    if (mysql_query(conn_, fetch_sql.str().c_str()) != 0) {
        return MessageRecord{};
    }

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return MessageRecord{};

    MYSQL_ROW row = mysql_fetch_row(result);
    MessageRecord record;
    if (row) record = row_to_record(row);
    mysql_free_result(result);
    return record;
}

// ==================== 私聊历史 ====================

std::vector<MessageRecord> MessageRepo::fetch_private_history(int user_a, int user_b, int limit) {
    std::vector<MessageRecord> records;

    // 私聊是双向的：A发给B 或 B发给A 都属于他们的对话
    // 用 OR 条件匹配两个方向的消息
    std::ostringstream sql;
    sql << "SELECT m.id, m.sender_id, u.nickname, m.receiver_id, m.group_id, "
        << "m.content, m.created_at FROM messages m "
        << "JOIN users u ON m.sender_id = u.id "
        << "WHERE ((m.sender_id=" << user_a << " AND m.receiver_id=" << user_b << ") "
        << "   OR  (m.sender_id=" << user_b << " AND m.receiver_id=" << user_a << ")) "
        << "ORDER BY m.created_at DESC LIMIT " << limit;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("fetch_private_history 失败: {}", mysql_error(conn_));
        return records;
    }

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return records;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(result))) {
        records.push_back(row_to_record(row));
    }
    mysql_free_result(result);

    // 反转：数据库按 DESC 返回（最新在前），前端期望正序（最早在前）
    std::reverse(records.begin(), records.end());
    return records;
}

// ==================== 群聊历史 ====================

std::vector<MessageRecord> MessageRepo::fetch_group_history(int group_id, int limit) {
    std::vector<MessageRecord> records;

    std::ostringstream sql;
    sql << "SELECT m.id, m.sender_id, u.nickname, m.receiver_id, m.group_id, "
        << "m.content, m.created_at FROM messages m "
        << "JOIN users u ON m.sender_id = u.id "
        << "WHERE m.group_id = " << group_id << " "
        << "ORDER BY m.created_at DESC LIMIT " << limit;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("fetch_group_history 失败: {}", mysql_error(conn_));
        return records;
    }

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return records;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(result))) {
        records.push_back(row_to_record(row));
    }
    mysql_free_result(result);

    std::reverse(records.begin(), records.end());
    return records;
}

// ==================== 用户最近消息 ====================

std::vector<MessageRecord> MessageRepo::fetch_recent_for_user(int user_id, int limit) {
    std::vector<MessageRecord> records;

    // 三种情况的 OR：
    //   1. 我发的所有消息（sender_id = 自己）
    //   2. 发给我的私聊消息（receiver_id = 自己）
    //   3. 我所在群的消息（通过子查询获取我所在的群组列表）
    std::ostringstream sql;
    sql << "SELECT m.id, m.sender_id, u.nickname, m.receiver_id, m.group_id, "
        << "m.content, m.created_at FROM messages m "
        << "JOIN users u ON m.sender_id = u.id "
        << "WHERE m.sender_id = " << user_id
        << " OR m.receiver_id = " << user_id
        << " OR m.group_id IN ("
        << "  SELECT group_id FROM group_members WHERE user_id = " << user_id
        << ") ORDER BY m.created_at DESC LIMIT " << limit;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("fetch_recent_for_user 失败: {}", mysql_error(conn_));
        return records;
    }

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return records;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(result))) {
        records.push_back(row_to_record(row));
    }
    mysql_free_result(result);

    std::reverse(records.begin(), records.end());
    return records;
}
