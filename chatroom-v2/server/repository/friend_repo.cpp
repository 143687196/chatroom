/**
 * @file friend_repo.cpp
 * @brief 好友数据访问实现
 *
 * is_friend 查询说明：
 *   因为只存一条记录（A→B），查询"B 是 A 的好友吗"需要双向匹配：
 *   SELECT ... WHERE (user_id=A AND friend_id=B) OR (user_id=B AND friend_id=A)
 *   AND status=1
 */

#include "repository/friend_repo.h"
#include <spdlog/spdlog.h>
#include <sstream>

// ==================== 发送请求 ====================

bool FriendRepo::send_request(int user_id, int friend_id) {
    // 检查是否已有记录（任一方向）
    std::ostringstream check;
    check << "SELECT COUNT(*) FROM friends WHERE "
          << "((user_id=" << user_id << " AND friend_id=" << friend_id << ") "
          << " OR (user_id=" << friend_id << " AND friend_id=" << user_id << "))";
    if (mysql_query(conn_, check.str().c_str()) == 0) {
        MYSQL_RES* res = mysql_store_result(conn_);
        if (res) {
            MYSQL_ROW row = mysql_fetch_row(res);
            if (row && std::stoi(row[0]) > 0) {
                mysql_free_result(res);
                return false;  // 已存在记录
            }
            mysql_free_result(res);
        }
    }

    std::ostringstream sql;
    sql << "INSERT INTO friends (user_id, friend_id, status) VALUES ("
        << user_id << ", " << friend_id << ", 0)";
    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("send_request 失败: {}", mysql_error(conn_));
        return false;
    }
    spdlog::info("好友请求: {} → {}", user_id, friend_id);
    return true;
}

// ==================== 同意/拒绝 ====================

bool FriendRepo::accept_request(int request_id) {
    std::ostringstream sql;
    sql << "UPDATE friends SET status=1 WHERE id=" << request_id << " AND status=0";
    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("accept_request 失败: {}", mysql_error(conn_));
        return false;
    }
    spdlog::info("好友请求 id={} 已同意", request_id);
    return mysql_affected_rows(conn_) > 0;
}

bool FriendRepo::reject_request(int request_id) {
    std::ostringstream sql;
    sql << "UPDATE friends SET status=2 WHERE id=" << request_id << " AND status=0";
    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("reject_request 失败: {}", mysql_error(conn_));
        return false;
    }
    return mysql_affected_rows(conn_) > 0;
}

// ==================== 好友列表 ====================

std::vector<FriendInfo> FriendRepo::get_friends(int user_id) {
    std::vector<FriendInfo> list;

    // 双向查询：(user_id=我 AND friend_id=对方) OR (user_id=对方 AND friend_id=我)
    std::ostringstream sql;
    sql << "SELECT u.id, u.account, u.nickname, u.status FROM users u "
        << "JOIN friends f ON "
        << "((f.user_id=" << user_id << " AND f.friend_id=u.id) "
        << " OR (f.friend_id=" << user_id << " AND f.user_id=u.id)) "
        << "WHERE f.status=1 AND u.id!=" << user_id;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("get_friends 失败: {}", mysql_error(conn_));
        return list;
    }

    MYSQL_RES* res = mysql_store_result(conn_);
    if (!res) return list;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res))) {
        FriendInfo f;
        f.user_id  = row[0] ? std::stoi(row[0]) : 0;
        f.account  = row[1] ? row[1] : "";
        f.nickname = row[2] ? row[2] : "";
        f.status   = row[3] ? std::stoi(row[3]) : 0;
        list.push_back(f);
    }
    mysql_free_result(res);
    return list;
}

// ==================== 待处理请求 ====================

std::vector<FriendRequestInfo> FriendRepo::get_pending_requests(int user_id) {
    std::vector<FriendRequestInfo> list;

    // 查别人发给我的（friend_id=我）且 status=0 的请求
    std::ostringstream sql;
    sql << "SELECT f.id, f.user_id, u.nickname, u.account, f.created_at "
        << "FROM friends f JOIN users u ON f.user_id=u.id "
        << "WHERE f.friend_id=" << user_id << " AND f.status=0";

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("get_pending_requests 失败: {}", mysql_error(conn_));
        return list;
    }

    MYSQL_RES* res = mysql_store_result(conn_);
    if (!res) return list;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res))) {
        FriendRequestInfo r;
        r.request_id    = row[0] ? std::stoi(row[0]) : 0;
        r.from_user_id  = row[1] ? std::stoi(row[1]) : 0;
        r.from_nickname = row[2] ? row[2] : "";
        r.from_account  = row[3] ? row[3] : "";
        r.created_at    = row[4] ? row[4] : "";
        list.push_back(r);
    }
    mysql_free_result(res);
    return list;
}

// ==================== 判断好友 ====================

bool FriendRepo::is_friend(int user_a, int user_b) {
    std::ostringstream sql;
    sql << "SELECT COUNT(*) FROM friends WHERE status=1 AND "
        << "((user_id=" << user_a << " AND friend_id=" << user_b << ") "
        << " OR (user_id=" << user_b << " AND friend_id=" << user_a << "))";

    if (mysql_query(conn_, sql.str().c_str()) != 0) return false;
    MYSQL_RES* res = mysql_store_result(conn_);
    if (!res) return false;
    MYSQL_ROW row = mysql_fetch_row(res);
    bool is = row && std::stoi(row[0]) > 0;
    mysql_free_result(res);
    return is;
}

std::optional<FriendRecord> FriendRepo::find_friendship(int user_a, int user_b) {
    std::ostringstream sql;
    sql << "SELECT id, user_id, friend_id, status, created_at FROM friends WHERE "
        << "((user_id=" << user_a << " AND friend_id=" << user_b << ") "
        << " OR (user_id=" << user_b << " AND friend_id=" << user_a << "))";

    if (mysql_query(conn_, sql.str().c_str()) != 0) return std::nullopt;
    MYSQL_RES* res = mysql_store_result(conn_);
    if (!res) return std::nullopt;
    MYSQL_ROW row = mysql_fetch_row(res);
    if (!row) { mysql_free_result(res); return std::nullopt; }

    FriendRecord r;
    r.id        = row[0] ? std::stoi(row[0]) : 0;
    r.user_id   = row[1] ? std::stoi(row[1]) : 0;
    r.friend_id = row[2] ? std::stoi(row[2]) : 0;
    r.status    = row[3] ? std::stoi(row[3]) : 0;
    r.created_at= row[4] ? row[4] : "";
    mysql_free_result(res);
    return r;
}
