/**
 * @file auth_service.h
 * @brief 认证服务——处理用户登录和注册
 *
 * 位置：四层架构中的 service 层（业务逻辑层）
 *
 * 职责：
 *   - 接收来自 protocol 层的认证请求
 *   - 调用 repository 层完成数据库操作
 *   - 执行密码验证逻辑（SHA256 哈希比对）
 *   - 返回结构化的认证结果
 *
 * 为什么需要 service 层而不是直接在 protocol 层写这些逻辑？
 *   如果 protocol 层直接调 repository：
 *     BinaryCodec::decode 之后 → 查数据库 → 验证密码 → 构造响应
 *     代码混在一起，换了协议（如加 WebSocket）就要重写所有业务逻辑。
 *   service 层抽离出来后：
 *     BinaryCodec → AuthService::login() → 业务逻辑
 *     JsonCodec   → AuthService::login() → 同一套业务逻辑
 *     双协议共享同一套业务代码，新增协议只需要写编解码。
 *
 * 密码验证流程：
 *   登录：用户输入账号+密码 → 查库得 hash+salt → SHA256(输入密码+salt) == hash ?
 *   注册：用户输入密码+昵称 → 生成随机盐 → SHA256(密码+盐) → 写入数据库
 */

#ifndef CHATROOM_SERVICE_AUTH_SERVICE_H_
#define CHATROOM_SERVICE_AUTH_SERVICE_H_

#include "repository/user_repo.h"
#include "common/types.h"
#include <memory>
#include <string>

/// 认证结果（比 Result 更具体，携带用户信息）
struct AuthResult {
    bool ok = false;
    std::string message;     ///< 成功: "ok:账号:昵称"  失败: 错误原因
    int    user_id  = 0;
    std::string account;
    std::string nickname;
};

class AuthService {
public:
    /**
     * @brief 构造函数
     * @param user_repo 用户数据访问对象（shared_ptr 共享所有权）
     *
     * 用 shared_ptr 而不是原始指针：
     *   service 层和 main 函数共享 repository 的所有权。
     *   谁最后用完谁释放——通常 main 持有，service 借用的模式用
     *   raw pointer 就够了，但 shared_ptr 表达"共享"语义更安全。
     */
    explicit AuthService(std::shared_ptr<UserRepo> user_repo)
        : user_repo_(user_repo) {}

    /**
     * @brief 用户登录
     *
     * 流程：
     *   1. 根据账号查数据库
     *   2. 如果用户不存在 → 返回失败
     *   3. SHA256(用户输入的密码 + 数据库中的盐)
     *   4. 比对哈希值
     *   5. 更新登录时间和在线状态
     *   6. 返回成功 + 用户信息
     *
     * @param account  登录账号（6位数字）
     * @param password 明文密码（传输层已从网络字节流中解析）
     * @return 认证结果
     */
    AuthResult login(const std::string& account, const std::string& password);

    /**
     * @brief 用户注册
     *
     * 流程：
     *   1. 生成不重复的 6 位账号
     *   2. 生成 16 字符随机盐
     *   3. SHA256(密码 + 盐)
     *   4. 写入数据库
     *   5. 返回分配的账号
     *
     * @param password 明文密码
     * @param nickname 用户昵称
     * @return 认证结果（含分配的账号）
     */
    AuthResult register_user(const std::string& password, const std::string& nickname);

private:
    std::shared_ptr<UserRepo> user_repo_;
};

#endif  // CHATROOM_SERVICE_AUTH_SERVICE_H_
