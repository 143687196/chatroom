/**
 * @file group_service.cpp
 * @brief 群组服务实现
 */

#include "service/group_service.h"
#include <spdlog/spdlog.h>

// ==================== 创建群组 ====================

GroupResult GroupService::create_group(const std::string& name, int owner_id) {
    GroupResult result;

    // 校验：群名称不能为空
    if (name.empty()) {
        result.ok      = false;
        result.message = "群名称不能为空";
        return result;
    }

    // 校验：创建者必须存在
    auto owner = user_repo_->find_by_id(owner_id);
    if (!owner) {
        result.ok      = false;
        result.message = "创建者不存在";
        return result;
    }

    // 创建群组（group_repo 内部会自动将创建者加入为成员）
    Group group = group_repo_->create(name, owner_id);
    if (group.id <= 0) {
        result.ok      = false;
        result.message = "群组创建失败";
        return result;
    }

    result.ok    = true;
    result.group = group;
    spdlog::info("群组创建成功: id={} name={} owner={}", group.id, group.name, owner_id);
    return result;
}

// ==================== 加入群组 ====================

Result GroupService::join_group(int group_id, int user_id) {
    // 校验 1：群必须存在
    auto group = group_repo_->find_by_id(group_id);
    if (!group) {
        return {false, "群组不存在"};
    }

    // 校验 2：禁止重复加入
    if (group_repo_->is_member(group_id, user_id)) {
        return {false, "你已经在群中了"};
    }

    group_repo_->add_member(group_id, user_id);
    spdlog::info("用户 {} 加入群 {} ({})", user_id, group_id, group->name);
    return {true, ""};
}

// ==================== 离开群组 ====================

Result GroupService::leave_group(int group_id, int user_id) {
    // 校验：必须是群成员
    if (!group_repo_->is_member(group_id, user_id)) {
        return {false, "你不是该群成员"};
    }

    group_repo_->remove_member(group_id, user_id);
    spdlog::info("用户 {} 离开群 {}", user_id, group_id);
    return {true, ""};
}

// ==================== 查询 ====================

GroupListResult GroupService::list_my_groups(int user_id) {
    GroupListResult result;
    result.groups = group_repo_->find_by_user(user_id);
    result.ok      = true;
    return result;
}

MemberListResult GroupService::list_members(int group_id) {
    MemberListResult result;
    result.members = group_repo_->get_members(group_id);
    result.ok       = true;
    return result;
}
