/**
 * @file chat_server.h
 * @brief 阶段4：epoll 事件驱动服务端
 *
 * 架构变更（阶段3多线程 → 阶段4 epoll单线程）：
 *
 *   阶段3（每连接一线程）：
 *     accept → new thread → detach → thread里 recv阻塞 → 处理 → broadcast
 *     问题：线程数 = 客户端数，大量时间浪费在上下文切换和栈空间
 *
 *   阶段4（epoll 事件驱动）：
 *     单线程 + epoll_wait → 获取就绪fd列表 → 逐个处理 → 回到epoll_wait
 *     优势：没有线程切换开销、不需要互斥锁、内存占用恒定
 *
 * epoll 三步曲：
 *   1. epoll_create1(0)              — 创建 epoll 实例（内核分配事件表）
 *   2. epoll_ctl(ADD/MOD/DEL, fd)   — 增/改/删 监听的 fd
 *   3. epoll_wait(events, timeout)  — 阻塞等待事件，返回就绪 fd 列表
 *
 * epoll_event 结构体：
 *   events  — 事件类型位掩码（EPOLLIN可读, EPOLLRDHUP对端半关闭, EPOLLERR错误）
 *   data.fd — 我们填入的 fd（用于事件分发时识别是哪个连接）
 *
 * 心跳机制：
 *   - 每个客户端记录 last_active（时间戳）
 *   - epoll_wait 设 1000ms 超时，每秒检查一次心跳
 *   - 60秒无消息 → 发送 PING 包（协议类型 0x03）
 *   - 90秒无响应 → 断开连接（认定为死连接）
 *   - 客户端收到 PING → 立即回复 PONG（协议类型 0x04）
 */

#ifndef CHATROOM_CHAT_SERVER_H_
#define CHATROOM_CHAT_SERVER_H_

#include "common.h"
#include "protocol.h"
#include <unordered_map>
#include <sys/epoll.h>
#include <ctime>

/// 客户端信息（epoll版本：无需thread，增加收缓冲和时间戳）
struct ClientInfo {
    int         fd;            ///< socket 文件描述符
    std::string nickname;      ///< 用户昵称
    time_t      last_active;   ///< 最后活跃时间（心跳用）

    /**
     * 接收缓冲区（epoll 版本的关键设计）
     *
     * 阶段3的接收方式：先recv_all读4字节头 → 解析长度 → 再recv_all读包体
     * 缺点：两次阻塞等待，如果包体和包头到达间隔大，epoll_wait要触发两次
     *
     * 阶段4的接收方式：每次epoll触发可读就读尽可能多的数据，追加到recv_buffer，
     * 然后在缓冲区中循环解析完整帧。一次epoll事件可能处理多个完整包。
     */
    std::string recv_buffer;

    explicit ClientInfo(int socket_fd)
        : fd(socket_fd)
        , nickname("匿名")
        , last_active(time(nullptr)) {}
};

class ChatServer {
public:
    explicit ChatServer(int port = SERVER_PORT);
    ~ChatServer();

    /// 启动服务端（epoll 事件循环 + 心跳定时器）
    bool start();

    /// 停止服务端
    void stop();

private:
    // ========== epoll 事件处理 ==========

    /// 处理新客户端连接（listen_fd 可读）
    void handle_accept();

    /**
     * @brief 处理客户端数据到达（client_fd 可读）
     *
     * 读取数据追加到 recv_buffer，循环解析缓冲区中的完整协议帧。
     * 一次调用可能处理多个完整包（高并发时数据堆积）。
     */
    void handle_read(int client_fd);

    // ========== 消息广播 ==========

    /// 广播协议帧给所有（或除发送者外的）在线客户端
    void broadcast(const std::string& frame, int sender_fd);

    // ========== 客户端管理 ==========

    /// 移除客户端并广播离开通知
    void remove_client(int client_fd);

    /// 向指定客户端发送协议包（用于 PING 等系统消息）
    void send_packet(int client_fd, const Packet& packet);

    // ========== 心跳检测 ==========

    /// 心跳检查：超时未活跃的发送 PING，死连接断开
    void check_heartbeat();

    int  port_;        ///< 监听端口
    int  listen_fd_;   ///< 监听 socket fd
    int  epoll_fd_;    ///< epoll 实例 fd

    /// 客户端映射表：fd → ClientInfo*（unordered_map O(1)查找）
    std::unordered_map<int, ClientInfo*> clients_;

    bool running_;     ///< 运行状态

    // ========== 心跳参数 ==========
    static constexpr int MAX_EVENTS        = 1024;  ///< epoll_wait 单次最大事件数
    static constexpr int EPOLL_TIMEOUT_MS  = 1000;   ///< epoll_wait 超时（ms）
    static constexpr int HEARTBEAT_IDLE    = 60;     ///< 空闲超时（秒），发 PING
    static constexpr int HEARTBEAT_DEAD    = 90;     ///< 死亡超时（秒），断开连接
};

#endif  // CHATROOM_CHAT_SERVER_H_
