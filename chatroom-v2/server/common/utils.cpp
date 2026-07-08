/**
 * @file utils.cpp
 * @brief 工具函数实现
 *
 * ==================== SHA256 密码哈希 ====================
 *
 * 密码存储流程（注册时）：
 *   ┌─────────┐     ┌────────────┐     ┌──────────────────┐
 *   │ 用户输入  │ ──→ │ 服务端生成  │ ──→ │ SHA256(pw+salt) │ ──→ 写入 DB
 *   │ "mypass" │     │ salt(16hex)│     │ = 64位 hex 字符串 │    (hash + salt)
 *   └─────────┘     └────────────┘     └──────────────────┘
 *
 * 密码验证流程（登录时）：
 *   ┌─────────┐     ┌────────────┐     ┌──────────────────┐     ┌──────┐
 *   │ 用户输入  │ ──→ │ 查 DB 得   │ ──→ │ SHA256(输入+salt)│ ──→ │ 对比 │
 *   │ "mypass" │     │ hash + salt│     │ = 新的 hash      │     │ 是否 │
 *   └─────────┘     └────────────┘     └──────────────────┘     └──────┘
 *
 * OpenSSL EVP API 说明：
 *   EVP 是 "Envelope" 的缩写，是 OpenSSL 的高级加密 API。
 *   它封装了底层算法实现，切换算法只需改参数（SHA256→SHA512 就是改一个常量）。
 *
 *   EVP_MD_CTX_new()     — 创建消息摘要上下文
 *   EVP_DigestInit_ex()  — 初始化：指定算法（EVP_sha256()）
 *   EVP_DigestUpdate()   — 喂数据：可多次调用处理大数据
 *   EVP_DigestFinal_ex() — 获取结果：输出 32 字节哈希值
 *   EVP_MD_CTX_free()    — 释放上下文（RAII 风格，防止内存泄漏）
 *
 * ==================== 随机数生成 ====================
 *
 * RAND_bytes() vs std::random_device：
 *   RAND_bytes() 是 OpenSSL 的密码学安全 PRNG（伪随机数生成器），
 *   底层从 Linux 内核熵池 (/dev/urandom) 获取种子，适合生成密码盐和密钥。
 *   std::random_device 是 C++ 标准库的随机设备，实现因编译器而异，
 *   MinGW 曾经有确定性输出的 bug（虽然早已修复，但安全场景还是 OpenSSL 更可靠）。
 *
 * 降级策略：
 *   如果 RAND_bytes() 失败（极端罕见，表示熵池枯竭或 OpenSSL 状态异常），
 *   降级使用 std::random_device + mt19937，保证程序不会崩溃。
 *   这种情况只在理论中存在，但防御性编程的原则是"有备无患"。
 */

#include "common/utils.h"
#include <openssl/evp.h>       // EVP_MD_CTX, EVP_DigestInit, EVP_DigestUpdate, EVP_DigestFinal
#include <openssl/rand.h>      // RAND_bytes
#include <sstream>             // std::ostringstream（用于 hex 格式输出）
#include <iomanip>             // std::setw, std::setfill（格式化 hex）
#include <random>              // std::random_device, std::mt19937（降级方案）
#include <vector>              // std::vector（随机字节缓冲）
#include <spdlog/spdlog.h>

// ==================== SHA256 ====================

std::string sha256(const std::string& input) {
    // 第 1 步：创建消息摘要上下文
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) {
        spdlog::error("EVP_MD_CTX_new 失败");   // 内存不足等极端情况
        return "";
    }

    // 第 2 步：初始化 SHA256 算法
    // EVP_sha256() 返回 SHA256 算法的参数结构体指针
    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);

    // 第 3 步：喂入要哈希的数据
    // 可以多次调用处理流式数据（如大文件分块哈希）
    EVP_DigestUpdate(ctx, input.data(), input.size());

    // 第 4 步：获取哈希结果
    // EVP_MAX_MD_SIZE = 64，对于 SHA256 实际只用 32 字节
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int hash_len = 0;
    EVP_DigestFinal_ex(ctx, hash, &hash_len);     // hash_len 输出实际长度（SHA256 = 32）
    EVP_MD_CTX_free(ctx);                         // RAII：手动释放（C API 没有智能指针）

    // 第 5 步：转为 hex 字符串
    // 32 字节 → 64 个 hex 字符（每字节 = 2 hex 字符）
    std::ostringstream oss;
    for (unsigned int i = 0; i < hash_len; ++i) {
        // std::hex — 十六进制输出
        // std::setw(2) — 至少 2 字符宽度
        // std::setfill('0') — 不足 2 字符左侧补 0（如 0x0A → "0a" 而非 "a"）
        oss << std::hex << std::setw(2) << std::setfill('0')
            << static_cast<int>(hash[i]);
    }
    return oss.str();
}

// ==================== 随机 hex 字符串 ====================

std::string random_hex(int length) {
    // length 个 hex 字符需要 ceil(length/2) 字节随机数
    std::vector<unsigned char> buf(length / 2 + 1);

    // 首选：OpenSSL RAND_bytes（密码学安全）
    if (RAND_bytes(buf.data(), static_cast<int>(buf.size())) != 1) {
        spdlog::warn("RAND_bytes 失败，降级使用 std::random_device");

        // 降级方案：C++ 标准库随机
        // std::random_device 在 Linux 上通常也是 /dev/urandom
        std::random_device rd;
        std::mt19937 gen(rd());    // 梅森旋转算法：速度快、周期长（2^19937-1）
        std::uniform_int_distribution<> dis(0, 255);   // 均匀分布 [0, 255]
        for (auto& b : buf) b = static_cast<unsigned char>(dis(gen));
    }

    // 转为 hex 字符串，取前 length 个字符
    std::ostringstream oss;
    for (size_t i = 0; i < buf.size() && static_cast<int>(oss.str().length()) < length; ++i) {
        oss << std::hex << std::setw(2) << std::setfill('0')
            << static_cast<int>(buf[i]);
    }
    return oss.str().substr(0, length);
}

// ==================== 账号生成 ====================

std::string generate_account() {
    // 6 位数字范围：100000 ~ 999999
    // 用 mt19937 + uniform_int_distribution 而不是 rand()：
    //   1. rand() 的随机性很差（线性同余，低位周期短）
    //   2. rand() % 900000 + 100000 有取模偏差（前面的数字概率略高）
    //   uniform_int_distribution 保证均匀分布，每个数字概率相等
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(100000, 999999);
    return std::to_string(dis(gen));
}
