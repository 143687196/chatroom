/**
 * @file friend_repo.h
 * @brief 好友数据访问层
 *
 * 好友关系存储规则：
 *   只有 status=1（已同意）的记录才视为好友关系。
 *   A 加 B 为好友后，双方在 friends 表中只有一条记录（user_id=A, friend_id=B）。
 *   查询"B 的好友列表"时需要查 user_id=B OR friend_id=B 且 status=1。
 *
 * 为什么用双向查询而不是存两条记录？
 *   如果 A 加 B 后写入两条（A→B 和 B→A），数据冗余且状态要同步更新。
 *   单条记录 + 双向查询更干净。
 */

#ifndef CHATROOM_REPOSITORY_FRIEND_REPO_H_
#define CHATROOM_REPOSITORY_FRIEND_REPO_H_

#include <mysql/mysql.h>
#include <string>
#include <vector>
#include <optional>

/// 好友关系记录
struct FriendRecord {
    int    id;
    int    user_id;        ///< 发起方
    int    friend_id;      ///< 接收方
    int    status;         ///< 0=待同意 1=已同意 2=已拒绝
    std::string created_at;
};

/// 待处理好友请求（用于展示"谁想加我"）
struct FriendRequestInfo {
    int         request_id;
    int         from_user_id;
    std::string from_nickname;
    std::string from_account;
    std::string created_at;
};

/// 好友信息（用于好友列表展示）
struct FriendInfo {
    int         user_id;
    std::string account;
    std::string nickname;
    int         status;          ///< 在线状态
};

class FriendRepo {
public:
    explicit FriendRepo(MYSQL* conn) : conn_(conn) {}

    // ===== 好友请求 =====

    /// 发起好友请求（A 加 B）。返回 false 如果已存在记录
    bool send_request(int user_id, int friend_id);

    /// 同意好友请求（更新 status=1）
    bool accept_request(int request_id);

    /// 拒绝好友请求（更新 status=2）
    bool reject_request(int request_id);

    // ===== 查询 =====

    /// 获取好友列表（status=1 的双方）
    std::vector<FriendInfo> get_friends(int user_id);

    /// 获取待处理的好友请求（别人发给我的，status=0）
    std::vector<FriendRequestInfo> get_pending_requests(int user_id);

    /// 判断两人是否为好友（status=1，任一方向）
    bool is_friend(int user_a, int user_b);

    /// 查好友关系记录（任一方向）
    std::optional<FriendRecord> find_friendship(int user_a, int user_b);

private:
    MYSQL* conn_;
};

#endif  // CHATROOM_REPOSITORY_FRIEND_REPO_H_
