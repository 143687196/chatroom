/**
 * @file group_repo.cpp
 * @brief 群组数据访问实现
 *
 * 群组创建的事务性考虑：
 *   create 方法执行了两步操作：
 *     1. INSERT INTO groups（创建群）
 *     2. INSERT INTO group_members（群主加入）
 *   当前实现中这两步不是事务的——如果第 2 步失败，群已创建但群主不在群中。
 *   生产环境应用 BEGIN/COMMIT/ROLLBACK 包裹两个 INSERT。
 *   对于学习项目，两步失败的概率极低，可以接受。
 *
 * MySQL 保留字处理：
 *   `groups` 在 MySQL 8.0.2+ 成为保留字。
 *   表名必须用反引号包裹，否则 SQL 解析报错：
 *     "You have an error in your SQL syntax near 'groups'"
 */

#include "repository/group_repo.h"
#include <spdlog/spdlog.h>
#include <sstream>

// ==================== 创建群组 ====================

Group GroupRepo::create(const std::string& name, int owner_id) {
    // 第 1 步：插入群组基本信息
    std::ostringstream sql;
    sql << "INSERT INTO `groups` (name, owner_id) VALUES ('"
        << name << "', " << owner_id << ")";

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("create group 失败: {}", mysql_error(conn_));
        return Group{};  // 返回空 Group（id=0）表示失败
    }

    // 第 2 步：群主自动加入
    int new_id = mysql_insert_id(conn_);
    add_member(new_id, owner_id);

    // 第 3 步：回查完整记录
    auto group = find_by_id(new_id);
    return group.value_or(Group{});
}

// ==================== 按 ID 查找 ====================

std::optional<Group> GroupRepo::find_by_id(int group_id) {
    std::ostringstream sql;
    sql << "SELECT id, name, owner_id, created_at FROM `groups` WHERE id=" << group_id;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("find_by_id group 失败: {}", mysql_error(conn_));
        return std::nullopt;
    }

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return std::nullopt;

    MYSQL_ROW row = mysql_fetch_row(result);
    if (!row) {
        mysql_free_result(result);
        return std::nullopt;   // 群不存在
    }

    Group g;
    g.id         = row[0] ? std::stoi(row[0]) : 0;
    g.name       = row[1] ? row[1] : "";
    g.owner_id   = row[2] ? std::stoi(row[2]) : 0;
    g.created_at = row[3] ? row[3] : "";

    mysql_free_result(result);
    return g;
}

// ==================== 成员管理 ====================

void GroupRepo::add_member(int group_id, int user_id) {
    std::ostringstream sql;
    sql << "INSERT INTO group_members (group_id, user_id) VALUES ("
        << group_id << ", " << user_id << ")";

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        // 如果是重复加入（DUPLICATE KEY），不打印错误——静默忽略
        // 其他错误才输出日志
        if (mysql_errno(conn_) != 1062) {  // 1062 = ER_DUP_ENTRY
            spdlog::error("add_member 失败: {}", mysql_error(conn_));
        }
    }
}

void GroupRepo::remove_member(int group_id, int user_id) {
    std::ostringstream sql;
    sql << "DELETE FROM group_members WHERE group_id="
        << group_id << " AND user_id=" << user_id;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("remove_member 失败: {}", mysql_error(conn_));
    }
}

// ==================== 查询用户的群组 ====================

std::vector<Group> GroupRepo::find_by_user(int user_id) {
    std::vector<Group> groups;

    // JOIN：从 group_members 找到用户的群组 ID，再 JOIN groups 获取群信息
    std::ostringstream sql;
    sql << "SELECT g.id, g.name, g.owner_id, g.created_at "
        << "FROM `groups` g JOIN group_members gm ON g.id = gm.group_id "
        << "WHERE gm.user_id = " << user_id;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("find_by_user groups 失败: {}", mysql_error(conn_));
        return groups;
    }

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return groups;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(result))) {
        Group g;
        g.id         = row[0] ? std::stoi(row[0]) : 0;
        g.name       = row[1] ? row[1] : "";
        g.owner_id   = row[2] ? std::stoi(row[2]) : 0;
        g.created_at = row[3] ? row[3] : "";
        groups.push_back(g);
    }

    mysql_free_result(result);
    return groups;
}

// ==================== 查询群成员 ====================

std::vector<GroupMember> GroupRepo::get_members(int group_id) {
    std::vector<GroupMember> members;

    // JOIN users 获取成员昵称
    std::ostringstream sql;
    sql << "SELECT gm.user_id, u.nickname, gm.joined_at "
        << "FROM group_members gm JOIN users u ON gm.user_id = u.id "
        << "WHERE gm.group_id = " << group_id;

    if (mysql_query(conn_, sql.str().c_str()) != 0) {
        spdlog::error("get_members 失败: {}", mysql_error(conn_));
        return members;
    }

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return members;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(result))) {
        GroupMember m;
        m.user_id   = row[0] ? std::stoi(row[0]) : 0;
        m.nickname  = row[1] ? row[1] : "";
        m.joined_at = row[2] ? row[2] : "";
        members.push_back(m);
    }

    mysql_free_result(result);
    return members;
}

// ==================== 成员检查 ====================

bool GroupRepo::is_member(int group_id, int user_id) {
    std::ostringstream sql;
    sql << "SELECT COUNT(*) FROM group_members "
        << "WHERE group_id = " << group_id << " AND user_id = " << user_id;

    if (mysql_query(conn_, sql.str().c_str()) != 0) return false;

    MYSQL_RES* result = mysql_store_result(conn_);
    if (!result) return false;

    MYSQL_ROW row = mysql_fetch_row(result);
    bool is = row && std::stoi(row[0]) > 0;
    mysql_free_result(result);
    return is;
}
