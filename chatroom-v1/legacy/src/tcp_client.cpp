/**
 * @file tcp_client.cpp
 * @brief 阶段1 TCP 客户端实现
 *
 * 客户端与服务器的关键区别：
 *   - 服务器需要 bind + listen + accept（被动等待连接）
 *   - 客户端只需要 connect（主动发起连接）
 *   - 客户端通常不需要 bind（内核自动分配临时端口）
 *
 * 核心知识点：
 *   1. inet_pton()：将点分十进制 IP 字符串转为二进制网络地址
 *      - "presentation to network" 的缩写
 *      - 支持 IPv4 和 IPv6（比过时的 inet_addr() 更现代）
 *      - 示例："127.0.0.1" → 0x7F000001
 *
 *   2. connect()：发起 TCP 三次握手
 *      - 阻塞直到连接成功或失败
 *      - 常见的失败原因：
 *        + ECONNREFUSED：服务器端口未监听
 *        + ETIMEDOUT：网络不可达
 *        + EHOSTUNREACH：主机不可达
 *
 *   3. std::cin.getline()：读取一行用户输入
 *      - 遇到换行符停止，换行符被丢弃
 *      - 可以读取包含空格的字符串
 */

#include "tcp_client.h"

TcpClient::TcpClient(const std::string& server_ip, int server_port)
    : server_ip_(server_ip)
    , server_port_(server_port)
    , sock_fd_(-1) {
    LOG_INFO("TcpClient 初始化，目标服务器: " << server_ip_ << ":" << server_port_);
}

TcpClient::~TcpClient() {
    disconnect();
}

bool TcpClient::connect_to_server() {
    // ==================== 第1步：创建 socket ====================
    // 与服务器完全相同的 socket() 调用
    sock_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd_ < 0) {
        LOG_ERROR("创建 socket 失败");
        return false;
    }
    LOG_INFO("Socket 创建成功，fd=" << sock_fd_);

    // ==================== 第2步：设置服务器地址 ====================
    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port   = htons(server_port_);

    /**
     * inet_pton()：IP 字符串 → 二进制网络地址
     *   返回值：1 = 成功，0 = 无效地址格式，-1 = 地址族不支持
     *
     * 为什么不用 inet_addr()？
     *   - inet_addr 只支持 IPv4，无法区分错误和 255.255.255.255
     *   - inet_pton 支持 IPv4/IPv6，错误处理更清晰
     */
    if (inet_pton(AF_INET, server_ip_.c_str(), &server_addr.sin_addr) <= 0) {
        LOG_ERROR("无效的 IP 地址: " << server_ip_);
        return false;
    }

    // ==================== 第3步：连接服务器 ====================
    /**
     * connect() 发起三次握手：
     *
     *   客户端                          服务器
     *     |                               |
     *     |  -------- SYN -------->       |  第1步：客户端发起连接
     *     |                               |
     *     |  <----- SYN+ACK -------       |  第2步：服务器确认+发起
     *     |                               |
     *     |  -------- ACK -------->       |  第3步：客户端确认
     *     |                               |
     *     |     连接建立，可以收发数据      |
     *
     * connect 成功后，sock_fd_ 就可以用于 send/recv 了
     */
    LOG_INFO("正在连接 " << server_ip_ << ":" << server_port_ << " ...");
    if (connect(sock_fd_, reinterpret_cast<sockaddr*>(&server_addr),
                sizeof(server_addr)) < 0) {
        LOG_ERROR("连接服务端失败，请确认服务端已启动且端口正确");
        return false;
    }
    LOG_INFO("成功连接到服务端！TCP 连接已建立");

    return true;
}

void TcpClient::start_chat() {
    char recv_buffer[BUFFER_SIZE];   // 接收服务端响应的缓冲区
    char input_buffer[BUFFER_SIZE];  // 用户键盘输入的缓冲区

    LOG_INFO("开始聊天！输入消息后回车发送，输入 quit 退出");

    while (true) {
        // ==================== 发送阶段：读取用户输入 ====================
        std::cout << "> ";  // 提示符，让用户知道可以输入
        std::cin.getline(input_buffer, BUFFER_SIZE);

        // 检查退出命令
        if (strcmp(input_buffer, "quit") == 0) {
            LOG_INFO("用户请求退出");
            break;
        }

        // 跳过空消息（用户直接按了回车）
        if (strlen(input_buffer) == 0) {
            continue;
        }

        // ==================== 发送消息 ====================
        /**
         * send() 参数说明：
         *   sock_fd_：已连接的 socket fd
         *   input_buffer：要发送的数据
         *   strlen(input_buffer)：数据长度（不含 '\0'）
         *   0：标志位（默认行为）
         *
         * 返回值：实际发送的字节数（可能小于请求的长度！）
         * 阶段1中不处理部分发送（阶段3用 send_all 解决）
         */
        int send_len = send(sock_fd_, input_buffer, strlen(input_buffer), 0);
        if (send_len < 0) {
            LOG_ERROR("发送消息失败");
            break;
        }

        // ==================== 接收阶段：等待服务器回显 ====================
        memset(recv_buffer, 0, BUFFER_SIZE);
        int recv_len = recv(sock_fd_, recv_buffer, BUFFER_SIZE - 1, 0);

        if (recv_len > 0) {
            recv_buffer[recv_len] = '\0';
            std::cout << "[回显] " << recv_buffer << std::endl;
        } else if (recv_len == 0) {
            LOG_INFO("服务端已断开连接");
            break;
        } else {
            LOG_ERROR("接收消息失败");
            break;
        }
    }
}

void TcpClient::disconnect() {
    if (sock_fd_ >= 0) {
        close(sock_fd_);
        sock_fd_ = -1;
        LOG_INFO("连接已断开");
    }
}
