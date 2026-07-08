/**
 * @file utils.h
 * @brief 工具函数——项目各层共用的基础功能
 *
 * 提供三个核心功能：
 *   1. SHA256 哈希计算 —— 用于密码安全存储和验证
 *   2. 随机 hex 字符串生成 —— 用于创建密码盐值
 *   3. 6 位数字账号生成 —— 用户注册时分配唯一账号
 *
 * 为什么需要密码哈希？
 *   绝不能在数据库中明文存储密码。即使数据库泄露，攻击者也拿不到原始密码。
 *   SHA256(密码 + 随机盐) 的方案比纯 SHA256(密码) 更安全：
 *     - 纯 SHA256：两个用户密码相同 → 哈希值相同 → 被彩虹表攻击
 *     - SHA256+盐：每个用户有独立随机盐 → 相同密码产生不同哈希 → 抗彩虹表
 *
 * 为什么用 OpenSSL 而不自己实现？
 *   密码学领域有句名言："不要自己发明加密算法"。
 *   OpenSSL 的 SHA256 实现经过全球安全专家审查，比任何自己写的都可靠。
 */

#ifndef CHATROOM_COMMON_UTILS_H_
#define CHATROOM_COMMON_UTILS_H_

#include <string>

/**
 * @brief 计算字符串的 SHA256 哈希值
 *
 * 使用 OpenSSL EVP API（推荐方式，替代已废弃的 SHA256_* 函数族）。
 * EVP (Envelope) 是 OpenSSL 的高级 API，封装了具体算法实现，
 * 切换算法（如 SHA512）只需改一个参数。
 *
 * @param input 要哈希的原始字符串（如 "mypassword" + "a3f2b8c1..."）
 * @return 64 字符的 hex 字符串（SHA256 输出 256 bits = 32 bytes = 64 hex chars）
 *
 * 示例：
 *   sha256("hello") = "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824"
 */
std::string sha256(const std::string& input);

/**
 * @brief 生成密码学安全的随机 hex 字符串
 *
 * 使用 OpenSSL RAND_bytes()，底层读取 /dev/urandom（Linux 内核熵池）。
 * 适用于生成密码盐、会话 token 等安全场景。
 * 如果 OpenSSL 失败，降级使用 std::random_device（安全性较低但不会崩溃）。
 *
 * @param length 需要的 hex 字符长度（如 16 字符 = 8 字节随机数）
 * @return 指定长度的随机 hex 字符串
 *
 * 示例：
 *   random_hex(16) = "a3f2b8c1e9d45607"
 */
std::string random_hex(int length);

/**
 * @brief 生成 6 位数字账号
 *
 * 范围：100000 ~ 999999
 * 由服务端分配，用户不可选择（类似 QQ 号机制）。
 * 虽然范围只有 90 万，但学习项目足够用。
 * 生产环境可以用雪花算法 (Snowflake) 生成全局唯一 ID。
 *
 * 注意：调用方需要自行检查账号是否已存在（UserRepo::account_exists），
 * 如果碰撞则重新生成。
 *
 * @return 6 位数字字符串
 *
 * 示例：
 *   generate_account() = "809970"
 */
std::string generate_account();

#endif  // CHATROOM_COMMON_UTILS_H_
