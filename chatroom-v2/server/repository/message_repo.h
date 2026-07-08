/**
 * @file message_repo.h
 * @brief 消息数据访问层
 *
 * 消息存储策略——一张表存两种消息：
 *   messages 表同时存储私聊和群聊消息，通过 receiver_id 和 group_id 区分：
 *
 *   ┌────────────┬────────────┬──────────┬──────────────────┐
 *   │ receiver_id│ group_id   │ 含义      │ 示例             │
 *   ├────────────┼────────────┼──────────┼──────────────────┤
 *   │ 非 NULL    │ NULL       │ 私聊消息  │ Alice → Bob      │
 *   │ NULL       │ 非 NULL    │ 群聊消息  │ Alice → 技术群   │
 *   │ NULL       │ NULL       │ 不合法    │ 不应出现         │
 *   └────────────┴────────────┴──────────┴──────────────────┘
 *
 * 为什么不分成两张表（private_messages + group_messages）？
 *   单表设计的好处：
 *     1. 查询简单：只需要一个 fetch_recent_for_user 就能拉取所有相关消息
 *     2. 扩展方便：未来加"频道"等新消息类型，加字段而不是加表
 *     3. 统计容易：COUNT(*) 就知道系统总消息量
 *   单表设计的缺点：
 *     1. 列中有 NULL 值（不够"范式"）
 *     2. 索引选择性可能不够好
 *   对于当前规模，单表的收益大于代价。
 *
 * 历史记录拉取策略：
 *   最近 N 条（默认 50 条），按时间倒序查询后反转为正序。
 *   未来可扩展游标分页（cursor-based pagination）：
 *     SELECT ... WHERE created_at < '上次最后一条时间' ORDER BY created_at DESC LIMIT 50
 *   比 OFFSET 分页性能更好（避免扫描前面所有行）。
 */

#ifndef CHATROOM_REPOSITORY_MESSAGE_REPO_H_
#define CHATROOM_REPOSITORY_MESSAGE_REPO_H_

#include <mysql/mysql.h>
#include <string>
#include <vector>
#include <cstdint>

/// 消息记录（从数据库查询返回，非协议层的 Message）
struct MessageRecord {
    int64_t     id;               ///< 消息 ID（BIGINT 自增）
    int         sender_id;        ///< 发送者 user.id
    std::string sender_nickname;  ///< 发送者昵称（JOIN users 获取，避免前端再查一次）
    int         receiver_id;      ///< 私聊接收者，0 表示不适用（群聊/系统消息）
    int         group_id;         ///< 群聊 ID，0 表示不适用（私聊/系统消息）
    std::string content;          ///< 消息正文
    std::string created_at;       ///< 发送时间（DATETIME 字符串）
};

class MessageRepo {
public:
    explicit MessageRepo(MYSQL* conn) : conn_(conn) {}

    // ==================== 存储 ====================

    /**
     * @brief 存储消息
     *
     * @param sender_id   发送者 ID
     * @param receiver_id 私聊接收者 ID（非私聊传 0）
     * @param group_id    群聊 ID（非群聊传 0）
     * @param content     消息正文
     * @return 包含发送者昵称的完整记录（失败时 id=0）
     */
    MessageRecord save(int sender_id, int receiver_id, int group_id,
                       const std::string& content);

    // ==================== 历史查询 ====================

    /// 拉取两个用户之间的私聊历史（最近 limit 条，按时间正序返回）
    std::vector<MessageRecord> fetch_private_history(int user_a, int user_b, int limit = 50);

    /// 拉取指定群的群聊历史（最近 limit 条，按时间正序返回）
    std::vector<MessageRecord> fetch_group_history(int group_id, int limit = 50);

    /**
     * @brief 拉取用户相关的所有最近消息
     *
     * 用于登录后初始展示：包含该用户的私聊和所在群的消息。
     * 查询条件：sender_id=自己 OR receiver_id=自己 OR 自己所在的群的消息。
     */
    std::vector<MessageRecord> fetch_recent_for_user(int user_id, int limit = 20);

private:
    MessageRecord row_to_record(MYSQL_ROW row);
    MYSQL* conn_;
};

#endif  // CHATROOM_REPOSITORY_MESSAGE_REPO_H_
