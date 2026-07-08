/**
 * @file auth_service.cpp
 * @brief 认证服务实现
 *
 * 密码安全的核心——加盐哈希：
 *
 *   为什么需要盐？
 *     如果没有盐：SHA256("123456") = "8d969eef..."
 *     攻击者可以预先计算常见密码的哈希值（彩虹表），
 *     数据库泄露后直接查表反推原始密码。
 *
 *     有了盐：SHA256("123456" + "a3f2b8c1...") = 完全不同的哈希
 *     即使两个用户密码相同，因为盐不同，哈希也不同。
 *     攻击者需要为每个盐单独建表——成本变得不可接受。
 *
 *   为什么用 OpenSSL EVP 而不是 std::hash？
 *     std::hash 不是密码学哈希！它的设计目标是速度快、碰撞少，
 *     不保证抗碰撞和单向性（不能被逆向）。
 *     OpenSSL SHA256 是真正的密码学哈希函数。
 */

#include "service/auth_service.h"
#include "common/utils.h"    // sha256, random_hex, generate_account
#include <spdlog/spdlog.h>

// ==================== 登录 ====================

AuthResult AuthService::login(const std::string& account, const std::string& password) {
    AuthResult result;

    // 第 1 步：查数据库
    auto user_opt = user_repo_->find_by_account(account);
    if (!user_opt) {
        result.ok      = false;
        result.message = "fail:账号不存在";
        spdlog::info("登录失败: 账号 {} 不存在", account);
        return result;
    }

    const User& user = *user_opt;

    // 第 2 步：SHA256(用户输入的密码 + 数据库中存储的盐)
    std::string computed_hash = sha256(password + user.salt);

    // 第 3 步：比对哈希值
    if (computed_hash != user.password_hash) {
        result.ok      = false;
        result.message = "fail:密码错误";
        spdlog::info("登录失败: 账号 {} 密码错误", account);
        return result;
    }

    // 第 4 步：登录成功——更新数据库状态
    user_repo_->update_last_login(user.id);
    user_repo_->update_status(user.id, 1);  // 1 = 在线

    result.ok       = true;
    result.user_id  = user.id;
    result.account  = user.account;
    result.nickname = user.nickname;
    result.message  = "ok:" + std::to_string(user.id) + ":" + user.account + ":" + user.nickname;

    spdlog::info("登录成功: 账号={} 昵称={} id={}", user.account, user.nickname, user.id);
    return result;
}

// ==================== 注册 ====================

AuthResult AuthService::register_user(const std::string& password,
                                       const std::string& nickname) {
    AuthResult result;

    // 第 1 步：生成不重复的 6 位账号
    // 循环直到生成一个不存在的账号（碰撞概率极低，通常一次就过）
    std::string account;
    int max_retries = 10;
    do {
        account = generate_account();
        max_retries--;
    } while (user_repo_->account_exists(account) && max_retries > 0);

    if (max_retries <= 0) {
        result.ok      = false;
        result.message = "fail:账号生成失败：所有候选账号已被占用（极端罕见）";
        spdlog::error("账号生成重试次数耗尽");
        return result;
    }

    // 第 2 步：生成随机盐（16 字符 hex = 8 字节随机数）
    std::string salt = random_hex(16);

    // 第 3 步：SHA256(密码 + 盐)
    std::string hash = sha256(password + salt);

    // 第 4 步：写入数据库
    User user = user_repo_->create(hash, salt, account, nickname);

    if (user.id <= 0) {
        result.ok      = false;
        result.message = "fail:注册失败：数据库写入错误";
        return result;
    }

    result.ok       = true;
    result.user_id  = user.id;
    result.account  = user.account;
    result.nickname = user.nickname;
    result.message  = "ok:" + user.account;

    spdlog::info("注册成功: 账号={} 昵称={} id={}", user.account, user.nickname, user.id);
    return result;
}
