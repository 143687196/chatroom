/**
 * @file tcp_client.h
 * @brief 阶段1：单线程 TCP 客户端
 *
 * 功能：
 *   1. 连接服务端（三次握手）
 *   2. 从键盘读取用户输入并发送
 *   3. 接收服务端回显并打印
 *   4. 输入 "quit" 退出
 *
 * 学习重点：socket() → connect() → send()/recv() → close()
 *          客户端比服务端少了 bind/listen/accept，但多了 connect
 */

#ifndef CHATROOM_TCP_CLIENT_H_
#define CHATROOM_TCP_CLIENT_H_

#include "common.h"

class TcpClient {
public:
    /**
     * @brief 构造函数
     * @param server_ip   服务端 IP 地址（点分十进制，如 "127.0.0.1"）
     * @param server_port 服务端端口号，默认 8888
     */
    TcpClient(const std::string& server_ip, int server_port = SERVER_PORT);

    /// 析构函数：确保关闭 socket
    ~TcpClient();

    /**
     * @brief 连接服务端（TCP 三次握手）
     *
     * 执行流程：
     *   1. socket()  - 创建 TCP socket
     *   2. connect() - 向服务端发起连接请求
     *      （内核自动完成三次握手：SYN → SYN+ACK → ACK）
     *
     * @return true 连接成功, false 连接失败
     */
    bool connect_to_server();

    /**
     * @brief 开始消息收发循环
     *
     * 循环流程：
     *   1. 从 std::cin 读取一行用户输入（阻塞等待键盘输入）
     *   2. 输入 "quit" 则退出循环
     *   3. send() 发送消息到服务端
     *   4. recv() 接收服务端回显并打印
     */
    void start_chat();

    /// 关闭连接
    void disconnect();

private:
    std::string server_ip_;    ///< 服务端 IP 地址字符串
    int         server_port_;  ///< 服务端端口号
    int         sock_fd_;      ///< 客户端 socket 文件描述符
};

#endif  // CHATROOM_TCP_CLIENT_H_
