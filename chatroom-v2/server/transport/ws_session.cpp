/**
 * @file ws_session.cpp
 * @brief WebSocket 客户端会话实现
 */


#include "transport/ws_session.h"
#include "protocol/json_codec.h"
#include <unistd.h>
#include <sys/socket.h>
#include <spdlog/spdlog.h>
#include <cstring>

WsSession::WsSession(int client_fd):sock_fd_(client_fd){
    spdlog::debug("WsSession创建fd={}",client_fd);
}

WsSession::~WsSession(){
    close();
}

int WsSession::fd()const{
    return sock_fd_;
}

int WsSession::user_id()const{
    return user_id_;
}

void WsSession::set_user_id(int id){
    user_id_ = id;
}

void WsSession::on_readable(){
    char buffer[4096];
    int n = recv(sock_fd_,buffer,sizeof(buffer),0);

    if(n<=0){
        spdlog::info("WsSession fd={}: 断开",sock_fd_);
        if(on_message_){
            Message disconnect_msg;
            disconnect_msg.type = MsgType::SYSTEM_NOTIFY;
            disconnect_msg.content = "disconnected";
            on_message_(shared_from_this(),disconnect_msg);
        }
        return;
    }

    // 追加到接受缓冲区
    recv_buffer_.append(buffer,n);

    // 循环解析WS帧（可能一次收到多个帧）
    while (!recv_buffer_.empty())
    {
        WsFrame frame;
        int consumed = WsFrameCodec::parse_frame(recv_buffer_,frame);

        if(consumed <= 0){
            // 数据不够一个完整帧，等下次recv
            break;
        }

        // 从缓冲区移除已解析的数据
        recv_buffer_.erase(0,consumed);

        // 按opcode 分发
        switch(frame.opcode){
            case WsOpcode::TEXT:{
                Message msg = JsonCodec::decode(frame.payload);
                spdlog::debug("WsSession fd={}: 收到JSON type=0x{:02x}({})",sock_fd_,static_cast<uint8_t>(msg.type),msg_type_name(msg.type));
                if(on_message_){
                    on_message_(shared_from_this(),msg);
                }
                break;
            }
            case WsOpcode::PING:{
                //浏览器发来的心跳，回复PONG
                std::string pong = WsFrameCodec::make_frame("",WsOpcode::PONG);
                ::send(sock_fd_,pong.data(),pong.length(),0);
                break;
            }
            case WsOpcode::CLOSE:{
                spdlog::info("WsSession fd={}: 收到CLOSE帧",sock_fd_);
                close();
                return;
            }
            default:
                break;
        }
    }
    
}

void WsSession::send_message(const Message& msg){
    // 第1步：Message -> JSON字符串
    std::string json = JsonCodec::encode(msg);
    // 第2步：JSON字符串 -> WS帧
    std::string frame = WsFrameCodec::make_frame(json,WsOpcode::TEXT);
    // 第3步：发送
    ::send(sock_fd_,frame.data(),frame.length(),0);
}

void WsSession::close(){
    if(sock_fd_ >= 0){
        spdlog::debug("WsSession fd={}: 关闭连接",sock_fd_);
    }
    ::close(sock_fd_);
    sock_fd_ = -1;
}
