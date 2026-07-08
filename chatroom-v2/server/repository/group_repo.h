/**
 * @file group_repo.h
 * @brief 群组数据访问层
 *
 * 群组管理的核心操作：
 *   - 创建群组（创建者自动成为群主+第一个成员）
 *   - 加入/离开群组
 *   - 查询用户的群组列表
 *   - 查询群的成员列表
 *
 * members 消息表的外键设计：
 *   group_members 和 groups 建立 FOREIGN KEY 关系，
 *   当 groups 中的群被删除时，group_members 中对应的行也应该被清理。
 *   当前 schema 中没有 ON DELETE CASCADE，所以删除群需要手动清理。
 */

#ifndef CHATROOM_REPOSITORY_GROUP_REPO_H_
#define CHATROOM_REPOSITORY_GROUP_REPO_H_

#include "model/group.h"
#include <mysql/mysql.h>
#include <vector>
#include <optional>

class GroupRepo {
public:
    explicit GroupRepo(MYSQL* conn) : conn_(conn) {}

    // ==================== 群组操作 ====================

    /// 创建群组（自动将 owner 加入为第一个成员）
    Group create(const std::string& name, int owner_id);

    /// 根据 ID 查找群组
    std::optional<Group> find_by_id(int group_id);

    // ==================== 成员操作 ====================

    /**
     * @brief 添加成员
     *
     * 前置条件：调用方需先检查用户是否已在群中（避免联合主键冲突）。
     * 如果重复加入，INSERT 报错 DUPLICATE KEY，当前实现忽略错误。
     */
    void add_member(int group_id, int user_id);

    /// 移除成员（退出/踢出）
    void remove_member(int group_id, int user_id);

    // ==================== 查询 ====================

    /// 查询用户加入的所有群组
    std::vector<Group> find_by_user(int user_id);

    /// 获取群成员列表（含用户昵称）
    std::vector<GroupMember> get_members(int group_id);

    /// 检查用户是否在群中（权限校验用）
    bool is_member(int group_id, int user_id);

private:
    MYSQL* conn_;
};

#endif  // CHATROOM_REPOSITORY_GROUP_REPO_H_
