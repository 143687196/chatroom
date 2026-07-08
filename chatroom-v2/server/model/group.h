/**
 * @file group.h
 * @brief 群组数据模型
 *
 * 群组和成员的关系：
 *   - groups 表存储群组基本信息
 *   - group_members 表存储成员关系（多对多：一个群有多个成员，一个用户属于多个群）
 *   - GroupMember 是关联表的只读视图（JOIN users 获取昵称）
 *
 * 为什么不把 members 直接放 Group 里？
 *   这是数据库设计中的"范式化"原则：
 *     如果一个字段不是 Group 本身的属性（名字、群主），
 *     而是 Group 和其他实体的关系（成员），就应该独立成表。
 *   否则一个群 200 人，Group 对象就会膨胀得不可控。
 */

#ifndef CHATROOM_MODEL_GROUP_H_
#define CHATROOM_MODEL_GROUP_H_

#include <string>
#include <vector>

struct Group {
    int         id         = 0;           ///< 群组 ID（数据库自增）
    std::string name;                      ///< 群名称（如 "技术交流群"）
    int         owner_id   = 0;           ///< 群主 user.id
    std::string created_at;               ///< 创建时间
};

/// 群成员信息（用于展示成员列表）
struct GroupMember {
    int    user_id;                        ///< 成员 user.id
    std::string nickname;                  ///< 成员昵称（JOIN users 获取）
    std::string joined_at;                 ///< 加入时间
};

#endif  // CHATROOM_MODEL_GROUP_H_
