/**
 * @file chat_server.cpp
 * @brief 阶段4 epoll 事件驱动 + 心跳检测 服务端实现
 *
 * epoll 事件循环架构：
 *
 *   while (running_) {
 *       nfds = epoll_wait(epoll_fd, events, MAX_EVENTS, 1000ms);
 *       //          ↑                                           ↑
 *       //     阻塞等待事件                             超时用于心跳检查
 *
 *       for (i = 0; i < nfds; i++) {
 *           fd = events[i].data.fd;
 *
 *           if (fd == listen_fd_)     → handle_accept();
 *           else if (events & 错误)    → remove_client(fd);
 *           else if (events & EPOLLIN) → handle_read(fd);
 *       }
 *
 *       if (距上次心跳检查 >= HEARTBEAT_INTERVAL)
 *           check_heartbeat();
 *   }
 *
 * epoll_wait 超时的作用：
 *   如果设 -1（无限等待），即使客户端空闲很久也不会触发心跳检查。
 *   设 1000ms 后，即使没有任何事件，epoll_wait 每秒也会返回一次，
 *   此时可以执行心跳检查。
 *
 * 单线程带来的简化：
 *   不需要 mutex——所有操作都在同一个线程中顺序执行
 *   不需要考虑锁粒度、死锁等问题
 */

#include "chat_server.h"
#include <cerrno>

ChatServer::ChatServer(int port)
    : port_(port)
    , listen_fd_(-1)
    , epoll_fd_(-1)
    , running_(false) {
    LOG_INFO("ChatServer (epoll版) 初始化，端口: " << port_);
}

ChatServer::~ChatServer() {
    stop();
}

bool ChatServer::start() {
    // ==================== 创建监听 socket ====================
    listen_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ < 0) {
        LOG_ERROR("创建 socket 失败");
        return false;
    }

    int opt = 1;
    setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in server_addr{};
    server_addr.sin_family      = AF_INET;
    server_addr.sin_port        = htons(port_);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(listen_fd_, reinterpret_cast<sockaddr*>(&server_addr),
             sizeof(server_addr)) < 0) {
        LOG_ERROR("绑定端口 " << port_ << " 失败");
        return false;
    }

    if (listen(listen_fd_, SOMAXCONN) < 0) {
        LOG_ERROR("监听失败");
        return false;
    }

    // ==================== 创建 epoll 实例 ====================
    /**
     * epoll_create1(0) vs epoll_create(size):
     *   - epoll_create 的 size 参数已被内核忽略（仅用于兼容旧版）
     *   - epoll_create1(0) 更清晰，flags=0 表示默认行为
     *   - 如果需要 EPOLL_CLOEXEC（exec后自动关闭），在 flags 中设置
     */
    epoll_fd_ = epoll_create1(0);
    if (epoll_fd_ < 0) {
        LOG_ERROR("创建 epoll 实例失败");
        return false;
    }

    // ==================== 将监听 socket 注册到 epoll ====================
    /**
     * epoll_ctl 参数：
     *   epoll_fd_     — epoll 实例
     *   EPOLL_CTL_ADD — 添加新 fd
     *   listen_fd_    — 要监听的 fd
     *   &ev           — 事件配置
     *
     * ev.events:
     *   EPOLLIN — 当 fd 可读时通知（新连接到达 = 可读）
     *
     * ev.data.fd:
     *   事件触发时，epoll_wait 返回的 epoll_event 中会携带这个 fd
     *   用于识别"是哪个 fd 上有事件"
     */
    epoll_event ev{};
    ev.events  = EPOLLIN;
    ev.data.fd = listen_fd_;
    if (epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, listen_fd_, &ev) < 0) {
        LOG_ERROR("注册监听 socket 到 epoll 失败");
        return false;
    }

    running_ = true;
    LOG_INFO("========================================");
    LOG_INFO("  群聊服务端 v4.0 (epoll + 心跳版) 已启动");
    LOG_INFO("  端口: " << port_ << "  模型: 单线程事件驱动");
    LOG_INFO("  心跳: " << HEARTBEAT_IDLE << "s PING / "
             << HEARTBEAT_DEAD << "s 断开");
    LOG_INFO("========================================");

    // ==================== 事件循环 ====================
    epoll_event events[MAX_EVENTS];
    time_t last_heartbeat_check = time(nullptr);

    while (running_) {
        /**
         * epoll_wait 阻塞等待事件：
         *   返回值 nfds = 就绪的 fd 数量
         *   如果超时（1000ms）返回 0
         *   如果出错返回 -1
         *
         * 水平触发（LT，默认）的行为：
         *   只要 fd 的读缓冲区有数据，每次 epoll_wait 都会返回该事件
         *   优点：不会漏事件，即使一次没读完下次还会通知
         *   缺点：可能重复通知（本项目通过 recv_buffer 解决）
         */
        int nfds = epoll_wait(epoll_fd_, events, MAX_EVENTS, EPOLL_TIMEOUT_MS);

        if (nfds < 0) {
            if (errno == EINTR) {
                continue;  // 被信号中断，继续等待
            }
            LOG_ERROR("epoll_wait 失败");
            break;
        }

        // ========== 处理所有就绪事件 ==========
        for (int i = 0; i < nfds; ++i) {
            int fd   = events[i].data.fd;
            uint32_t ev_flags = events[i].events;

            if (fd == listen_fd_) {
                // 监听 socket 可读 → 有新客户端连接
                handle_accept();
            }
            // EPOLLRDHUP — 对端关闭了写端（半关闭），或正常 close
            // EPOLLHUP  — 对端完全挂断
            // EPOLLERR  — 连接出错
            else if (ev_flags & (EPOLLRDHUP | EPOLLERR | EPOLLHUP)) {
                LOG_INFO("客户端 fd=" << fd << " 异常断开 (flags=0x"
                         << std::hex << ev_flags << std::dec << ")");
                remove_client(fd);
            }
            else if (ev_flags & EPOLLIN) {
                // 客户端 socket 可读 → 有数据到达
                handle_read(fd);
            }
        }

        // ========== 心跳检查（每秒触发一次） ==========
        time_t now = time(nullptr);
        if (now - last_heartbeat_check >= 1) {
            check_heartbeat();
            last_heartbeat_check = now;
        }
    }

    return true;
}

// ==================== 处理新连接 ====================

void ChatServer::handle_accept() {
    sockaddr_in client_addr{};
    socklen_t   addr_len = sizeof(client_addr);

    int client_fd = accept(listen_fd_,
                           reinterpret_cast<sockaddr*>(&client_addr),
                           &addr_len);

    if (client_fd < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            LOG_ERROR("accept 失败");
        }
        return;
    }

    // 获取客户端 IP
    char ip_str[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &client_addr.sin_addr, ip_str, sizeof(ip_str));

    LOG_INFO("新客户端: " << ip_str << ":" << ntohs(client_addr.sin_port)
             << " (fd=" << client_fd << ")");

    // ========== 将客户端 fd 注册到 epoll ==========
    /**
     * 注册的事件：
     *   EPOLLIN    — 数据可读
     *   EPOLLRDHUP — 对端半关闭（Linux 2.6.17+ 支持）
     *                这个很重要：能及时发现客户端优雅关闭（close）
     *                和暴力断开（Ctrl+C）区分开来
     *
     * data.fd = client_fd：
     *   事件触发时通过这个字段知道是哪个客户端
     */
    epoll_event ev{};
    ev.events  = EPOLLIN | EPOLLRDHUP;
    ev.data.fd = client_fd;

    if (epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, client_fd, &ev) < 0) {
        LOG_ERROR("注册客户端 fd=" << client_fd << " 到 epoll 失败");
        close(client_fd);
        return;
    }

    // ========== 加入客户端列表 ==========
    ClientInfo* client = new ClientInfo(client_fd);
    clients_[client_fd] = client;

    LOG_INFO("当前在线: " << clients_.size() << " 人");

    // ========== 广播加入通知 ==========
    Packet join_pkt(MessageType::MSG_SYSTEM, "",
                    std::string(ip_str) + " 加入了聊天室");
    broadcast(Protocol::encode(join_pkt), -1);
}

// ==================== 处理客户端数据 ====================

void ChatServer::handle_read(int client_fd) {
    auto it = clients_.find(client_fd);
    if (it == clients_.end()) return;

    ClientInfo* client = it->second;

    // ========== 读取数据 ==========
    char buffer[BUFFER_SIZE];
    int n = recv(client_fd, buffer, BUFFER_SIZE, 0);

    if (n <= 0) {
        if (n == 0) {
            LOG_INFO("客户端 fd=" << client_fd << " 正常断开");
        } else {
            LOG_ERROR("recv 失败 fd=" << client_fd);
        }
        remove_client(client_fd);
        return;
    }

    // 追加到接收缓冲区
    client->recv_buffer.append(buffer, n);
    // 更新活跃时间（收到任何数据都算活跃，包括心跳响应）
    client->last_active = time(nullptr);

    // ========== 循环解析缓冲区中的完整帧 ==========
    /**
     * 缓冲区可能的状态：
     *   1. 空或不足4字节 → 跳出循环，等下次数据到达
     *   2. 有一个完整帧 → 解析 → 处理 → 从缓冲区删除 → 继续循环
     *   3. 有多个完整帧 → 逐个解析处理（高并发时一次recv可能收到多帧）
     *   4. 帧不完整（半帧） → 跳出循环，等下次数据
     */
    while (client->recv_buffer.length() >= HEADER_LEN) {
        // 解析包头：读4字节长度
        uint32_t net_len;
        memcpy(&net_len, client->recv_buffer.data(), HEADER_LEN);
        uint32_t body_len = ntohl(net_len);

        // 安全检查
        if (body_len > BUFFER_SIZE * 10) {
            LOG_ERROR("包体长度异常 fd=" << client_fd << " len=" << body_len);
            remove_client(client_fd);
            return;
        }

        size_t total_len = HEADER_LEN + body_len;

        // 检查是否收到完整帧
        if (client->recv_buffer.length() < total_len) {
            // 半帧：数据还没到齐，等下次 recv
            break;
        }

        // 提取完整帧
        std::string frame = client->recv_buffer.substr(0, total_len);
        client->recv_buffer.erase(0, total_len);

        // 解码
        Packet packet = Protocol::decode(frame);

        // ========== 按消息类型分发 ==========
        switch (packet.type) {
            case MessageType::MSG_NORMAL:
                // 更新昵称
                if (!packet.nickname.empty()) {
                    client->nickname = packet.nickname;
                }
                LOG_INFO("消息(fd=" << client_fd << ") [" << client->nickname
                         << "]: " << packet.content);

                // 广播给其他客户端
                {
                    Packet bcast(MessageType::MSG_NORMAL,
                                 client->nickname, packet.content);
                    broadcast(Protocol::encode(bcast), client_fd);
                }
                break;

            case MessageType::MSG_PONG:
                // 收到 PONG：客户端还活着，last_active 已在上面更新
                LOG_DEBUG("收到 PONG fd=" << client_fd);
                break;

            case MessageType::MSG_PING:
                // 客户端一般不应发 PING，忽略
                break;

            default:
                break;
        }
    }
}

// ==================== 广播 ====================

void ChatServer::broadcast(const std::string& frame, int sender_fd) {
    // 单线程模型不需要锁——直接遍历即可
    for (auto& pair : clients_) {
        if (pair.first != sender_fd) {
            send_all(pair.first, frame.data(), frame.length());
        }
    }
}

// ==================== 移除客户端 ====================

void ChatServer::remove_client(int client_fd) {
    auto it = clients_.find(client_fd);
    if (it == clients_.end()) return;

    std::string nickname = it->second->nickname;

    // 从 epoll 移除（必须在 close 之前）
    epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, client_fd, nullptr);

    // 关闭 socket
    close(client_fd);

    // 释放内存
    delete it->second;
    clients_.erase(it);

    LOG_INFO("客户端 fd=" << client_fd << " 已移除，当前在线: " << clients_.size());

    // 广播离开通知
    if (!nickname.empty()) {
        Packet leave_pkt(MessageType::MSG_SYSTEM, "",
                         nickname + " 离开了聊天室");
        broadcast(Protocol::encode(leave_pkt), -1);
    }
}

// ==================== 发送协议包 ====================

void ChatServer::send_packet(int client_fd, const Packet& packet) {
    std::string frame = Protocol::encode(packet);
    send_all(client_fd, frame.data(), frame.length());
}

// ==================== 心跳检测 ====================

void ChatServer::check_heartbeat() {
    time_t now = time(nullptr);
    std::vector<int> to_disconnect;
    std::vector<int> to_ping;

    for (auto& pair : clients_) {
        time_t idle = now - pair.second->last_active;

        if (idle > HEARTBEAT_DEAD) {
            // 超过 90 秒无任何活动 → 认定为死连接
            to_disconnect.push_back(pair.first);
        } else if (idle > HEARTBEAT_IDLE) {
            // 超过 60 秒无消息 → 发送 PING 探测
            to_ping.push_back(pair.first);
        }
    }

    // 发送 PING
    for (int fd : to_ping) {
        Packet ping(MessageType::MSG_PING, "", "");
        send_packet(fd, ping);
        LOG_INFO("发送 PING → fd=" << fd);
    }

    // 断开死连接
    for (int fd : to_disconnect) {
        LOG_INFO("客户端 fd=" << fd << " 心跳超时（"
                 << (now - clients_[fd]->last_active)
                 << "秒无活动），断开连接");
        remove_client(fd);
    }
}

// ==================== 停止 ====================

void ChatServer::stop() {
    running_ = false;

    // 关闭所有客户端连接
    for (auto& pair : clients_) {
        close(pair.first);
        delete pair.second;
    }
    clients_.clear();

    // 关闭 epoll 实例
    if (epoll_fd_ >= 0) {
        close(epoll_fd_);
        epoll_fd_ = -1;
    }

    // 关闭监听 socket
    if (listen_fd_ >= 0) {
        close(listen_fd_);
        listen_fd_ = -1;
    }

    LOG_INFO("ChatServer (epoll版) 已停止");
}
