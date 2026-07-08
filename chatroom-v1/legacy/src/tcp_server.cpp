/**
 * @file tcp_server.cpp
 * @brief 阶段1 TCP 服务端实现
 *
 * 代码严格按 TCP 服务端生命周期组织：
 *   创建 socket → 设置地址复用 → bind → listen → accept → 收发循环 → close
 *
 * 核心知识点：
 *   1. SO_REUSEADDR：允许重启后立即绑定同一端口
 *      - 服务端 close 后端口会进入 TIME_WAIT 状态（约 2 分钟）
 *      - 如果不设置此选项，重启服务端会报 "Address already in use"
 *      - 开发阶段必须设置，否则每次改代码重启都要等 2 分钟
 *
 *   2. sockaddr_in 结构体：
 *      - sin_family：地址族，AF_INET = IPv4
 *      - sin_port：端口号，必须用 htons() 转网络字节序
 *      - sin_addr.s_addr：IP 地址，INADDR_ANY = 监听所有网卡
 *
 *   3. htons() / htonl()：
 *      - Host TO Network Short/Long：主机字节序 → 网络字节序（大端）
 *      - 不同 CPU 字节序可能不同（x86 是小端），网络传输统一用大端
 *
 *   4. recv() 返回值：
 *      - > 0：实际收到的字节数
 *      - = 0：对端正常关闭连接（四次挥手完成）
 *      - < 0：错误（需检查 errno，ECONNRESET = 对端强制断开）
 *
 *   5. send() 与 recv() 的缓冲特性：
 *      - TCP 有发送缓冲区和接收缓冲区
 *      - send 只是把数据拷贝到内核发送缓冲区，不保证立即发送
 *      - recv 从内核接收缓冲区拷贝数据，不保证一次收完所有数据
 *      - 这就是"粘包/拆包"的根源（阶段3会详细解决）
 */

#include "tcp_server.h"

TcpServer::TcpServer(int port)
    : port_(port)
    , listen_fd_(-1)
    , client_fd_(-1) {
    LOG_INFO("TcpServer 初始化，端口: " << port_);
}

TcpServer::~TcpServer() {
    stop();  // RAII：对象销毁时自动关闭 socket
}

bool TcpServer::start() {
    // ==================== 第1步：创建 socket ====================
    /**
     * socket() 参数详解：
     *   AF_INET     - IPv4 协议族
     *   SOCK_STREAM - 流式套接字，对应 TCP 协议（面向连接、可靠、有序）
     *   0           - 协议号，填 0 让系统自动选择（SOCK_STREAM 自动选 TCP）
     *
     * 返回值：文件描述符（非负整数），失败返回 -1
     * 注意：此时 socket 只是被创建，还没有绑定地址，不能通信
     */
    listen_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ < 0) {
        LOG_ERROR("创建 socket 失败");
        return false;
    }
    LOG_INFO("Socket 创建成功，fd=" << listen_fd_);

    // ==================== 第2步：设置地址复用 ====================
    /**
     * SO_REUSEADDR 的作用：
     *   - 服务端重启后能立即绑定之前用过的端口
     *   - 即使端口处于 TIME_WAIT 状态也能复用
     *   - 开发调试阶段必须设置，否则每次重启都要等待
     *
     * setsockopt() 参数：
     *   SOL_SOCKET   - 选项级别（通用 socket 选项）
     *   SO_REUSEADDR - 允许重用本地地址
     *   &opt         - 选项值指针（int，非零表示启用）
     *   sizeof(opt)  - 选项值大小
     */
    int opt = 1;
    if (setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        LOG_ERROR("设置 SO_REUSEADDR 失败");
        return false;
    }

    // ==================== 第3步：绑定地址和端口 ====================
    /**
     * bind() 将 socket 与具体的 IP:Port 关联
     *
     * sockaddr_in 结构体填充说明：
     *   sin_family      = AF_INET      - IPv4
     *   sin_port        = htons(port_) - 端口号（主机序→网络序）
     *   sin_addr.s_addr = INADDR_ANY   - 监听本机所有 IP 地址
     *     （相当于 0.0.0.0，包括 127.0.0.1 + 局域网 IP + 公网 IP）
     *
     * reinterpret_cast 是因为 sockaddr_in* 需要转为通用的 sockaddr*
     * （C 语言的"多态"实现，所有地址族共用同一套 API）
     */
    sockaddr_in server_addr{};
    server_addr.sin_family      = AF_INET;
    server_addr.sin_port        = htons(port_);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(listen_fd_, reinterpret_cast<sockaddr*>(&server_addr),
             sizeof(server_addr)) < 0) {
        LOG_ERROR("绑定端口 " << port_ << " 失败");
        return false;
    }
    LOG_INFO("端口 " << port_ << " 绑定成功");

    // ==================== 第4步：开始监听 ====================
    /**
     * listen() 将 socket 从主动模式转为被动模式
     *
     * 调用 listen 之后：
     *   - socket 不再用于发送数据，只用于接受连接请求
     *   - 内核维护两个队列：
     *     1. SYN 队列（半连接队列）：收到 SYN 但三次握手未完成
     *     2. accept 队列（全连接队列）：三次握手完成，等待 accept 取出
     *   - SOMAXCONN：系统允许的最大 backlog（等待队列长度）
     */
    if (listen(listen_fd_, SOMAXCONN) < 0) {
        LOG_ERROR("监听失败");
        return false;
    }
    LOG_INFO("开始监听，等待客户端连接...");

    return true;
}

void TcpServer::handle_client() {
    // ==================== 第5步：接受客户端连接 ====================
    /**
     * accept() 从全连接队列中取出一个已完成的连接
     *
     * 参数说明：
     *   第一个参数：监听 socket fd
     *   第二、三个参数：用于获取客户端地址信息（IP + Port）
     *   这里传 nullptr 表示不关心客户端地址
     *
     * 返回值：新的 socket fd，专门用于与此客户端通信
     *
     * 重要：accept 返回的是新 fd，listen_fd 仍然继续监听
     *       如果想接受多个客户端，需要在循环中反复调用 accept
     */
    LOG_INFO("等待客户端连接...");
    client_fd_ = accept(listen_fd_, nullptr, nullptr);
    if (client_fd_ < 0) {
        LOG_ERROR("accept 失败");
        return;
    }
    LOG_INFO("客户端已连接，fd=" << client_fd_);

    // ==================== 第6步：收发消息循环 ====================
    char buffer[BUFFER_SIZE];

    while (true) {
        // 清空缓冲区，避免上次残留数据干扰
        memset(buffer, 0, BUFFER_SIZE);

        /**
         * recv() 从内核接收缓冲区读取数据
         *   第三个参数：缓冲区大小 - 1，预留 '\0' 位置
         *   第四个参数：标志位，0 = 默认行为
         */
        int recv_len = recv(client_fd_, buffer, BUFFER_SIZE - 1, 0);

        if (recv_len > 0) {
            // 成功收到数据：确保 C 字符串正确终止
            buffer[recv_len] = '\0';
            LOG_INFO("收到客户端消息(" << recv_len << "字节): " << buffer);

            // 回显：将收到的消息原样发回
            int send_len = send(client_fd_, buffer, recv_len, 0);
            if (send_len < 0) {
                LOG_ERROR("发送回显消息失败");
                break;
            }
            LOG_INFO("回显消息已发送(" << send_len << "字节)");
        } else if (recv_len == 0) {
            /**
             * recv 返回 0 的含义：
             *   对端调用了 close()，完成了四次挥手
             *   这是正常的断开，不是错误
             *   此时服务端应该关闭 client_fd 并清理资源
             */
            LOG_INFO("客户端正常断开连接（四次挥手完成）");
            break;
        } else {
            /**
             * recv 返回 -1：
             *   常见原因：
             *   - ECONNRESET：对端发送 RST 强制断开（如程序崩溃）
             *   - EINTR：被信号中断（通常应该重试）
             *   - EAGAIN：非阻塞 socket 暂无数据（本阶段使用阻塞模式）
             */
            LOG_ERROR("接收消息失败");
            break;
        }
    }
}

void TcpServer::stop() {
    // 先关闭客户端连接，再关闭监听 socket（顺序不重要但保持逻辑清晰）
    if (client_fd_ >= 0) {
        close(client_fd_);
        client_fd_ = -1;
        LOG_INFO("客户端 socket 已关闭");
    }
    if (listen_fd_ >= 0) {
        close(listen_fd_);
        listen_fd_ = -1;
        LOG_INFO("监听 socket 已关闭");
    }
}
