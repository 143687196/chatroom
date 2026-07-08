/**
 * @file chat_client.h
 * @brief v2.0终端客户端——支持登录/注册/私聊/群聊/历史
 * 
 * 状态机：
 *  DISCONNECTED -> CONNECTED -> LOGGED_IN
 * 
 * 登录后进入主菜单循环：
 *   ┌─────────────────────────┐
 *   │ 1. 发送私聊消息           │
 *   │ 2. 发送群聊消息           │
 *   │ 3. 查看历史记录           │
 *   │ 4. 创建群组              │
 *   │ 5. 加入群组              │
 *   │ 6. 我的群组列表           │
 *   │ 7. 查看群成员             │
 *   │ 8. 在线用户列表           │
 *   │ 0. 退出                  │
 *   └─────────────────────────┘
 */

#ifndef CLIENT_CHAT_CLIENT_H_
#define CLIENT_CHAT_CLIENT_H_

#include "protocol/message.h"
#include "common/config.h"
#include <string>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <vector>

class ChatClient{
public:
    ChatClient(const std::string& server_ip,int port = 8888);
    ~ChatClient();

    // ===== 连接 =====
    bool connect_to_server();

    // ===== 接收线程（连接成功后立即启动，早于登录） =====
    void start_receiver();

    // ===== 认证 =====
    bool do_login();    //提示输入账号密码，发送LOGIN_REQ,等待响应

    bool do_register(); //提示输入密码和昵称，发送REGISTER_REQ

    // ===== 主循环 ======
    void main_loop();   //登录后进入菜单循环

    void disconnect();

    
private:
    // ===== 接收线程 =====
    void receive_loop();    //持续收包->解码->打印
    Message wait_for_response(int expected_request_id); //等待服务器响应

    // ===== 菜单功能 =====
    void menu_private_chat();
    void menu_group_chat();
    void menu_history();
    void menu_create_group();
    void menu_join_group();
    void menu_list_groups();
    void menu_list_members();
    void menu_online_users();
    void menu_broadcast();  //快速广播（兼容v1.0的群聊习惯）


    // ===== 发送消息 =====
    void send_message(const Message& msg);

    // ===== 显示 =====
    void  print_message(const Message& msg);

    std::string server_ip_;
    int         server_port_;
    int         sock_fd_;

    std::atomic<bool> running_;
    std::thread     recv_thread_;

    //登录后填充
    int user_id_ = 0;
    std::string account_;
    std::string nickname_;

    //线程间传递响应
    std::mutex response_mutex_;
    std::condition_variable response_cv_;
    std::vector<Message> responses_;    //收到的响应消息队列


};

#endif //CLIENT_CHAT_CLIENT_H_