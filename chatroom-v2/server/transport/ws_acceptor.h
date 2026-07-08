/**
 * @file ws_acceptor.h
 * @brief WebSocket 监听器——accept浏览器WebSocket连接
 * 
 * 和TcpAcceptor的最大区别：
 *  不能直接accept完就用——WebSocket连接需要先完成HTTP Upgrade握手
 * 
 * 握手流程：
 *  1. 浏览器发送HTTP GET /chat请求，带Upgrade:websocket头
 *  2. 服务器解析Sec-WebSocket-Key
 *  3. 计算Sec-WebSocket-Accept = base64(sha1(key+GUID))
 *  4. 回复HTTP 101 Switching Protocols
 *  5. 握手完成，后续数据用WS帧格式
 * 
 * GUID是RFC6455规定的魔数：
 *  "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
 *  这个魔数的作用是确保WebSocket握手不会被普通HTTP服务器误认
 */

#ifndef CHATROOM_TRANSPORT_WS_ACCEPTOR_H_
#define CHATROOM_TRANSPORT_WS_ACCEPTOR_H_

#include "transport/ws_session.h"
#include <unordered_map>
#include <memory>
#include <functional>

class WsAcceptor{
public:
    WsAcceptor(int port);

    /// 启动监听
    bool start();

    /// listen_fd
    int listen_fd()const{
        return listen_fd_;
    }

    /// accept新连接+完成HTTP Upgrade握手
    void on_accept();

    /// 获取/查找/移除session
    std::vector<std::shared_ptr<WsSession>> sessions();
    std::shared_ptr<WsSession>find_by_user(int user_id);
    void remove_session(int fd);

    ///设置消息回调
    void set_message_callback(std::function<void(std::shared_ptr<ISession>,Message)> cb);

private:
    /// 执行WebSocket HTTP Upgrade 握手
    bool handshake(int client_fd);

    int port_;
    int listen_fd_;
    std::unordered_map<int,std::shared_ptr<WsSession>> sessions_;
    std::function<void(std::shared_ptr<ISession>,Message)> message_callback_;
};

#endif  //CHATROOM_TRANSPORT_WS_ACCEPTOR_H_