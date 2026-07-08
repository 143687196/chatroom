/**
 * @file protocol.cpp
 * @brief 阶段3 协议编解码实现
 *
 * 核心知识点：
 *
 * 1. 网络字节序（Network Byte Order = Big Endian）：
 *    - 不同 CPU 架构有不同的字节序（x86/x86_64 是小端，网络传输统一用大端）
 *    - 小端（Little Endian）：低位字节存低地址（0x12345678 → 内存: 78 56 34 12）
 *    - 大端（Big Endian）   ：高位字节存低地址（0x12345678 → 内存: 12 34 56 78）
 *    - htonl(uint32_t) → ntohl(uint32_t)：两函数互为逆操作，在 x86 上会反转字节序
 *    - htonl("Host TO Network Long")：主机字节序 → 网络字节序
 *    - ntohl("Network TO Host Long")：网络字节序 → 主机字节序
 *    - 有趣的是：htonl 和 ntohl 在 x86 上实现完全相同（都是字节反转）
 *
 * 2. recv_all 为什么能解决粘包/拆包：
 *    - 拆包：recv 返回小于请求的长度 → 循环继续读，直到读够
 *    - 粘包：先读 4 字节知道长度 N，再精确读 N 字节，多余的数据留到下次处理
 *    - 这叫做"长度前缀定界"，是 TCP 应用层协议最常用的做法
 *
 * 3. EINTR（信号中断）的处理：
 *    - 在阻塞的系统调用（recv/send）中，进程收到信号会导致系统调用返回 -1
 *    - 此时 errno = EINTR，这不是真正的错误，应该重试
 *    - 不处理 EINTR 会导致偶发的"假错误"（特别是用 gdb 调试时）
 */

#include "protocol.h"

// ==================== 编码（发送端） ====================

std::string Protocol::encode(const Packet& packet) {
    // --- 第1步：构造消息体 ---

    std::string body;

    // 写入 1 字节消息类型
    body.push_back(static_cast<char>(packet.type));

    // 写入 1 字节昵称长度（uint8_t，最大 255）
    uint8_t nick_len = static_cast<uint8_t>(packet.nickname.length());
    if (nick_len > MAX_NICKNAME_LEN) {
        nick_len = MAX_NICKNAME_LEN;  // 截断过长昵称
    }
    body.push_back(static_cast<char>(nick_len));

    // 写入变长昵称
    body.append(packet.nickname.substr(0, nick_len));

    // 写入变长消息内容
    body.append(packet.content);

    // --- 第2步：构造 4 字节包头 ---

    // 计算消息体长度并转为网络字节序
    uint32_t body_len = static_cast<uint32_t>(body.length());
    uint32_t net_len  = htonl(body_len);

    // 完整帧 = 4字节包头 + 消息体
    std::string frame;
    frame.resize(HEADER_LEN);
    memcpy(&frame[0], &net_len, HEADER_LEN);  // 写入 4 字节长度
    frame.append(body);                        // 追加消息体

    return frame;
}

// ==================== 解码（接收端） ====================

Packet Protocol::decode(const std::string& data) {
    Packet packet;

    // 校验：至少需要 4 字节包头
    if (data.length() < HEADER_LEN) {
        LOG_ERROR("协议解码失败: 数据长度(" << data.length()
                  << ")不足包头(" << HEADER_LEN << "字节)");
        return packet;
    }

    // --- 解析包头：4 字节 → uint32_t 长度 ---

    uint32_t net_len;
    memcpy(&net_len, data.data(), HEADER_LEN);
    uint32_t body_len = ntohl(net_len);  // 网络序 → 主机序

    // 校验：包体长度应在合理范围内
    if (body_len > BUFFER_SIZE * 10) {
        LOG_ERROR("协议解码失败: 包体长度异常(" << body_len << ")，可能是非法数据");
        return packet;
    }

    // 校验：数据总长是否包含完整的包体
    if (data.length() < HEADER_LEN + body_len) {
        LOG_ERROR("协议解码失败: 数据长度不足，预期" << (HEADER_LEN + body_len)
                  << "字节，实际" << data.length() << "字节");
        return packet;
    }

    // --- 解析消息体 ---

    const char* body = data.data() + HEADER_LEN;  // 跳过包头，指向消息体
    size_t offset = 0;

    // 读取 1 字节消息类型
    if (offset < body_len) {
        packet.type = static_cast<MessageType>(body[offset]);
        offset += 1;
    }

    // 读取 1 字节昵称长度
    uint8_t nick_len = 0;
    if (offset < body_len) {
        nick_len = static_cast<uint8_t>(body[offset]);
        offset += 1;
    }

    // 读取变长昵称
    if (nick_len > 0 && offset + nick_len <= body_len) {
        packet.nickname.assign(body + offset, nick_len);
        offset += nick_len;
    }

    // 读取变长消息内容（剩余所有字节）
    if (offset < body_len) {
        packet.content.assign(body + offset, body_len - offset);
    }

    return packet;
}

// ==================== recv_all（接收端核心） ====================

bool recv_all(int fd, char* buffer, int len) {
    int total_recv = 0;  // 累计已接收的字节数

    while (total_recv < len) {
        /**
         * recv() 参数说明：
         *   buffer + total_recv：从缓冲区的未填位置开始写
         *   len - total_recv  ：还需要读的字节数
         *   0                  ：flags，默认行为
         *
         * 返回值 n：
         *   > 0  实际读到的字节数
         *   = 0  对端关闭连接
         *   = -1 出错，检查 errno
         */
        int n = recv(fd, buffer + total_recv, len - total_recv, 0);

        if (n > 0) {
            total_recv += n;
        } else if (n == 0) {
            // recv 返回 0 → 对端调用了 close()（TCP 四次挥手完成）
            LOG_INFO("recv_all: 对端关闭连接 (已收" << total_recv << "/" << len << "字节)");
            return false;
        } else {
            // recv 返回 -1
            if (errno == EINTR) {
                // 被系统信号中断（如 gdb 断点、SIGCHLD 等），不是错误，重试
                continue;
            }
            LOG_ERROR("recv_all: 读取失败 (已收" << total_recv << "/" << len << "字节)");
            return false;
        }
    }
    return true;
}

// ==================== send_all（发送端） ====================

bool send_all(int fd, const char* data, int len) {
    int total_sent = 0;  // 累计已发送的字节数

    while (total_sent < len) {
        /**
         * send() 参数说明：
         *   data + total_sent：从未发送的位置开始
         *   len - total_sent ：还需要发送的字节数
         *
         * send 返回 < len 的原因：
         *   内核发送缓冲区满了（接收方处理慢或网络拥塞）
         *   此时 send 只发送了部分数据，需要循环发送剩余部分
         */
        int n = send(fd, data + total_sent, len - total_sent, 0);

        if (n > 0) {
            total_sent += n;
        } else if (n == 0) {
            LOG_INFO("send_all: send 返回 0 (已发" << total_sent << "/" << len << "字节)");
            return false;
        } else {
            if (errno == EINTR) {
                // 信号中断，重试
                continue;
            }
            LOG_ERROR("send_all: 发送失败 (已发" << total_sent << "/" << len << "字节)");
            return false;
        }
    }
    return true;
}
