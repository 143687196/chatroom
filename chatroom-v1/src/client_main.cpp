/**
 * @file client_main.cpp
 * @brief 聊天室客户端入口程序（阶段3：协议版）
 *
 * 使用方式：
 *   ./build/chat_client [服务器IP] [端口号]
 *
 * 启动后进入终端原始模式，提示输入昵称（支持 UTF-8 安全退格），
 * 然后进入聊天界面。Ctrl+C 或 /quit 退出。
 */

#include "chat_client.h"
#include <cstdlib>

int main(int argc, char* argv[]) {
    std::string server_ip   = "127.0.0.1";
    int         server_port = SERVER_PORT;

    if (argc >= 2) {
        server_ip = argv[1];
    }
    if (argc >= 3) {
        server_port = std::atoi(argv[2]);
        if (server_port <= 0 || server_port > 65535) {
            std::cerr << "错误：端口号必须在 1-65535 之间，收到: " << argv[2] << std::endl;
            return EXIT_FAILURE;
        }
    }

    std::cout << "========================================" << std::endl;
    std::cout << "  聊天室客户端 v3.0 (协议版)" << std::endl;
    std::cout << "  服务器: " << server_ip << ":" << server_port << std::endl;
    std::cout << "========================================" << std::endl;

    // 创建客户端并连接
    ChatClient client(server_ip, server_port);
    if (!client.connect_to_server()) {
        return EXIT_FAILURE;
    }

    // 开始聊天（内部会提示输入昵称、进入终端原始模式、创建接收线程）
    client.start_chat();

    std::cout << "客户端已退出，再见！" << std::endl;
    return EXIT_SUCCESS;
}
