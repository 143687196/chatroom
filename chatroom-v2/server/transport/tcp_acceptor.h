/**
 * @file tcp_acceptor.h
 * @brief TCP监听器——accept终端客户端连接
 * 
 * 职责：
 *  1. 创建监听socket -> bind -> listen
 *  2. 把listen_fd注册到epoll
 *  3. listen_fd可读时accept新连接
 *  4. 为每个新连接创建TcpSession
 *  5. 把TcpSession的fd注册到epoll
 * 
 * 和v1.0 TcpServer的区别：
 *  v1.0: accept 后创建thread -> datach (多线程模式)
 *  v2.0: accept 后创建TcpSession -> 注册到epoll（事件驱动模式）
 * 
 *  这是v1.0 Phase4 的核心架构，v2.0完整保留并模块化
 * 
 * 注意：TcpAcceptor不负责epoll事件循环本身——事件循环在main.cpp中
 * TcpAcceptor只提供：
 *  - listen_fd() -> 让main主责到epoll
 *  - on_acceptor() -> main在listen_fd 可读时调用
 *  - sessions() -> main在心跳检查时遍历所有连接
 */

#ifndef CHATROOM_TRANSPORT_TCP_ACCEPTOR_H_
#define CHATROOM_TRANSPORT_TCP_ACCEPTOR_H_

#include "transport/tcp_session.h"
#include <vector>
#include <memory>
#include <functional>

class TcpAcceptor{
public:
    TcpAcceptor(int port);

    /// 启动监听（socket -> bind -> listen）
    bool start();

    /// listen_fd（给事件循环注册到epoll）
    int listen_fd()const{
        return listen_fd_;
    }

    /// accept 新连接（listen_fd 可读时被事件循环调用）
    void on_accept();

    /// 获取所有活跃session(心跳检查和广播用)
    std::vector<std::shared_ptr<TcpSession>> sessions();

    /// 根据user_id 查找session（私聊推送用）
    std::shared_ptr<TcpSession> find_by_user(int user_id);

    /// 移除已断开的session(由事件循环在检测到断开后调用)
    void remove_session(int fd);

    /// 设置消息回调：当任何session解析出Message时调用
    void set_message_callback(std::function<void(std::shared_ptr<ISession>,Message)> cb);
    
    
private:
    int port_;
    int listen_fd_;

    /// 所有活跃连接：fd -> session
    std::unordered_map<int,std::shared_ptr<TcpSession>> sessions_;

    /// 消息回调（传递给每个新创建的TcpSession）
    std::function<void(std::shared_ptr<ISession>,Message)> message_callback_;
};


#endif //CHATROOM_TRANSPORT_TCP_ACCEPTOR_H_