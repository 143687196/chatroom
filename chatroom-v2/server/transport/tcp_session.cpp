/**
 * @file tcp_session.cpp
 * @brief TCP客户端会话实现
 * 
 * 接收流程（处理TCP粘包）：
 *  1. recv()读尽可能多的数据到recv_buffer_
 *  2. 循环检查recv_buffer_中是否有完整帧：
 *      a. 读4字节包头 -> ntohl -> 包体长度N
 *      b. 如果缓冲区不够N+4字节 -> 跳出循环，等下次recv
 *      c. 提取完整帧 -> 从缓冲区删除
 *      d. BinaryCodec::decode -> 拿到Message
 *      e. 调用on_message_回调（通知service层处理）
 * 
 *  这个"累积+循环解析"的模式在v1.0 Phase 4 已经用过
 *  区别是v1.0服务端自己处理消息，v2.0交给回调函数
 */

#include "transport/tcp_session.h"
#include <unistd.h>
#include <sys/socket.h>
#include <spdlog/spdlog.h>
#include <cstring>
#include <arpa/inet.h>

TcpSession::TcpSession(int client_fd):sock_fd_(client_fd){
    spdlog::debug("TcpSession 创建 fd={}",client_fd);
}

TcpSession::~TcpSession(){
    close();
}

// ---- 基础属性 ----

int TcpSession::fd()const{
    return sock_fd_;
}

int TcpSession::user_id()const{
    return user_id_;
}

void TcpSession::set_user_id(int id){
    user_id_ =id;
}

// ---- 读事件处理 ----

void TcpSession::on_readable(){
    //第1步：读数据
    char buffer[4096];
    int n = recv(sock_fd_,buffer,sizeof(buffer),0);

    if(n<=0){
        if(n==0){
            spdlog::info("TcpSession fd={}: 客户端正常断开",sock_fd_);
        }else{
            spdlog::error("TcpSession fd={}: recv失败:{}",sock_fd_,strerror(errno));
        }
        // 通知上层：断开连接（发送一条空Message作为断开信号）
        if(on_message_){
            Message disconnect_msg;
            disconnect_msg.type = MsgType::SYSTEM_NOTIFY;
            disconnect_msg.content = "disconnected";
            on_message_(shared_from_this(),disconnect_msg);
        }
        return;
    }

    //追加到接受缓冲区
    recv_buffer_.append(buffer,n);

    //第2步：循环解析缓冲区中的完整帧
    while(recv_buffer_.length() >= BINARY_HEADER_LEN){
        //读包头:4字节 -> 包体长度
        uint32_t net_len;
        memcpy(&net_len,recv_buffer_.data(),4);
        uint32_t body_len = ntohl(net_len);

        //安全检查
        if(body_len > 1024*100){    //单包最大100KB
            spdlog::error("TcpSession fd={}: 包体长度异常({}字节),断开",sock_fd_,body_len);
            close();
            return;
        }
        size_t total_len = BINARY_HEADER_LEN +body_len;

        //缓冲区数据不够 -> 等下次recv
        if(recv_buffer_.length() < total_len){
            break;
        }

        //提取完整帧
        std::string frame = recv_buffer_.substr(0,total_len);
        recv_buffer_.erase(0,total_len);

        //解码
        Message msg = BinaryCodec::decode(frame);

        spdlog::debug("TcpSession fd={}: 收到消息type=0x{:02x}({})",sock_fd_,static_cast<uint8_t>(msg.type),msg_type_name(msg.type));

        //回调：通知上层处理
        if(on_message_){
            on_message_(shared_from_this(),msg);
        }
    }
}

// ---- 发送 ----

void TcpSession::send_message(const Message& msg){
    std::string frame = BinaryCodec::encode(msg);
    send_all(sock_fd_,frame.data(),static_cast<int>(frame.length()));
}

// ---- 关闭 ----

void TcpSession::close(){
    if(sock_fd_ >= 0){
        spdlog::debug("TcpSession fd={}: 关闭连接",sock_fd_);
        ::close(sock_fd_);
        sock_fd_ = -1;
    }
}