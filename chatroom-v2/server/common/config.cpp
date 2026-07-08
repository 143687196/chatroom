/**
 * @file config.cpp
 * @brief 配置解析实现
 *
 * 命令行参数格式：
 *   ./chat_server [tcp_port] [ws_port]
 *
 * 示例：
 *   ./chat_server                # 全部默认：TCP=8888, WS=8889
 *   ./chat_server 9999           # TCP=9999, WS=8889(默认)
 *   ./chat_server 8888 10000     # TCP=8888, WS=10000
 *
 * 参数验证：
 *   端口号必须在 1-65535 范围内，超出范围的参数被忽略并使用默认值。
 *   不会因为输错端口就拒绝启动（容错设计，适合开发调试）。
 */

#include "common/config.h"
#include <cstdlib>   // std::atoi
#include <spdlog/spdlog.h>

ServerConfig parse_args(int argc, char* argv[]) {
    ServerConfig cfg;

    // 解析第一个参数：TCP 端口
    if (argc >= 2) {
        int port = std::atoi(argv[1]);   // std::atoi：字符串→整数，无效字符串返回 0
        if (port > 0 && port <= 65535) {
            cfg.tcp_port = port;
        } else {
            spdlog::warn("无效的 TCP 端口号 '{}'，使用默认值 {}", argv[1], cfg.tcp_port);
        }
    }

    // 解析第二个参数：WebSocket 端口
    if (argc >= 3) {
        int port = std::atoi(argv[2]);
        if (port > 0 && port <= 65535) {
            cfg.ws_port = port;
        } else {
            spdlog::warn("无效的 WS 端口号 '{}'，使用默认值 {}", argv[2], cfg.ws_port);
        }
    }

    return cfg;
}
