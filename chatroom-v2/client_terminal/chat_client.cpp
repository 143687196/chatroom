/**
 * @file chat_client.cpp
 * @brief v2.0终端客户端实现
 * 
 * 接收线程：
 *  和v1.0一样收发分离——子线程持续recv -> recv_all读完整帧 ->
 *  BinaryCodec::decode -> 存入responses_队列（通知主线程）或直接打印
 * 
 * 主线程：
 *  登录阶段：发LOGIN_REQ -> wait_for_response -> 拿到结果
 *  主菜单阶段：读用户输入 -> 构造Message -> 发出去
 */

#include "chat_client.h"
#include "protocol/binary_codec.h"
#include <iostream>
#include <sstream>
#include <unistd.h>
#include <arpa/inet.h>
#include <chrono>
#include <spdlog/spdlog.h>
#include <nlohmann/json.hpp>

// ===================== 构造/析构 ===========================

ChatClient::ChatClient(const std::string& server_ip, int port)
    :server_ip_(server_ip),server_port_(port),sock_fd_(-1),running_(false){
}

ChatClient::~ChatClient(){
    disconnect();
}


// ====================== 连接 ======================

bool ChatClient::connect_to_server(){
    sock_fd_ = socket(AF_INET,SOCK_STREAM,0);
    if(sock_fd_< 0)return false;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(server_port_);
    inet_pton(AF_INET,server_ip_.c_str(),&addr.sin_addr);

    if(connect(sock_fd_,(sockaddr*)&addr,sizeof(addr)) < 0){
        std::cerr << "连接服务端失败：" << strerror(errno) << std::endl;
        return false;
    }
    std::cout << "已连接到" << server_ip_ << ":" << server_port_ << std::endl;
    return true;
}

// ===================== 登录 =======================

bool ChatClient::do_login(){
    std::string account,password;
    std::cout << "账号：";
    std::cin >>account;
    std::cout << "密码：";
    std::cin >> password;

    Message req;
    req.type        = MsgType::LOGIN_REQ;
    req.extra       = account+":"+password;
    req.request_id  = 1001;
    send_message(req);

    Message resp = wait_for_response(1001);
    if(resp.type == MsgType::LOGIN_RESP && resp.extra.substr(0,2) == "ok"){
        //解析：ok:account:nickname
        auto first  = resp.extra.find(":");
        auto second = resp.extra.find(":",first+1);
        account_    = resp.extra.substr(first + 1, second - first - 1);
        nickname_   = resp.extra.substr(second + 1);
        user_id_    = 0;    //客户端不需要user_id(服务端通过session绑定)
        std::cout << "登陆成功!🤗欢迎 " << nickname_ << "(" << account_ <<")"<<std::endl;
        return true;
    }else{
        std::cout << "登录失败：" << resp.extra << std::endl;
        return false;
    }
}

bool ChatClient::do_register(){
    std::string password,nickname;
    std::cout << "设置密码：";
    std::cin >> password;
    std::cout << "设置昵称：";
    std::cin >> nickname;

    Message req;
    req.type       = MsgType::REGISTER_REQ;
    req.extra      = password + ":" + nickname;
    req.request_id = 1002;
    send_message(req);

    Message resp = wait_for_response(1002);
    if (resp.type == MsgType::REGISTER_RESP && resp.extra.substr(0, 2) == "ok") {
        auto colon = resp.extra.find(':');
        account_ = resp.extra.substr(colon + 1);
        nickname_ = nickname;
        std::cout << "注册成功！你的账号是: " << account_ << std::endl;
        std::cout << "请记住这个账号，下次登录使用" << std::endl;
        return true;
    } else {
        std::cout << "注册失败: " << resp.extra << std::endl;
        return false;
    }
}


// ======================= 接收线程 ===========================

void ChatClient::start_receiver(){
    running_ = true;
    recv_thread_ = std::thread(&ChatClient::receive_loop,this);
}

// ======================= 主菜单 ===========================

void ChatClient::main_loop(){
    // 接收线程应在 main.cpp 中通过 start_receiver() 提前启动
    // 如果还没启动（running_=false），这里补启动
    if(!running_){
        start_receiver();
    }

    std::cin.ignore();  //清理掉之前cin >> 残留的换行符

    while(running_){
        std::cout << std::endl;
        std::cout << "========== 主菜单 ==========" << std::endl;
        std::cout << " 1. 私聊   2. 群聊   3. 历史记录" << std::endl;
        std::cout << " 4. 建群   5. 加群   6. 我的群组" << std::endl;
        std::cout << " 7. 群成员 8. 在线用户 9. 广播消息" << std::endl;
        std::cout << " 0. 退出" << std::endl;
        std::cout << "============================" << std::endl;
        std::cout << "> ";

        int choice;
        std::cin >> choice;
        std::cin.ignore();

        switch (choice) {
            case 1: menu_private_chat(); break;
            case 2: menu_group_chat();   break;
            case 3: menu_history();      break;
            case 4: menu_create_group(); break;
            case 5: menu_join_group();   break;
            case 6: menu_list_groups();  break;
            case 7: menu_list_members(); break;
            case 8: menu_online_users(); break;
            case 9: menu_broadcast();    break;
            case 0: running_ = false;    break;
            default: std::cout << "无效选项" << std::endl;
        }
    }

    //清理
    if(sock_fd_ >= 0)shutdown(sock_fd_,SHUT_RDWR);
    if(recv_thread_.joinable())recv_thread_.join();
}

// ================== 接收线程 ===================

void ChatClient::receive_loop(){
    char buf[4096];
    std::string recv_buf;

    while(running_){
        int n = recv(sock_fd_,buf,sizeof(buf),0);
        if(n<=0){
            if(n==0)std::cout<<"\n[系统] 服务器断开连接"<<std::endl;
            running_=false;
            break;
        }

        recv_buf.append(buf,n);

        // 循环解析完整帧
        while(recv_buf.length()>=BINARY_HEADER_LEN){//可能有多个完整帧
            uint32_t net_len;
            memcpy(&net_len, recv_buf.data(), 4);
            uint32_t body_len = ntohl(net_len);
            if (recv_buf.length() < BINARY_HEADER_LEN + body_len) break;//不够一个完整帧

            std::string frame = recv_buf.substr(0, BINARY_HEADER_LEN + body_len);
            recv_buf.erase(0, BINARY_HEADER_LEN + body_len);

            Message msg = BinaryCodec::decode(frame);

            // PING → 立即回复 PONG（心跳响应，不打印不排队）
            if(msg.type == MsgType::PING){
                Message pong;
                pong.type = MsgType::PONG;
                send_message(pong);
                continue;
            }

            // PONG → 服务端收到我们的PONG会更新last_active，客户端不用处理
            if(msg.type == MsgType::PONG){
                continue;
            }

            // 响应类消息（LOGIN_RESP/REGISTER_RESP/HISTORY_RESP）存入队列
            // 推送类消息（CHAT_PRIVATE/CHAT_GROUP/SYSTEM_NOTIFY）直接打印
            if (msg.type == MsgType::LOGIN_RESP || msg.type == MsgType::REGISTER_RESP
                || msg.type == MsgType::HISTORY_RESP || msg.type == MsgType::GROUP_LIST
                || msg.type == MsgType::GROUP_MEMBERS) {
                std::lock_guard<std::mutex> lock(response_mutex_);
                responses_.push_back(msg);
                response_cv_.notify_one();
            } else {
                print_message(msg);
            }
        }
    }
}

Message ChatClient::wait_for_response(int expected_rid){
    std::unique_lock<std::mutex> lock(response_mutex_);
    auto timeout = std::chrono::seconds(5);

    auto start = std::chrono::steady_clock::now();
    while(std::chrono::steady_clock::now() - start < timeout){
        //找匹配request_id的响应
        for(auto it = responses_.begin();it!=responses_.end();it++){
            if(it->request_id == expected_rid){
                Message resp = *it;
                responses_.erase(it);
                return resp;
            }
        }
        //没找到，等通知（最多等500ms）
        response_cv_.wait_for(lock,std::chrono::milliseconds(500));
    }
    return Message{};
}


// =================== 发送消息 =======================

void ChatClient::send_message(const Message& msg){
    std::string frame = BinaryCodec::encode(msg);
    send_all(sock_fd_,frame.data(),frame.length());
}


// =================== 打印消息  =====================

void ChatClient::print_message(const Message& msg){
        switch (msg.type) {
        case MsgType::SYSTEM_NOTIFY:
            std::cout << "[系统] " << msg.content << std::endl;
            break;
        case MsgType::CHAT_PRIVATE:
            std::cout << "[私聊 " << msg.sender_name << "]: " << msg.content << std::endl;
            break;
        case MsgType::CHAT_GROUP:
            std::cout << "[群聊 " << msg.sender_name << "(群" << msg.group_id << ")]: "
                      << msg.content << std::endl;
            break;
        case MsgType::GROUP_LIST: {
            auto j = nlohmann::json::parse(msg.extra.empty() ? "{}" : msg.extra);
            std::cout << "--- 我的群组 ---" << std::endl;
            for (auto& g : j["groups"]) {
                std::cout << "  id=" << g["id"] << " " << g["name"]
                          << " (群主id=" << g["owner_id"] << ")" << std::endl;
            }
            break;
        }
        case MsgType::GROUP_MEMBERS: {
            auto j = nlohmann::json::parse(msg.extra.empty() ? "{}" : msg.extra);
            std::cout << "--- 群成员 (群" << j["group_id"] << ") ---" << std::endl;
            for (auto& m : j["members"]) {
                std::cout << "  " << m["nickname"] << " (id=" << m["user_id"] << ")" << std::endl;
            }
            break;
        }
        default:
            break;
    }
}


// ==================== 菜单功能实现 ==================

void ChatClient::menu_private_chat(){
    int target;
    std::string msg;
    std::cout << "发送给用户ID: ";
    std::cin >> target;
    std::cin.ignore();
    std::cout << "消息：";
    std::getline(std::cin,msg);

    Message req;
    req.type        = MsgType::CHAT_PRIVATE;
    req.receiver_id = target;
    req.content     = msg;
    req.request_id  = rand()%10000;
    send_message(req);
}

void ChatClient::menu_group_chat() {
    int gid;
    std::string msg;
    std::cout << "群ID: ";
    std::cin >> gid;
    std::cin.ignore();
    std::cout << "消息: ";
    std::getline(std::cin, msg);

    Message req;
    req.type       = MsgType::CHAT_GROUP;
    req.group_id   = gid;
    req.content    = msg;
    req.request_id = rand() % 10000;
    send_message(req);
}

void ChatClient::menu_history() {
    int target;
    int is_group;
    std::cout << "查看私聊(0)还是群聊(1): ";
    std::cin >> is_group;
    std::cout << (is_group ? "群ID: " : "对方用户ID: ");
    std::cin >> target;

    nlohmann::json j;
    j["target_id"] = target;
    j["is_group"]  = (is_group != 0);
    j["limit"]     = 20;

    Message req;
    req.type       = MsgType::HISTORY_REQ;
    req.extra      = j.dump();
    req.request_id = rand() % 10000;
    send_message(req);

    Message resp = wait_for_response(req.request_id);
    if (!resp.extra.empty()) {
        auto jr = nlohmann::json::parse(resp.extra);
        std::cout << "--- 历史消息 (" << jr["count"] << " 条) ---" << std::endl;
        for (auto& m : jr["messages"]) {
            std::cout << "[" << m["sender_name"] << "]: " << m["content"]
                      << "  (" << m["time"] << ")" << std::endl;
        }
    }
}

void ChatClient::menu_create_group() {
    std::string name;
    std::cout << "群名称: ";
    std::cin.ignore();
    std::getline(std::cin, name);

    Message req;
    req.type       = MsgType::GROUP_CREATE;
    req.extra      = name;
    req.request_id = rand() % 10000;
    send_message(req);
}

void ChatClient::menu_join_group() {
    int gid;
    std::cout << "群ID: ";
    std::cin >> gid;

    Message req;
    req.type       = MsgType::GROUP_JOIN;
    req.group_id   = gid;
    req.request_id = rand() % 10000;
    send_message(req);
}

void ChatClient::menu_list_groups() {
    Message req;
    req.type       = MsgType::GROUP_LIST;
    req.request_id = rand() % 10000;
    send_message(req);
    wait_for_response(req.request_id);  // 响应在 receive_loop 中直接打印
}

void ChatClient::menu_list_members() {
    int gid;
    std::cout << "群ID: ";
    std::cin >> gid;

    Message req;
    req.type       = MsgType::GROUP_MEMBERS;
    req.group_id   = gid;
    req.request_id = rand() % 10000;
    send_message(req);
    wait_for_response(req.request_id);
}

void ChatClient::menu_online_users() {
    // 查数据库获取在线用户的简单方式：后续可加专门的协议消息
    std::cout << "在线用户列表（可通过群成员列表或私聊目标间接查看）" << std::endl;
    std::cout << "此功能待 Phase 5 后续完善" << std::endl;
}

void ChatClient::menu_broadcast() {
    // 发送一条 group_id=0 的群聊消息（当前没有"全体广播"群，
    // 实际上可以通过建一个"大厅"群来实现广播）
    std::cout << "广播消息（需先有一个群，在群里发消息即为广播）" << std::endl;
    std::cout << "请使用菜单 2（群聊）发送群消息" << std::endl;
}



// ================ 断开连接 ====================

void ChatClient::disconnect(){
    running_ = false;
    if(sock_fd_ >= 0){
        shutdown(sock_fd_,SHUT_RDWR);
        close(sock_fd_);
        sock_fd_ = -1;
    }
    if(recv_thread_.joinable()){
        recv_thread_.join();
    }
}