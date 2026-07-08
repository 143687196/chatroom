/**
 * @file protocol.h
 * @brief 阶段3：自定义通信协议编解码
 *
 * 协议设计目标：
 *   1. 解决 TCP 粘包/拆包（长度前缀法）
 *   2. 支持多种消息类型（聊天、系统、心跳）
 *   3. 携带发送者昵称
 *
 * 完整帧格式：
 *   ┌──────────────────┬─────────────────────────────────────────┐
 *   │ 4字节 (uint32_t)  │             N 字节 (消息体)              │
 *   │ 包体长度 (网络序)  │                                         │
 *   └──────────────────┴─────────────────────────────────────────┘
 *
 * 消息体格式：
 *   ┌──────────┬──────────────┬──────────────────────────┐
 *   │ 1字节类型 │ 1字节昵称长度  │ 昵称(变长) + 消息内容     │
 *   │ uint8_t  │ uint8_t      │                          │
 *   └──────────┴──────────────┴──────────────────────────┘
 *
 * 消息类型枚举：
 *   0x01 MSG_NORMAL — 普通聊天消息，需要广播给其他客户端
 *   0x02 MSG_SYSTEM — 系统消息（加入/离开通知）
 *   0x03 MSG_PING   — 心跳请求（阶段4启用）
 *   0x04 MSG_PONG   — 心跳响应（阶段4启用）
 *
 * 为什么 TCP 会粘包/拆包？
 *   TCP 是字节流协议，只保证字节按序到达，不保证消息边界：
 *   - 发送端：连续 send("ABC") + send("DEF") → 接收端可能一次 recv 收到 "ABCDEF"（粘包）
 *   - 发送端：send("ABCDEFGH") → 接收端可能分两次 recv 收到 "ABCD" + "EFGH"（拆包）
 *   - 根本原因：TCP 有发送缓冲区和接收缓冲区，数据积累和分段不由应用层控制
 *
 * 解决方案（长度前缀法）：
 *   发送端：先发 4 字节长度 → 再发消息体
 *   接收端：先循环读满 4 字节 → 解析长度 N → 循环读满 N 字节 → 完整消息
 *   核心函数：recv_all() — 循环 recv 直到读够指定字节数
 */

#ifndef CHATROOM_PROTOCOL_H_
#define CHATROOM_PROTOCOL_H_

#include "common.h"
#include <string>
#include <vector>

/// 消息类型枚举
enum class MessageType : uint8_t {
    MSG_NORMAL = 0x01,  ///< 普通聊天消息
    MSG_SYSTEM = 0x02,  ///< 系统消息（加入/离开通知）
    MSG_PING   = 0x03,  ///< 心跳请求
    MSG_PONG   = 0x04,  ///< 心跳响应
};

/// 协议数据包（解析后的结构体）
struct Packet {
    MessageType type;      ///< 消息类型
    std::string nickname;  ///< 发送者昵称
    std::string content;   ///< 消息正文

    Packet() : type(MessageType::MSG_NORMAL) {}
    Packet(MessageType t, const std::string& nick, const std::string& msg)
        : type(t), nickname(nick), content(msg) {}
};

/// 协议头固定长度（4 字节，uint32_t 网络序）
constexpr int HEADER_LEN = 4;

class Protocol {
public:
    /**
     * @brief 编码：将 Packet 转为网络传输格式
     *
     * 编码流程：
     *   1. 构造消息体：[1字节类型][1字节昵称长度][昵称][内容]
     *   2. 计算消息体总长度 N
     *   3. 用 htonl() 将 N 转为网络字节序（大端）
     *   4. 返回 [4字节包头] + [N字节消息体]
     *
     * @param packet 待编码的数据包
     * @return 编码后的完整帧（可直接 send）
     */
    static std::string encode(const Packet& packet);

    /**
     * @brief 解码：从完整帧中解析出 Packet
     *
     * 调用此函数前，应先用 recv_all 读取完整帧（包头+包体）。
     * 传入的 data 必须是一个完整帧的数据。
     *
     * @param data 完整帧数据（4字节包头 + N字节包体）
     * @return 解析后的 Packet，失败时返回空 Packet
     */
    static Packet decode(const std::string& data);
};

/**
 * @brief 确保从 socket 读取指定字节数（解决 TCP 拆包）
 *
 * 这是整个协议层的核心函数。
 *
 * 原理：
 *   recv(fd, buf, 1024, 0) 不一定一次读满 1024 字节，
 *   可能返回小于 1024 的值（内核接收缓冲区当时只有这么多数据）。
 *   所以在循环中累加读取，直到读够 len 字节为止。
 *
 * 流程图：
 *   total = 0
 *   while (total < len) {
 *       n = recv(fd, buf + total, len - total, 0)
 *       if (n > 0) total += n
 *       else if (n == 0) return false   // 对端关闭
 *       else if (errno == EINTR) continue  // 信号中断，重试
 *       else return false               // 真正的错误
 *   }
 *   return true
 *
 * @param fd     socket 文件描述符
 * @param buffer 接收缓冲区（需预分配 len 字节）
 * @param len    需要读取的总字节数
 * @return true 读取成功, false 连接断开或出错
 */
bool recv_all(int fd, char* buffer, int len);

/**
 * @brief 确保向 socket 发送指定字节数（解决 TCP 部分发送）
 *
 * send() 也不保证一次发完所有数据（发送缓冲区满时会只发送部分）。
 * 和 recv_all 同理，循环累加发送直到全部发完。
 *
 * @param fd   socket 文件描述符
 * @param data 要发送的数据指针
 * @param len  数据长度
 * @return true 发送成功, false 出错
 */
bool send_all(int fd, const char* data, int len);

#endif  // CHATROOM_PROTOCOL_H_
