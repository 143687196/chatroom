/**
 * @file friend_service.cpp
 * @brief 好友服务实现
 */

#include "service/friend_service.h"
#include <spdlog/spdlog.h>

Result FriendService::send_request(int from_user_id, int to_user_id) {
    if (from_user_id == to_user_id) {
        return {false, "不能添加自己为好友"};
    }

    auto target = user_repo_->find_by_id(to_user_id);
    if (!target) {
        return {false, "对方账号不存在"};
    }

    if (friend_repo_->is_friend(from_user_id, to_user_id)) {
        return {false, "你们已经是好友了"};
    }

    // 检查是否有待处理的请求
    auto existing = friend_repo_->find_friendship(from_user_id, to_user_id);
    if (existing && existing->status == 0) {
        if (existing->user_id == from_user_id) {
            return {false, "你已经发送过好友请求，请等待对方同意"};
        } else {
            return {false, "对方已经向你发送了好友请求，请直接同意"};
        }
    }

    bool ok = friend_repo_->send_request(from_user_id, to_user_id);
    return ok ? Result{true, "好友请求已发送"} : Result{false, "发送失败"};
}

Result FriendService::accept_request(int user_id, int request_id) {
    // 安全：只能同意发给自己的请求
    auto pending = friend_repo_->get_pending_requests(user_id);
    bool found = false;
    for (auto& r : pending) {
        if (r.request_id == request_id) { found = true; break; }
    }
    if (!found) {
        return {false, "请求不存在或已处理"};
    }

    bool ok = friend_repo_->accept_request(request_id);
    return ok ? Result{true, "已添加为好友"} : Result{false, "操作失败"};
}

Result FriendService::reject_request(int user_id, int request_id) {
    auto pending = friend_repo_->get_pending_requests(user_id);
    bool found = false;
    for (auto& r : pending) {
        if (r.request_id == request_id) { found = true; break; }
    }
    if (!found) {
        return {false, "请求不存在或已处理"};
    }

    bool ok = friend_repo_->reject_request(request_id);
    return ok ? Result{true, "已拒绝"} : Result{false, "操作失败"};
}

std::vector<FriendInfo> FriendService::get_friends(int user_id) {
    return friend_repo_->get_friends(user_id);
}

std::vector<FriendRequestInfo> FriendService::get_pending_requests(int user_id) {
    return friend_repo_->get_pending_requests(user_id);
}

std::vector<FriendInfo> FriendService::get_online_users(int user_id) {
    auto users = user_repo_->get_online_users();
    std::vector<FriendInfo> result;
    for (auto& u : users) {
        if (u.id == user_id) continue;
        FriendInfo f;
        f.user_id  = u.id;
        f.account  = u.account;
        f.nickname = u.nickname;
        f.status   = u.status;
        result.push_back(f);
    }
    return result;
}
