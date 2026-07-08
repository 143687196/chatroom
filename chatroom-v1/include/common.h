/**
 * @file common.h
 * @brief 聊天室项目公共定义
 *
 * 包含：日志宏、错误处理宏、默认端口、缓冲区大小
 * 所有源文件都应该包含此头文件
 *
 * 知识点：
 *   - constexpr：C++11 编译期常量，替代传统 #define 宏，类型安全
 *   - do { ... } while(0)：宏定义的安全包裹技巧，确保在任何控制流中都能正确使用
 *     （例如 if (cond) LOG_INFO(msg); else ... 如果不包裹会导致 else 匹配错误）
 *   - errno：Linux 系统全局错误码，系统调用失败时被设置
 *   - strerror(errno)：将错误码转为可读的错误描述字符串
 *   - __FILE__ / __LINE__：预处理器宏，编译期自动展开为当前文件名和行号
 */

#ifndef CHATROOM_COMMON_H_
#define CHATROOM_COMMON_H_

#include <iostream>
#include <string>
#include <cstring>
#include <cstdint>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <cerrno>

// ==================== 常量定义 ====================

/// 服务端默认监听端口
constexpr int SERVER_PORT = 8888;

/// 接收缓冲区大小（字节）
constexpr int BUFFER_SIZE = 4096;

/// 最大同时在线客户端数
constexpr int MAX_CLIENTS = 100;

/// 昵称最大长度（UTF-8 字节数）
constexpr int MAX_NICKNAME_LEN = 32;

// ==================== 日志宏 ====================

/**
 * 日志级别说明：
 *   INFO  - 一般信息（连接、断开、发送成功等正常运行日志）
 *   ERROR - 错误信息（系统调用失败，附带 errno 和 strerror）
 *   DEBUG - 调试信息（收发内容，仅在开发阶段使用）
 *
 * 宏使用 ##__VA_ARGS__ 支持可变参数（如 LOG_INFO("端口: " << port)）
 * std::endl 自动刷新缓冲区，确保日志立即输出（对调试很重要）
 */

/// 普通信息日志，格式：[INFO] 文件名:行号 - 消息
#define LOG_INFO(msg) \
    std::cout << "[INFO] " << __FILE__ << ":" << __LINE__ << " - " << msg << std::endl

/// 错误日志，自动附带 errno 描述
#define LOG_ERROR(msg) \
    std::cerr << "[ERROR] " << __FILE__ << ":" << __LINE__ << " - " \
              << msg << " | errno=" << errno << " (" << strerror(errno) << ")" << std::endl

/// 调试日志（仅在 DEBUG 宏定义时启用）
#ifdef DEBUG
#define LOG_DEBUG(msg) \
    std::cout << "[DEBUG] " << __FILE__ << ":" << __LINE__ << " - " << msg << std::endl
#else
#define LOG_DEBUG(msg)  // 发布版本不输出调试日志
#endif

// ==================== 错误处理宏 ====================

/**
 * 系统调用失败时打印错误并退出程序
 *
 * 用法示例：
 *   SYSCALL_EXIT(socket(AF_INET, SOCK_STREAM, 0), "创建socket失败");
 *
 * 如果 socket() 返回 < 0，宏会：
 *   1. 打印 "创建socket失败" + errno 描述
 *   2. 调用 exit(EXIT_FAILURE) 终止程序
 */
#define SYSCALL_EXIT(call, msg) \
    do { \
        if ((call) < 0) { \
            LOG_ERROR(msg); \
            exit(EXIT_FAILURE); \
        } \
    } while(0)

#endif  // CHATROOM_COMMON_H_
