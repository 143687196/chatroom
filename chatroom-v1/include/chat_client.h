/**
 * @file chat_client.h
 * @brief 阶段3：协议版群聊客户端（协议 + 终端原始模式）
 *
 * 相比阶段2的变化：
 *   1. 添加昵称字段
 *   2. 使用 Protocol encode/decode 收发消息
 *   3. 终端原始模式（termios）：逐字节捕获键盘输入，解决"收到消息打断输入"的问题
 *
 * 终端原始模式原理（核心知识点）：
 *
 *   默认行缓冲模式（canonical mode）：
 *     键盘 → 终端驱动缓冲区 → 驱动处理退格/回显 → 回车时一次性交给 cin
 *     问题：你打的字在驱动缓冲区里，程序看不见，收到消息时无法恢复显示
 *
 *   原始模式（raw mode）：
 *     键盘 → 程序逐字节读取
 *     程序自己：维护输入 buffer、处理退格、回显字符、收到消息时清行重绘
 *     好处：程序完全控制终端显示，可以实现"消息到达时完美重绘输入内容"
 *
 *  termios 关键配置：
 *   - ICANON off：关闭行缓冲（每次按键立即可读，不等回车）
 *   - ECHO off   ：关闭自动回显（程序自己决定什么时候显示字符）
 *   - 保存原始配置，退出时恢复（避免终端状态混乱）
 */

#ifndef CHATROOM_CHAT_CLIENT_H_
#define CHATROOM_CHAT_CLIENT_H_

#include "common.h"
#include <thread>
#include <atomic>

class ChatClient {
public:
    ChatClient(const std::string& server_ip, int server_port = SERVER_PORT);
    ~ChatClient();

    /// 连接服务端
    bool connect_to_server();

    /// 设置昵称
    void set_nickname(const std::string& name) { nickname_ = name; }

    /// 恢复终端为原始配置（公开，供信号处理函数调用）
    void restore_terminal();

    /**
     * @brief 开始聊天
     *
     * 流程：
     *   1. 进入终端原始模式
     *   2. 启动接收线程（协议帧解码 + 显示）
     *   3. 主线程逐字节读取键盘输入
     *      - 普通字符 → 追加到 input_buffer，回显
     *      - 退格     → pop_back，屏幕擦除
     *      - 回车     → 编码协议帧 → send_all 发送
     *      - Ctrl+C   → 退出
     *   4. 退出时恢复终端模式
     */
    void start_chat();

    /// 断开连接
    void disconnect();

private:
    /**
     * @brief 接收线程函数
     *
     * 使用 recv_all + Protocol::decode 读取完整数据包，
     * 按消息类型格式化后输出到终端。
     * 输出时先清空当前行（防止覆盖用户正在输入的内容），
     * 打印消息后再重绘输入提示符和已输入的内容。
     */
    void receive_loop();

    /**
     * @brief 重绘输入行
     *
     * 用于收到消息后恢复显示用户正在输入的内容。
     * 输出：\r + 空格清行 + \r + "> " + 当前 input_buffer
     */
    void redraw_input();

    /**
     * @brief 进入终端原始模式
     *
     * 关闭行缓冲和自动回显，保存原始 termios 配置。
     * @return true 成功, false 失败（失败时仍可用行缓冲模式）
     */
    bool enable_raw_mode();

    std::string server_ip_;     ///< 服务端 IP
    int         server_port_;   ///< 服务端端口
    int         sock_fd_;       ///< socket fd
    std::string nickname_;      ///< 用户昵称

    std::atomic<bool> running_; ///< 运行状态

    // ========== 终端原始模式相关 ==========
    std::string input_buffer_;  ///< 当前行的输入内容（程序自己维护）
    void*        original_termios_;  ///< 原始终端配置（用 void* 避免头文件依赖）
};

#endif  // CHATROOM_CHAT_CLIENT_H_
