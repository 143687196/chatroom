/**
 * @file message_handler.h
 * @brief 消息分发处理器——transport层和service层之间的“胶水”
 * 
 */


#ifndef CHATROOM_HANDLER_MESSAGE_HANDLER_H_
#define CHATROOM_HANDLER_MESSAGE_HANDLER_H_

#include "transport/isession.h"
#include "transport/tcp_acceptor.h"
#include "transport/ws_acceptor.h"
#include "service/auth_service.h"
#include "service/chat_service.h"
#include "service/group_service.h"
#include "service/friend_service.h"
#include "repository/user_repo.h"
#include <memory>

class MessageHandler{
public:
    MessageHandler (AuthService&auth,
                    ChatService&chat,
                    GroupService&group,
                    FriendService&friend_svc,
                    std::shared_ptr<UserRepo>user_repo,
                    TcpAcceptor&tcp,
                    WsAcceptor&ws);
    /**
     * @brief 处理一条消息
     * 
     * 这是main.cpp中on_message回调的本体
     * 按msg.type分发到对应的service方法
     * 
     * @param session 消息来源连接（用于回复/推送）
     * @param msg 解码后的消息对象
     */
    void handle(std::shared_ptr<ISession>session,const Message&msg);
    
private:
    // ---- 认证 ----
    void handle_login(std::shared_ptr<ISession>session,const Message&msg);
    void handle_register(std::shared_ptr<ISession>session,const Message&msg);

    // ---- 聊天 ----
    void handle_private_chat(std::shared_ptr<ISession>session,const Message&msg);
    void handle_group_chat(std::shared_ptr<ISession>session,const Message&msg);
    void handle_history_req(std::shared_ptr<ISession>session,const Message&msg);

    // ---- 群组 ----
    void handle_group_create(std::shared_ptr<ISession>session,const Message&msg);
    void handle_group_join(std::shared_ptr<ISession>session,const Message&msg);
    void handle_group_leave(std::shared_ptr<ISession>session,const Message&msg);
    void handle_group_list(std::shared_ptr<ISession>session,const Message&msg);
    void handle_group_members(std::shared_ptr<ISession>session,const Message&msg);

    // ---- 好友 (v2.1新增) ----
    void handle_friend_add_req(std::shared_ptr<ISession>session,const Message&msg);
    void handle_friend_accept(std::shared_ptr<ISession>session,const Message&msg);
    void handle_friend_reject(std::shared_ptr<ISession>session,const Message&msg);
    void handle_friend_list(std::shared_ptr<ISession>session,const Message&msg);
    void handle_friend_pending(std::shared_ptr<ISession>session,const Message&msg);
    void handle_online_users(std::shared_ptr<ISession>session,const Message&msg);


    AuthService&    auth_svc_;
    ChatService&    chat_svc_;
    GroupService&   group_svc_;
    FriendService&  friend_svc_;
    std::shared_ptr<UserRepo>   user_repo_;
    TcpAcceptor&    tcp_acceptor_;
    WsAcceptor&     ws_acceptor_;
};


#endif  //CHATROOM_HANDLER_MESSAGE_HANDLER_H_