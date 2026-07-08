/**
 * @file group_service.h
 * @brief 群组服务——处理群组的创建和管理
 *
 * 群组业务规则：
 *   - 创建群组时，创建者自动成为群主 + 第一个成员
 *   - 只有群成员才能发送群消息（由 ChatService 校验）
 *   - 加入群组前检查是否已在群中（防重复）
 *   - 离开群组不需要是群主也能退（群主退群后群仍存在）
 */

#ifndef CHATROOM_SERVICE_GROUP_SERVICE_H_
#define CHATROOM_SERVICE_GROUP_SERVICE_H_

#include "repository/group_repo.h"
#include "repository/user_repo.h"
#include "common/types.h"
#include <memory>
#include <vector>

/// 群组操作结果
struct GroupResult {
    bool ok = false;
    std::string message;
    Group group;               ///< 成功时包含群组信息
};

/// 群成员列表结果
struct MemberListResult {
    bool ok = false;
    std::vector<GroupMember> members;
};

/// 群组列表结果
struct GroupListResult {
    bool ok = false;
    std::vector<Group> groups;
};

class GroupService {
public:
    GroupService(std::shared_ptr<GroupRepo> group_repo,
                 std::shared_ptr<UserRepo>  user_repo)
        : group_repo_(group_repo), user_repo_(user_repo) {}

    /// 创建群组（创建者自动成为群主+第一个成员）
    GroupResult create_group(const std::string& name, int owner_id);

    /// 加入群组（检查群存在 + 禁止重复加入）
    Result join_group(int group_id, int user_id);

    /// 离开群组
    Result leave_group(int group_id, int user_id);

    /// 获取用户加入的所有群组
    GroupListResult list_my_groups(int user_id);

    /// 获取群成员列表
    MemberListResult list_members(int group_id);

private:
    std::shared_ptr<GroupRepo> group_repo_;
    std::shared_ptr<UserRepo>  user_repo_;
};

#endif  // CHATROOM_SERVICE_GROUP_SERVICE_H_
