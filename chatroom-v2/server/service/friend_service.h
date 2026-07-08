/**
 * @file friend_service.h
 * @brief 好友服务——好友请求/同意/拒绝/列表
 */

#ifndef CHATROOM_SERVICE_FRIEND_SERVICE_H_
#define CHATROOM_SERVICE_FRIEND_SERVICE_H_

#include "repository/friend_repo.h"
#include "repository/user_repo.h"
#include "common/types.h"
#include <memory>

class FriendService {
public:
    FriendService(std::shared_ptr<FriendRepo> friend_repo,
                  std::shared_ptr<UserRepo>  user_repo)
        : friend_repo_(friend_repo), user_repo_(user_repo) {}

    /// 发送好友请求（校验：对方存在、不能加自己、不能重复）
    Result send_request(int from_user_id, int to_user_id);

    /// 同意好友请求
    Result accept_request(int user_id, int request_id);

    /// 拒绝好友请求
    Result reject_request(int user_id, int request_id);

    /// 获取好友列表
    std::vector<FriendInfo> get_friends(int user_id);

    /// 获取待处理的好友请求
    std::vector<FriendRequestInfo> get_pending_requests(int user_id);

    /// 获取在线用户（加好友时浏览）
    std::vector<FriendInfo> get_online_users(int user_id);

private:
    std::shared_ptr<FriendRepo> friend_repo_;
    std::shared_ptr<UserRepo>   user_repo_;
};

#endif  // CHATROOM_SERVICE_FRIEND_SERVICE_H_
