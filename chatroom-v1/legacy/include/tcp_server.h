/**
 * @file tcp_server.h
 * @brief 阶段1：单线程 TCP 服务端
 *
 * 功能：
 *   1. 创建监听 socket，绑定端口
 *   2. accept 等待客户端连接
 *   3. 接收客户端消息并回显（echo）
 *   4. 支持多轮收发，直到客户端断开
 *
 * 学习重点：socket() → bind() → listen() → accept() → recv()/send() → close()
 *          这是 TCP 服务端的标准生命周期，几乎所有 TCP 服务端都遵循此流程
 */

#ifndef CHATROOM_TCP_SERVER_H_
#define CHATROOM_TCP_SERVER_H_

#include "common.h"

class TcpServer {
public:
    /**
     * @brief 构造函数
     * @param port 监听端口号，默认 SERVER_PORT (8888)
     *
     * 初始化成员变量为无效值（-1），确保析构时不会误关闭未初始化的 fd
     */
    explicit TcpServer(int port = SERVER_PORT);

    /// 析构函数：确保关闭所有 socket，防止资源泄漏
    ~TcpServer();

    /**
     * @brief 启动服务端
     *
     * 执行流程（TCP 服务端标准五步）：
     *   1. socket()   - 创建 TCP socket 文件描述符
     *   2. bind()     - 将 socket 绑定到 IP:Port
     *   3. listen()   - 将 socket 设为被动模式，开始监听连接请求
     *   4. accept()   - 从连接队列中取出一个客户端连接（阻塞）
     *   5. 进入消息收发循环
     *
     * @return true 启动成功, false 启动失败
     */
    bool start();

    /**
     * @brief 与已连接的客户端进行消息收发循环
     *
     * 循环流程：recv 等待消息 → 打印 → send 回显 → 继续等待
     * 退出条件：recv 返回 0（客户端 close）或 <0（错误）
     */
    void handle_client();

    /// 停止服务端，关闭所有 socket 描述符
    void stop();

private:
    int  port_;       ///< 监听端口号
    int  listen_fd_;  ///< 监听 socket 文件描述符（用于 accept）
    int  client_fd_;  ///< 客户端连接 socket 文件描述符（用于收发数据）
};

#endif  // CHATROOM_TCP_SERVER_H_
