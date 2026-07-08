/**
 * @file ws_session.h
 * @brief WebSocket客户端会话——浏览器的一个WebSocket连接
 * 
 * 和TcpSession的区别：
 *  - TcpSession收到的数据直接给BinaryCodec解码
 *  - WsSession收到的数据先经过WsFrameCodec解帧，再给JsonCodec解码
 *  - 发送时也要先包WS帧（WsFrameCodec::make_frame）
 * 
 * WebSocket 连接的两个阶段：
 *  1. 握手阶段 (HTTP Upgrade): WsAcceptor 负责完成后，
 *     把已升级的fd传给WsSession
 *  2. 数据阶段：WsSession负责帧的转发
 */

#ifndef CHATROOM_TRANSPORT_WS_SESSION_H_
#define CHATROOM_TRANSPORT_WS_SESSION_H_

#include "transport/isession.h"
#include "protocol/ws_frame.h"
#include <string>

class WsSession:public ISession,
                public std::enable_shared_from_this<WsSession>{
public:
    explicit WsSession(int client_fd);

    ~WsSession();

    // ---- ISession接口 ----
    int fd()const override;
    int user_id()const override;
    void set_user_id(int id)override;
    void on_readable()override;
    void send_message(const Message& msg)override;
    void close()override;

private:
    int sock_fd_;
    std::string recv_buffer_;   //WS帧可能分片到达，需要累积

};

#endif  //CHATROOM_TRANSPORT_WS_SESSION_H_