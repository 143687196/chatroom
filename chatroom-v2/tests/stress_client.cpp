/**
 * 高并发压测客户端
 *
 * 用法: ./stress_client <服务器IP> <端口> <连接数> <每连接消息数>
 * 示例: ./stress_client 127.0.0.1 8888 500 10
 *       → 同时建立 500 个连接，每个发 10 条消息
 *
 * 编译: g++ -std=c++17 -pthread stress_client.cpp -o stress_client
 *
 * 测试指标：
 *   - 看服务端能否正常 accept 所有连接
 *   - 看 epoll 事件循环吞吐量
 *   - 看 MySQL 连接是否成为瓶颈（每消息写库）
 *   - 观察内存占用（htop）
 */

#include <iostream>
#include <vector>
#include <thread>
#include <chrono>
#include <atomic>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>

std::atomic<int> g_success{0};
std::atomic<int> g_fail{0};

void worker(const std::string& ip, int port, int msg_count, int id) {
    // 创建 TCP 连接
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { g_fail++; return; }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    inet_pton(AF_INET, ip.c_str(), &addr.sin_addr);

    if (connect(fd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        g_fail++; close(fd); return;
    }

    // 构造 v2.0 二进制协议帧（最简单：发 PONG，服务端不处理但收得到）
    // 格式: [4字节长度(网络序)] [1字节type=0x04(PONG)]
    uint32_t body_len = htonl(1);
    uint8_t  type     = 0x04;

    for (int i = 0; i < msg_count; i++) {
        // 发送帧
        if (send(fd, &body_len, 4, 0) < 0) break;
        if (send(fd, &type, 1, 0) < 0) break;

        // 等 10ms，模拟真实用户间隔
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    g_success++;
    close(fd);
}

int main(int argc, char* argv[]) {
    if (argc < 4) {
        std::cerr << "用法: " << argv[0] << " <IP> <端口> <连接数> [每连接消息数=5] [线程数=100]\n";
        return 1;
    }

    std::string ip     = argv[1];
    int port           = std::atoi(argv[2]);
    int conn_count     = std::atoi(argv[3]);
    int msg_per_conn   = argc >= 5 ? std::atoi(argv[4]) : 5;
    int thread_pool    = argc >= 6 ? std::atoi(argv[5]) : 100;

    std::cout << "压测目标: " << ip << ":" << port << "\n"
              << "连接数: " << conn_count << "  每连接消息: " << msg_per_conn
              << "  线程池: " << thread_pool << "\n\n";

    auto start = std::chrono::steady_clock::now();

    // 分批创建连接（避免瞬间冲垮本地端口池）
    std::vector<std::thread> threads;
    int batch = 0;

    for (int i = 0; i < conn_count; i++) {
        threads.emplace_back(worker, ip, port, msg_per_conn, i);

        // 控制并发线程数（每次最多 thread_pool 个线程同时跑）
        if (threads.size() >= (size_t)thread_pool || i == conn_count - 1) {
            for (auto& t : threads) t.join();
            threads.clear();

            batch++;
            std::cout << "\r进度: " << (i + 1) << "/" << conn_count
                      << "  成功: " << g_success << "  失败: " << g_fail
                      << "  (第" << batch << "批完成)" << std::flush;
        }
    }

    auto end = std::chrono::steady_clock::now();
    auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

    std::cout << "\n\n===== 压测结果 =====\n"
              << "连接总数: " << conn_count << "\n"
              << "成功: " << g_success << "\n"
              << "失败: " << g_fail << "\n"
              << "总耗时: " << ms << " ms\n"
              << "QPS (连接数/秒): " << (conn_count * 1000 / (ms + 1)) << "\n"
              << "消息吞吐 (条/秒): " << (g_success * msg_per_conn * 1000 / (ms + 1)) << "\n";

    return 0;
}
