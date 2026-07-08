/**
 * @file tcp_session.h
 * @brief TCP客户端会话——终端客户端的一个连接
 * 
 * 职责：
 *  1. 持有socket fd
 *  2. on_readable()时从fd读数据
 *  3. 用BinaryCodec解码二进制帧
 *  4. 解码出Message后调用on_message_回调
 *  5. 提供send_message()用BinaryCodec编码后发出
 * 
 * 生命周期：
 *  TcpAcceptor::accept() -> new TcpSession(fd) -> 注册到epoll
 *  -> 事件循环反复调用on_readable()
 *  -> 客户端断开或出错 -> close() -> 从epoll 移除 -> delete
 */

#ifndef CHATROOM_TRANSPORT_TCP_SESSION_H_
#define CHATROOM_TRANSPORT_TCP_SESSION_H_

#include "transport/isession.h"
#include "protocol/binary_codec.h"
#include <string>

class TcpSession : public ISession,
                   public std::enable_shared_from_this<TcpSession>{

public:
    explicit TcpSession(int client_fd);
    
    ~TcpSession();

    // ---- ISession 接口实现 ----
    int fd() const override;
    int user_id() const override;
    void set_user_id(int id) override;
    void on_readable() override;
    void send_message(const Message& msg) override;
    void close() override;

private:
    int sock_fd_;       /// 客户端socket文件描述符
    std::string recv_buffer_;    /// 接受缓冲区（处理粘包）
};

#endif  //CHATROOM_TRANSPORT_TCP_SESSION_H_