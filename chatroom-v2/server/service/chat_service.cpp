/**
 * @file chat_service.cpp
 * @brief 聊天服务实现
 *
 * 消息发送的"校验-存储-推送"三段式：
 *   1. 校验（validate）：检查业务规则（接收者存在、群成员身份）
 *   2. 存储（persist）：调用 MessageRepo.save() 写入数据库
 *   3. 推送（push）：找到接收者的在线 session 并实时发送（Phase 4）
 *
 * 为什么不把校验放在 repository 层？
 *   repository 层的职责是"数据访问"——它只关心怎么存、怎么查。
 *   业务规则（"不能给自己发私聊"、"必须在群里才能发消息"）
 *   属于 service 层——换了数据库实现（如从 MySQL 换 MongoDB），
 *   这些规则不变。
 */

#include "service/chat_service.h"
#include <spdlog/spdlog.h>

// ==================== 私聊 ====================

ChatResult ChatService::send_private(int sender_id, int receiver_id,
                                      const std::string& content) {
    ChatResult result;

    // 校验 1：不能自己给自己发
    if (sender_id == receiver_id) {
        result.ok      = false;
        result.message = "不能给自己发私聊消息";
        return result;
    }

    // 校验 2：接收者必须存在
    auto receiver = user_repo_->find_by_id(receiver_id);
    if (!receiver) {
        result.ok      = false;
        result.message = "接收者不存在";
        return result;
    }

    // 校验 3：必须是好友（v2.1 新增——私聊仅限好友之间）
    if (!friend_repo_->is_friend(sender_id, receiver_id)) {
        result.ok      = false;
        result.message = "你们还不是好友，无法发送私聊消息。请先添加好友";
        return result;
    }

    // 存储消息：receiver_id 非 0 表示私聊，group_id=0 表示非群聊
    MessageRecord record = msg_repo_->save(sender_id, receiver_id, 0, content);
    if (record.id <= 0) {
        result.ok      = false;
        result.message = "消息存储失败";
        return result;
    }

    result.ok      = true;
    result.record  = record;
    spdlog::info("私聊消息: {} → {} : {}", sender_id, receiver_id, content);
    return result;
}

// ==================== 群聊 ====================

ChatResult ChatService::send_group(int sender_id, int group_id,
                                    const std::string& content) {
    ChatResult result;

    // 校验：发送者必须是该群成员
    if (!group_repo_->is_member(group_id, sender_id)) {
        result.ok      = false;
        result.message = "你不是该群成员，无法发送消息";
        return result;
    }

    // 存储消息：receiver_id=0 表示非私聊，group_id 非 0 表示群聊
    MessageRecord record = msg_repo_->save(sender_id, 0, group_id, content);
    if (record.id <= 0) {
        result.ok      = false;
        result.message = "消息存储失败";
        return result;
    }

    result.ok      = true;
    result.record  = record;
    spdlog::info("群聊消息: user={} → group={} : {}", sender_id, group_id, content);
    return result;
}

// ==================== 历史记录 ====================

HistoryResult ChatService::fetch_private_history(int user_a, int user_b, int limit) {
    HistoryResult result;
    result.messages = msg_repo_->fetch_private_history(user_a, user_b, limit);
    result.ok       = true;
    return result;
}

HistoryResult ChatService::fetch_group_history(int group_id, int limit) {
    HistoryResult result;
    result.messages = msg_repo_->fetch_group_history(group_id, limit);
    result.ok       = true;
    return result;
}

HistoryResult ChatService::fetch_recent_for_user(int user_id, int limit) {
    HistoryResult result;
    result.messages = msg_repo_->fetch_recent_for_user(user_id, limit);
    result.ok       = true;
    return result;
}
