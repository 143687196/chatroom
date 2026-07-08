/**
 * @file types.h
 * @brief 全局类型定义——整个项目的"词汇表"
 *
 * 这里定义了项目中所有模块共用的枚举和结构体。
 * 放在 common/ 下是因为 transport、protocol、service、repository 四层都需要用到。
 * 集中管理避免各层各自定义导致类型不一致。
 *
 * 设计原则：
 *   - 枚举值明确指定数值，保证协议兼容性（和 v1.0 的 MessageType 对齐）
 *   - Result 结构体统一错误返回格式，替代到处用 std::pair<bool, string>
 *   - UserStatus 枚举替代魔术数字 0/1，代码可读性更好
 */

#ifndef CHATROOM_COMMON_TYPES_H_
#define CHATROOM_COMMON_TYPES_H_

#include <cstdint>
#include <string>

// ==================== 操作结果 ====================

/**
 * @brief 统一的操作结果类型
 *
 * 为什么需要这个？
 *   void 函数无法返回错误信息，bool 返回值只能表示成功/失败但带不了描述。
 *   Result 同时携带 ok（成功/失败）和 message（失败原因或成功时的额外信息）。
 *
 * 用法示例：
 *   Result r = auth_service.login("800001", "password");
 *   if (!r.ok) spdlog::error("登录失败: {}", r.message);
 *
 * message 字段的双重语义：
 *   - 失败时：错误描述（如 "密码错误"）
 *   - 成功时：可选的成功信息（如 "ok:800001:Alice"）
 *   这避免了定义两个不同的返回结构体
 */
struct Result {
    bool ok = false;          ///< 操作是否成功
    std::string message;      ///< 成功/失败的描述信息
};

// ==================== 消息类型枚举 ====================

/**
 * @brief 统一消息类型（服务端内部使用）
 *
 * 枚举值按功能分组，每个组预留 16 个位置，方便扩展。
 * 和 v1.0 的 MessageType 保持兼容（0x01-0x04 不变）。
 *
 * 数值分配：
 *   0x01-0x0F — 系统/心跳（v1.0 兼容）
 *   0x10-0x1F — 认证体系（登录/注册）
 *   0x20-0x2F — 聊天消息（私聊/群聊/历史）
 *   0x30-0x3F — 群组管理
 */
enum class MsgType : uint8_t {
    // ========== 系统 (0x01-0x04, v1.0 兼容) ==========
    SYSTEM_NOTIFY   = 0x02,     ///< 系统通知（加入/离开聊天室等）

    // ========== 心跳 (0x03-0x04, v1.0 兼容) ==========
    PING            = 0x03,     ///< 心跳请求（服务端→客户端："你还活着吗？"）
    PONG            = 0x04,     ///< 心跳响应（客户端→服务端："我还活着！"）

    // ========== 认证体系 (0x10-0x1F) ==========
    LOGIN_REQ       = 0x10,     ///< 登录请求（客户端→服务端）
    LOGIN_RESP      = 0x11,     ///< 登录响应（服务端→客户端）
    REGISTER_REQ    = 0x12,     ///< 注册请求（客户端→服务端）
    REGISTER_RESP   = 0x13,     ///< 注册响应（服务端→客户端）

    // ========== 聊天消息 (0x20-0x2F) ==========
    CHAT_PRIVATE    = 0x20,     ///< 私聊消息（指定 receiver_id）
    CHAT_GROUP      = 0x21,     ///< 群聊消息（指定 group_id）
    HISTORY_REQ     = 0x22,     ///< 拉取历史记录请求
    HISTORY_RESP    = 0x23,     ///< 历史记录响应

    // ========== 群组管理 (0x30-0x3F) ==========
    GROUP_CREATE    = 0x30,     ///< 创建群组
    GROUP_JOIN      = 0x31,     ///< 加入群组
    GROUP_LEAVE     = 0x32,     ///< 离开群组
    GROUP_LIST      = 0x33,     ///< 获取群组列表
    GROUP_MEMBERS   = 0x34,     ///< 获取群成员列表

    // ========== 好友系统 (0x40-0x4F) ==========
    FRIEND_ADD_REQ      = 0x40, ///< 添加好友请求 C→S
    FRIEND_ADD_RESP     = 0x41, ///< 添加好友结果 S→C
    FRIEND_ACCEPT       = 0x42, ///< 同意好友请求 C→S
    FRIEND_REJECT       = 0x43, ///< 拒绝好友请求 C→S
    FRIEND_LIST         = 0x44, ///< 请求好友列表 C→S
    FRIEND_LIST_RESP    = 0x45, ///< 好友列表响应 S→C
    FRIEND_PENDING      = 0x46, ///< 请求待处理申请 C→S
    FRIEND_PENDING_RESP = 0x47, ///< 待处理申请响应 S→C

    // ========== 在线用户 (0x50-0x5F) ==========
    ONLINE_USERS        = 0x50, ///< 请求在线用户列表 C→S
    ONLINE_USERS_RESP   = 0x51, ///< 在线用户列表响应 S→C
};

// ==================== 消息类型 → 名称（日志用） ====================

inline const char* msg_type_name(MsgType type) {
    switch (type) {
        case MsgType::SYSTEM_NOTIFY:    return "SYSTEM_NOTIFY";
        case MsgType::PING:             return "PING";
        case MsgType::PONG:             return "PONG";
        case MsgType::LOGIN_REQ:        return "LOGIN_REQ";
        case MsgType::LOGIN_RESP:       return "LOGIN_RESP";
        case MsgType::REGISTER_REQ:     return "REGISTER_REQ";
        case MsgType::REGISTER_RESP:    return "REGISTER_RESP";
        case MsgType::CHAT_PRIVATE:     return "CHAT_PRIVATE";
        case MsgType::CHAT_GROUP:       return "CHAT_GROUP";
        case MsgType::HISTORY_REQ:      return "HISTORY_REQ";
        case MsgType::HISTORY_RESP:     return "HISTORY_RESP";
        case MsgType::GROUP_CREATE:     return "GROUP_CREATE";
        case MsgType::GROUP_JOIN:       return "GROUP_JOIN";
        case MsgType::GROUP_LEAVE:      return "GROUP_LEAVE";
        case MsgType::GROUP_LIST:       return "GROUP_LIST";
        case MsgType::GROUP_MEMBERS:    return "GROUP_MEMBERS";
        case MsgType::FRIEND_ADD_REQ:   return "FRIEND_ADD_REQ";
        case MsgType::FRIEND_ADD_RESP:  return "FRIEND_ADD_RESP";
        case MsgType::FRIEND_ACCEPT:    return "FRIEND_ACCEPT";
        case MsgType::FRIEND_REJECT:    return "FRIEND_REJECT";
        case MsgType::FRIEND_LIST:      return "FRIEND_LIST";
        case MsgType::FRIEND_LIST_RESP: return "FRIEND_LIST_RESP";
        case MsgType::FRIEND_PENDING:   return "FRIEND_PENDING";
        case MsgType::FRIEND_PENDING_RESP: return "FRIEND_PENDING_RESP";
        case MsgType::ONLINE_USERS:     return "ONLINE_USERS";
        case MsgType::ONLINE_USERS_RESP: return "ONLINE_USERS_RESP";
        default: return "UNKNOWN";
    }
}

// ==================== 用户状态 ====================

/**
 * @brief 用户在线状态
 *
 * 存在数据库中 users.status 字段。
 * 用枚举而不是 0/1 魔术数字，避免：
 *   if (user.status == 1)  // 1 是什么意思？在线还是离线？
 *   if (user.status == UserStatus::ONLINE)  // 一目了然
 */
enum class UserStatus : uint8_t {
    OFFLINE = 0,   ///< 离线
    ONLINE  = 1,   ///< 在线
};

#endif  // CHATROOM_COMMON_TYPES_H_
