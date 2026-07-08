/**
 * @file server_main.cpp
 * @brief 聊天室服务端入口程序（阶段2：多线程群聊版）
 *
 * 使用方式：
 *   ./build/chat_server [端口号]
 *
 * 示例：
 *   ./build/chat_server           # 默认端口 8888
 *   ./build/chat_server 9999      # 自定义端口 9999
 *
 * 从阶段1到阶段2的变化：
 *   - 使用 ChatServer 替代 TcpServer
 *   - 支持多个客户端同时在线
 *   - 消息群发而非简单回显
 *
 * 信号处理说明：
 *   signal() 注册的回调只能访问全局变量（C 语言限制）
 *   所以用 g_server 全局指针来传递 ChatServer 对象
 */

#include "chat_server.h"
#include <cstdlib>
#include <csignal>

// 全局指针：用于信号处理函数中停止服务端
ChatServer* g_server = nullptr;

/**
 * @brief 信号处理函数
 *
 * 捕获 Ctrl+C (SIGINT) 和 kill (SIGTERM)，
 * 优雅地停止服务端而非暴力终止。
 *
 * signal() 的限制：
 *   - 回调函数签名固定为 void(int)，无法传递 this 指针
 *   - 因此只能通过全局变量访问 ChatServer 对象
 *   - C++11 的信号处理仍依赖 C 风格的 signal()
 *
 * @param sig 收到的信号编号
 */
void signal_handler(int sig) {
    LOG_INFO("收到信号 " << sig << "，正在优雅停止服务端...");
    if (g_server) {
        g_server->stop();
    }
    exit(EXIT_SUCCESS);
}

int main(int argc, char* argv[]) {
    // 解析端口号
    int port = SERVER_PORT;
    if (argc >= 2) {
        port = std::atoi(argv[1]);
        if (port <= 0 || port > 65535) {
            std::cerr << "错误：端口号必须在 1-65535 之间，收到: " << argv[1] << std::endl;
            return EXIT_FAILURE;
        }
    }

    LOG_INFO("========================================");
    LOG_INFO("  聊天室服务端 v4.0 (epoll + 心跳版)");
    LOG_INFO("  监听端口: " << port);
    LOG_INFO("  按 Ctrl+C 优雅停止");
    LOG_INFO("========================================");

    // 注册信号处理函数
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    // 创建并启动群聊服务端
    ChatServer server(port);
    g_server = &server;

    if (!server.start()) {
        LOG_ERROR("服务端启动失败");
        return EXIT_FAILURE;
    }

    // start() 内部是 accept 循环，阻塞直到 stop() 被调用
    LOG_INFO("服务端已停止");
    return EXIT_SUCCESS;
}
