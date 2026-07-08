/**
 * @file chat_client.cpp
 * @brief 阶段3 协议版群聊客户端实现
 *
 * 两大核心改动：
 *
 * 一、协议收发（解决粘包/拆包）
 *   发送：Packet → Protocol::encode → send_all
 *   接收：recv_all(包头) → ntohl(长度) → recv_all(包体) → Protocol::decode
 *
 * 二、终端原始模式（解决"收到消息打断输入"的问题）
 *
 *   问题回顾（阶段2）：
 *     - 用户输入 "Hello World" 到一半，收到别人的消息 "Hi"
 *     - \r 回到行首但不清楚，打印 "Hi" 只覆盖 2 个字符
 *     - 屏幕显示：Hillo World ← "Hi" 覆盖了 "He"，"llo World" 残留
 *     - 用户之前敲的字符在终端驱动缓冲区里，程序不知道它们的存在
 *
 *   解决方案——接管终端控制权：
 *     - 关闭 ICANON（行缓冲）：每次按键立即可读，不等回车
 *     - 关闭 ECHO（自动回显）：程序决定何时显示字符
 *     - 程序维护 input_buffer：知道用户已输入了什么
 *     - 收到消息时：清行 → 打印消息 → 重绘 "> " + input_buffer
 *     - 用户敲的任何东西都不会丢失显式
 *
 *   终端原始模式涉及的 API：
 *     - tcgetattr(fd, &termios)：获取当前终端配置
 *     - tcsetattr(fd, TCSANOW, &termios)：立即应用新配置
 *     - termios.c_lflag：本地标志位（ICANON, ECHO 等）
 *     - termios.c_cc[VMIN/VTIME]：读取行为控制
 */

#include "chat_client.h"
#include "protocol.h"

// 终端控制需要的头文件（只在 .cpp 中引入）
#include <termios.h>
#include <unistd.h>
#include <fcntl.h>
#include <csignal>

// 用于信号处理的安全网（外部 kill 信号也能恢复终端）
static ChatClient* g_client_for_signal = nullptr;

static void client_signal_handler(int sig) {
    if (g_client_for_signal) {
        g_client_for_signal->restore_terminal();
    }
    // 重置默认处理并重新发送信号
    signal(sig, SIG_DFL);
    raise(sig);
}

// ==================== 构造函数 / 析构函数 ====================

ChatClient::ChatClient(const std::string& server_ip, int server_port)
    : server_ip_(server_ip)
    , server_port_(server_port)
    , sock_fd_(-1)
    , nickname_("匿名")
    , running_(false)
    , original_termios_(nullptr) {
    LOG_INFO("ChatClient (协议版) 初始化，目标: " << server_ip_ << ":" << server_port_);
}

ChatClient::~ChatClient() {
    disconnect();
}

// ==================== 连接 ====================

bool ChatClient::connect_to_server() {
    sock_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd_ < 0) {
        LOG_ERROR("创建 socket 失败");
        return false;
    }

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port   = htons(server_port_);

    if (inet_pton(AF_INET, server_ip_.c_str(), &server_addr.sin_addr) <= 0) {
        LOG_ERROR("无效的 IP 地址: " << server_ip_);
        return false;
    }

    if (connect(sock_fd_, reinterpret_cast<sockaddr*>(&server_addr),
                sizeof(server_addr)) < 0) {
        LOG_ERROR("连接服务端失败: " << server_ip_ << ":" << server_port_);
        return false;
    }

    LOG_INFO("成功连接到聊天服务器 " << server_ip_ << ":" << server_port_);
    return true;
}

// ==================== 终端原始模式 ====================

bool ChatClient::enable_raw_mode() {
    /**
     * termios 结构体存储终端的所有配置参数，通过以下 API 操作：
     *   tcgetattr(fd, &t) — 读取当前配置
     *   tcsetattr(fd, when, &t) — 写入配置
     *
     * c_lflag（本地标志位）的关键修改：
     *   ~ICANON — 关闭行缓冲模式（canonical mode off）
     *            效果：每次按键立即可读（read() 不等回车）
     *   ~ECHO   — 关闭字符回显
     *            效果：按键不在屏幕上显示（程序自己决定何时显示）
     *
     * c_cc（控制字符）：
     *   VMIN  = 1：read 至少读 1 个字符才返回
     *   VTIME = 0：不等待，立即返回
     *   VMIN=1 + VTIME=0 = 阻塞等待 1 个字符（适合逐字节读取）
     */

    // 在堆上分配 termios，存储原始配置（用于恢复）
    struct termios* orig = new struct termios;
    original_termios_ = orig;

    if (tcgetattr(STDIN_FILENO, orig) < 0) {
        LOG_ERROR("获取终端配置失败，将使用行缓冲模式");
        delete orig;
        original_termios_ = nullptr;
        return false;
    }

    struct termios raw = *orig;  // 复制原始配置

    // 关闭行缓冲、自动回显、信号生成
    // 关闭 ISIG 后 Ctrl+C 变为普通字符 0x03，由程序自己处理
    raw.c_lflag &= ~static_cast<tcflag_t>(ICANON);  // 非行缓冲
    raw.c_lflag &= ~static_cast<tcflag_t>(ECHO);    // 不回显
    raw.c_lflag &= ~static_cast<tcflag_t>(ECHONL);  // 换行也不自动回显
    raw.c_lflag &= ~static_cast<tcflag_t>(ISIG);    // Ctrl+C/Z 不产生信号

    // 单字符阻塞读取
    raw.c_cc[VMIN]  = 1;   // 最少读 1 字符
    raw.c_cc[VTIME] = 0;   // 不等待

    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) < 0) {
        LOG_ERROR("设置终端原始模式失败");
        delete orig;
        original_termios_ = nullptr;
        return false;
    }

    return true;
}

void ChatClient::restore_terminal() {
    if (original_termios_ != nullptr) {
        struct termios* orig = static_cast<struct termios*>(original_termios_);
        tcsetattr(STDIN_FILENO, TCSANOW, orig);
        delete orig;
        original_termios_ = nullptr;
    }
}

// ==================== 界面重绘 ====================

void ChatClient::redraw_input() {
    /**
     * 重绘当前输入行：
     *   \r      — 光标回到行首
     *   \033[K  — ANSI 转义码：清除光标到行尾的所有内容
     *   "> "    — 提示符
     *   input_buffer_ — 用户已输入但未发送的内容
     *
     * \033[K (EL, Erase Line) 相比空格清行的优势：
     *   不会产生额外的空行，不受终端宽度限制
     */
    std::cout << "\r\033[K"
              << "> " << input_buffer_ << std::flush;
}

// ==================== 接收线程 ====================

void ChatClient::receive_loop() {
    while (running_) {
        // --- 步骤1：读 4 字节包头 ---
        char header[HEADER_LEN];
        if (!recv_all(sock_fd_, header, HEADER_LEN)) {
            std::cout << "\r[系统] 与服务端的连接已断开" << std::endl;
            running_ = false;
            break;
        }

        // --- 步骤2：解析包体长度 ---
        uint32_t net_len;
        memcpy(&net_len, header, HEADER_LEN);
        uint32_t body_len = ntohl(net_len);

        if (body_len > BUFFER_SIZE * 10) {
            LOG_ERROR("收到异常数据包，长度=" << body_len);
            running_ = false;
            break;
        }

        // --- 步骤3：读包体 ---
        std::vector<char> body_buffer(body_len);
        if (!recv_all(sock_fd_, body_buffer.data(), body_len)) {
            std::cout << "\r[系统] 与服务端的连接已断开" << std::endl;
            running_ = false;
            break;
        }

        // --- 步骤4：解码 ---
        std::string frame_data(header, HEADER_LEN);
        frame_data.append(body_buffer.data(), body_len);
        Packet packet = Protocol::decode(frame_data);

        // --- 步骤5：按消息类型分发 ---
        switch (packet.type) {
            case MessageType::MSG_PING:
                // 收到服务端 PING → 立即回复 PONG（心跳响应）
                {
                    Packet pong(MessageType::MSG_PONG, "", "");
                    std::string pong_frame = Protocol::encode(pong);
                    send_all(sock_fd_, pong_frame.data(), pong_frame.length());
                }
                // PING/PONG 不显示，continue 跳过打印和重绘
                continue;

            case MessageType::MSG_PONG:
                // PONG 是给服务端看的，客户端无需处理
                continue;

            case MessageType::MSG_SYSTEM:
                {
                    std::string display = "[系统] " + packet.content;
                    std::cout << "\r\033[K" << display << std::endl;
                }
                break;

            case MessageType::MSG_NORMAL:
                {
                    std::string nick = packet.nickname.empty() ? "匿名" : packet.nickname;
                    std::cout << "\r\033[K" << "[" << nick << "]: " << packet.content << std::endl;
                }
                break;

            default:
                break;
        }

        // 收到消息后重绘输入行（恢复用户正在输入的内容）
        redraw_input();
    }
}

// ==================== 主聊天循环（原始模式） ====================

void ChatClient::start_chat() {
    running_ = true;

    // --- 注册信号处理（安全网：即使原始模式下意外收到 kill 信号也能恢复终端） ---
    g_client_for_signal = this;
    signal(SIGINT, client_signal_handler);
    signal(SIGTERM, client_signal_handler);

    // --- 进入终端原始模式 ---
    enable_raw_mode();  // 即使失败也继续（退化为行缓冲模式）

    // ==================== 昵称输入阶段 ====================
    // 如果没有预设昵称（或仍是默认值"匿名"），在原始模式下输入
    // 这样昵称输入也能享受 UTF-8 安全退格
    if (nickname_ == "匿名" || nickname_.empty()) {
        std::cout << "请输入你的昵称: " << std::flush;
        input_buffer_.clear();
        char ch;
        while (running_) {
            int n = read(STDIN_FILENO, &ch, 1);
            if (n <= 0) continue;

            if (ch == '\n' || ch == '\r') {
                if (!input_buffer_.empty()) {
                    nickname_ = input_buffer_;
                }
                break;  // 昵称输入完成
            }
            // 退格（复用主循环同样的 UTF-8 安全逻辑）
            else if (ch == 0x7F || ch == 0x08) {
                if (!input_buffer_.empty()) {
                    int bytes_to_del = 0;
                    int idx = static_cast<int>(input_buffer_.size()) - 1;
                    while (idx >= 0) {
                        unsigned char c = static_cast<unsigned char>(input_buffer_[idx]);
                        bytes_to_del++;
                        if ((c & 0xC0) != 0x80) break;
                        idx--;
                    }
                    input_buffer_.erase(input_buffer_.size() - bytes_to_del, bytes_to_del);
                    // 昵称阶段不用 redraw_input（它输出 "> " 前缀），直接清行重打
                    std::cout << "\r\033[K"
                              << "请输入你的昵称: " << input_buffer_ << std::flush;
                }
            }
            // Ctrl+C 退出
            else if (ch == 0x03 || ch == 0x04) {
                std::cout << std::endl;
                running_ = false;
                break;
            }
            // 可打印 ASCII + UTF-8 字节
            else if (ch >= 0x20 || static_cast<unsigned char>(ch) >= 0x80) {
                input_buffer_.push_back(ch);
                std::cout << ch << std::flush;
            }
        }

        if (!running_) {
            restore_terminal();
            return;
        }

        if (nickname_.empty()) {
            nickname_ = "匿名";
        }
        std::cout << std::endl;  // 昵称输入完成，换行
    }

    // --- 启动接收线程 ---
    std::thread recv_thread(&ChatClient::receive_loop, this);

    // --- 打印欢迎信息 ---
    std::cout << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "  欢迎来到聊天室，[" << nickname_ << "]！" << std::endl;
    std::cout << "  输入消息后回车发送，/quit 或 Ctrl+C 退出" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;
    redraw_input();

    // --- 主循环：逐字节读取键盘输入 ---
    input_buffer_.clear();
    char ch;

    while (running_) {
        /**
         * read(STDIN_FILENO, &ch, 1) — 从标准输入读 1 个字节
         *
         * 在原始模式下：
         *   - 每次按键立即返回（不等回车）
         *   - 包括退格、方向键等特殊键
         *   - 没有自动回显（程序自己控制）
         *
         * 和 cin.getline() 的区别：
         *   - cin.getline 在行缓冲模式下工作，回车之前什么也读不到
         *   - read + 原始模式：每个按键都是独立的事件
         */
        int n = read(STDIN_FILENO, &ch, 1);
        if (n <= 0) {
            continue;  // 读取失败或 EOF，继续尝试
        }

        // ========== 回车键（\n 或 \r） ==========
        if (ch == '\n' || ch == '\r') {
            /**
             * 注意：终端可能发送 \n (LF) 或 \r (CR) 或 \r\n (CRLF)
             * 这里统一按回车处理
             * 同时跳过紧跟 \r 之后的 \n（处理 CRLF 情况）
             * 但这需要非阻塞读下一字节... 简化处理：\r 后忽略紧接的 \n
             */
            // 跳过空消息
            if (!input_buffer_.empty()) {
                // 检查退出命令
                if (input_buffer_ == "/quit") {
                    std::cout << std::endl << "[系统] 正在退出聊天室..." << std::endl;
                    running_ = false;
                    break;
                }

                // 先在屏幕上换行（消息发出后当前行就结束了）
                std::cout << std::endl;

                // 编码并发送
                Packet pkt(MessageType::MSG_NORMAL, nickname_, input_buffer_);
                std::string frame = Protocol::encode(pkt);
                if (!send_all(sock_fd_, frame.data(), frame.length())) {
                    std::cout << "[系统] 发送失败，连接可能已断开" << std::endl;
                    running_ = false;
                    break;
                }

                input_buffer_.clear();
            }
            redraw_input();
        }
        // ========== 退格键（Backspace = 0x7F 或 Ctrl+H = 0x08） ==========
        else if (ch == 0x7F || ch == 0x08) {
            if (!input_buffer_.empty()) {
                /**
                 * UTF-8 安全退格：
                 *
                 * UTF-8 编码规则：
                 *   1字节(ASCII): 0xxxxxxx                          (0x00-0x7F)
                 *   后续字节:      10xxxxxx                         (0x80-0xBF)
                 *   2字节起始:     110xxxxx 10xxxxxx                (0xC0-0xDF)
                 *   3字节起始:     1110xxxx 10xxxxxx 10xxxxxx       (0xE0-0xEF, 中文等)
                 *   4字节起始:     11110xxx 10xxxxxx 10xxxxxx 10xxxxxx (0xF0-0xF7)
                 *
                 * 中文一个字 = 3字节，之前逐字节删要按3次退格。
                 * 修复：从末尾向前扫描，找到完整 UTF-8 字符的起始字节，
                 *       一次性删除整个字符的所有字节，然后整行重绘。
                 *
                 * 判断方法：字节 & 0xC0 == 0x80 → 是后续字节，继续向前找起始字节
                 */
                int bytes_to_delete = 0;
                int idx = static_cast<int>(input_buffer_.size()) - 1;
                while (idx >= 0) {
                    unsigned char last = static_cast<unsigned char>(input_buffer_[idx]);
                    bytes_to_delete++;
                    // (last & 0xC0) == 0x80 表示这是 UTF-8 后续字节（10xxxxxx）
                    // 不是后续字节 → 找到了字符的起始字节，停止
                    if ((last & 0xC0) != 0x80) {
                        break;
                    }
                    idx--;
                }

                // 从缓冲区删除整个字符的所有字节
                input_buffer_.erase(
                    input_buffer_.size() - bytes_to_delete,
                    bytes_to_delete
                );

                // 整行重绘（最简单正确的屏幕擦除方式，避免列宽计算问题）
                redraw_input();
            }
        }
        // ========== Ctrl+C（0x03） ==========
        else if (ch == 0x03) {
            std::cout << "\r[系统] 正在退出聊天室..." << std::endl;
            running_ = false;
            break;
        }
        // ========== Ctrl+D（0x04，EOF） ==========
        else if (ch == 0x04) {
            std::cout << "\r[系统] 收到 EOF，正在退出..." << std::endl;
            running_ = false;
            break;
        }
        // ========== 普通可打印字符 ==========
        else if (ch >= 0x20 && ch <= 0x7E) {
            /**
             * ASCII 可打印字符范围：0x20 (空格) ~ 0x7E (~)
             * 包括字母、数字、标点、空格
             *
             * 注意：中文等多字节 UTF-8 字符会拆成多个字节，
             * 每个字节都在 0x80-0xFF 范围（不在 ASCII 可打印范围）
             * 当前简单处理：所有非控制字符都加入 buffer
             */
            input_buffer_.push_back(ch);
            std::cout << ch << std::flush;  // 回显到屏幕
        }
        // ========== 其他字符（包括 UTF-8 多字节字符的后续字节） ==========
        else if (static_cast<unsigned char>(ch) >= 0x80) {
            // UTF-8 多字节字符（中文等）：全部接收并回显
            input_buffer_.push_back(ch);
            std::cout << ch << std::flush;
        }
        // 其余控制字符（Tab、Esc、方向键等）暂不处理，忽略
    }

    // ==================== 退出清理 ====================
    // 恢复终端设置（必须在退出前做，否则终端状态混乱）
    restore_terminal();

    // 关闭 socket 的读写，让接收线程的 recv 立即返回
    if (sock_fd_ >= 0) {
        shutdown(sock_fd_, SHUT_RDWR);
    }

    // 等待接收线程退出
    if (recv_thread.joinable()) {
        recv_thread.join();
    }

    g_client_for_signal = nullptr;  // 清除全局指针
    std::cout << std::endl;
}

// ==================== 断开连接 ====================

void ChatClient::disconnect() {
    running_ = false;
    restore_terminal();
    if (sock_fd_ >= 0) {
        shutdown(sock_fd_, SHUT_RDWR);
        close(sock_fd_);
        sock_fd_ = -1;
        LOG_INFO("已断开连接");
    }
}
