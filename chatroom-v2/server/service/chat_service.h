/**
 * @file chat_service.h
 * @brief 聊天服务——处理私聊和群聊消息
 *
 * 职责：
 *   - 私聊消息：校验接收者存在 → 存储消息 → 返回记录
 *   - 群聊消息：校验发送者属于该群 → 存储消息 → 返回记录
 *   - 历史记录：调用 repository 查询并返回
 *
 * 消息推送（Phase 4 实现）：
 *   当前阶段只做"存储"——消息写入数据库就算完成。
 *   在线推送需要 transport 层支持（根据 user_id 找到对应的 session），
 *   Phase 4 中 chat_service 会持有一个 session 管理器的引用，
 *   存储完成后查找接收者的 session 并实时推送。
 */

#ifndef CHATROOM_SERVICE_CHAT_SERVICE_H_
#define CHATROOM_SERVICE_CHAT_SERVICE_H_

#include "repository/message_repo.h"
#include "repository/user_repo.h"
#include "repository/group_repo.h"
#include "repository/friend_repo.h"
#include "common/types.h"
#include <memory>
#include <vector>

/// 聊天操作结果
struct ChatResult {
    bool ok = false;
    std::string message;      ///< 失败时的错误描述
    MessageRecord record;     ///< 成功时包含刚存储的消息记录
};

/// 历史记录结果
struct HistoryResult {
    bool ok = false;
    std::vector<MessageRecord> messages;
};

class ChatService {
public:
    ChatService(std::shared_ptr<MessageRepo> msg_repo,
                std::shared_ptr<UserRepo>    user_repo,
                std::shared_ptr<GroupRepo>   group_repo,
                std::shared_ptr<FriendRepo>  friend_repo)
        : msg_repo_(msg_repo), user_repo_(user_repo), group_repo_(group_repo),
          friend_repo_(friend_repo) {}

    /**
     * @brief 发送私聊消息
     *
     * 校验：
     *   1. 接收者必须存在
     *   2. 不能给自己发私聊（虽然数据库不阻止，但业务上无意义）
     *
     * @param sender_id   发送者 ID
     * @param receiver_id 接收者 ID
     * @param content     消息内容
     */
    ChatResult send_private(int sender_id, int receiver_id, const std::string& content);

    /**
     * @brief 发送群聊消息
     *
     * 校验：
     *   1. 发送者必须是该群成员
     *   2. 群必须存在
     *
     * @param sender_id 发送者 ID
     * @param group_id  目标群 ID
     * @param content   消息内容
     */
    ChatResult send_group(int sender_id, int group_id, const std::string& content);

    /// 拉取私聊历史（A 和 B 之间的最近 N 条消息）
    HistoryResult fetch_private_history(int user_a, int user_b, int limit = 50);

    /// 拉取群聊历史（指定群的最近 N 条消息）
    HistoryResult fetch_group_history(int group_id, int limit = 50);

    /// 拉取用户相关所有最近消息
    HistoryResult fetch_recent_for_user(int user_id, int limit = 20);

private:
    std::shared_ptr<MessageRepo> msg_repo_;
    std::shared_ptr<UserRepo>    user_repo_;
    std::shared_ptr<GroupRepo>   group_repo_;
    std::shared_ptr<FriendRepo>  friend_repo_;
};

#endif  // CHATROOM_SERVICE_CHAT_SERVICE_H_
