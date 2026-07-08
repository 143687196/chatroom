/**
 * @file user.h
 * @brief 用户数据模型——纯数据结构，不含业务逻辑
 *
 * 这是四层架构中的"数据模型层"（model）。
 *
 * 什么是 model 层？
 *   在分层架构中，model 是最底层的数据结构定义。
 *   它只包含 struct 和字段，没有任何函数逻辑（除了构造函数和默认值）。
 *   所有层（repository, service, protocol, transport）都依赖 model，
 *   但 model 不依赖任何其他层——这就是"依赖倒置"的核心。
 *
 * 为什么 model 要独立出来？
 *   v1.0 中数据定义散落在各处（ClientInfo 在 chat_server.h，Packet 在 protocol.h）。
 *   当多处需要同一个数据结构时（如 User 既要给 repository 查数据库，
 *   又要给 service 做业务逻辑，还要给 protocol 序列化），
 *   独立 model 层避免了循环依赖和不一致。
 *
 * users 表字段映射：
 *   ┌──────────────┬──────────────┬──────────────────────────┐
 *   │ 数据库字段     │ User 字段     │ 说明                      │
 *   ├──────────────┼──────────────┼──────────────────────────┤
 *   │ id           │ id           │ 自增主键                   │
 *   │ account      │ account      │ 6位数字登录账号             │
 *   │ password     │ password_hash│ SHA256(密码+盐)的 hex      │
 *   │ salt         │ salt         │ 16字符随机 hex             │
 *   │ nickname     │ nickname     │ 用户显示昵称               │
 *   │ status       │ status       │ 0=离线 1=在线              │
 *   │ last_login   │ last_login   │ DATETIME 字符串            │
 *   │ created_at   │ created_at   │ DATETIME 字符串            │
 *   └──────────────┴──────────────┴──────────────────────────┘
 */

#ifndef CHATROOM_MODEL_USER_H_
#define CHATROOM_MODEL_USER_H_

#include <string>
#include <ctime>

struct User {
    int         id         = 0;           ///< 数据库自增主键，0 表示未初始化
    std::string account;                  ///< 6 位数字登录账号（如 "809970"）
    std::string nickname;                 ///< 显示昵称（如 "Alice"）
    std::string password_hash;            ///< SHA256(password + salt)，64 字符 hex
    std::string salt;                     ///< 随机盐值，16 字符 hex
    int         status     = 0;           ///< 在线状态：0=离线(默认), 1=在线
    std::string last_login;               ///< 最后登录时间（MySQL DATETIME → 字符串）
    std::string created_at;               ///< 注册时间
};

#endif  // CHATROOM_MODEL_USER_H_
