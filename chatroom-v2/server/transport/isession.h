/**
 * @file isession.h
 * @brief 抽象会话接口——所有连接类型的“共同行为”
 * 
 * 面向接口编程的核心
 *  transport层内部实现TCP和WebSocket两种连接方式
 *  但事件循环和上层（service）只通过ISession接口操作
 *  不需要知道底层到底是TCP还是WebSocket
 * 
 * 接口设计原则（ISP,接口隔离原则）：
 *  只定义所有session必须得行为——读、写、关、获取身份
 * 
 *  具体实现特有的方法（如WebSocket的握手）不放在接口里
 */

#ifndef CHATROOM_TRANSPORT_ISESSION_H_
#define CHATROOM_TRANSPORT_ISESSION_H_

#include "protocol/message.h"
#include <memory>
#include <functional>
#include <string>

class ISession{
public:
    virtual ~ISession() = default;

    // ========== 基础属性 ==========

    /// 返回socket文件描述符（epoll_wait用）
    virtual int fd() const = 0;

    /// 返回绑定的用户ID(未登录时就返回0)
    virtual int user_id() const = 0;

    /// 设置用户ID(登录成功后调用)
    virtual void set_user_id(int id) = 0;

    // ========= IO操作 =============

    /// fd可读时被事件循环调用
    /// 子类实现:读取数据->protocol解码->调用on_message回调
    virtual void on_readable() = 0;

    /// 发送数据（子类负责编码：TcpSession直接发字节，WsSession包WS帧）
    virtual void send_message(const Message&msg) = 0;

    /// 关闭连接
    virtual void close() = 0;

    // ========== 回调 =============

    /// 设置消息到达回调
    /// 当session解析出完整Message后，调用此回调通知上层
    void set_message_callback(
        std::function<void(std::shared_ptr<ISession>,Message)> cb){
            on_message_ = std::move(cb);
        }
    
protected:
    /// 消息到达回调：由子类在解码完成后调用

    std::function<void(std::shared_ptr<ISession>,Message)> on_message_;

    int user_id_ = 0;   //登录后绑定，0=未认证

};

#endif //CHATROOM_TRANSPORT_ISESSION_H_