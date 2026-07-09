/**
 * @file message_handler.cpp
 * @brief 消息分发处理器实现
 * 
 * 这个文件包含了所有消息类型的业务处理逻辑
 * 每个case原本在main.cpp的on_message lambda中
 * 现在各自独立成一个私有方法
 */

#include "handler/message_handler.h"
#include <spdlog/spdlog.h>
#include <nlohmann/json.hpp>

MessageHandler::MessageHandler(AuthService& auth,
                               ChatService& chat,
                               GroupService& group,
                               FriendService& friend_svc,
                               std::shared_ptr<UserRepo> user_repo,
                               TcpAcceptor& tcp,
                               WsAcceptor& ws)
    : auth_svc_(auth), chat_svc_(chat), group_svc_(group),
      friend_svc_(friend_svc),
      user_repo_(user_repo), tcp_acceptor_(tcp), ws_acceptor_(ws) {
}

// ==================== 总入口 ======================

void MessageHandler::handle(std::shared_ptr<ISession>session,const Message& msg){
    // ---- 断开信号 ----
    if(msg.type == MsgType::SYSTEM_NOTIFY &&msg.content == "disconnected"){
        if(session->user_id()>0){
            user_repo_->update_status(session->user_id(),0);
            spdlog::info("用户{}断开连接",session->user_id());
        }
        tcp_acceptor_.remove_session(session->fd());
        ws_acceptor_.remove_session(session->fd());
        return;
    }

    // ---- 按类型分发 ----
    switch (msg.type) {
        case MsgType::LOGIN_REQ:       handle_login(session, msg);        break;
        case MsgType::REGISTER_REQ:    handle_register(session, msg);     break;
        case MsgType::CHAT_PRIVATE:    handle_private_chat(session, msg); break;
        case MsgType::CHAT_GROUP:      handle_group_chat(session, msg);   break;
        case MsgType::HISTORY_REQ:     handle_history_req(session, msg);  break;
        case MsgType::GROUP_CREATE:    handle_group_create(session, msg); break;
        case MsgType::GROUP_JOIN:      handle_group_join(session, msg);   break;
        case MsgType::GROUP_LEAVE:     handle_group_leave(session, msg);  break;
        case MsgType::GROUP_LIST:      handle_group_list(session, msg);   break;
        case MsgType::GROUP_MEMBERS:   handle_group_members(session, msg); break;
        case MsgType::FRIEND_ADD_REQ:  handle_friend_add_req(session, msg); break;
        case MsgType::FRIEND_ACCEPT:   handle_friend_accept(session, msg); break;
        case MsgType::FRIEND_REJECT:   handle_friend_reject(session, msg); break;
        case MsgType::FRIEND_LIST:     handle_friend_list(session, msg); break;
        case MsgType::FRIEND_PENDING:  handle_friend_pending(session, msg); break;
        case MsgType::ONLINE_USERS:    handle_online_users(session, msg); break;
        case MsgType::PONG:            /* 心跳，活跃时间在事件循环中更新 */ break;
        default:
            spdlog::debug("未处理的消息类型: 0x{:02x}({})", static_cast<uint8_t>(msg.type), msg_type_name(msg.type));
            break;
    }
}


// ===================== 认证 =====================

void MessageHandler::handle_login(std::shared_ptr<ISession> session, const Message& msg){
    auto colon = msg.extra.find(':');
    if (colon == std::string::npos) {
        Message resp;
        resp.type = MsgType::LOGIN_RESP;
        resp.extra = "fail:格式错误（应为 account:password）";
        resp.request_id = msg.request_id;
        session->send_message(resp);
        return;
    }
    std::string account  = msg.extra.substr(0, colon);
    std::string password = msg.extra.substr(colon + 1);

    auto result = auth_svc_.login(account, password);

    Message resp;
    resp.type       = MsgType::LOGIN_RESP;
    resp.extra      = result.message;
    resp.request_id = msg.request_id;

    if (result.ok) {
        session->set_user_id(result.user_id);

        // 通知所有好友：我上线了
        auto my_friends = friend_svc_.get_friends(result.user_id);
        for (auto& f : my_friends) {
            auto tcp_sess = tcp_acceptor_.find_by_user(f.user_id);
            auto ws_sess  = ws_acceptor_.find_by_user(f.user_id);
            if (tcp_sess || ws_sess) {
                Message notify;
                notify.type = MsgType::SYSTEM_NOTIFY;
                notify.content = "好友 " + result.nickname + " 上线了";
                if (tcp_sess) tcp_sess->send_message(notify);
                if (ws_sess)  ws_sess->send_message(notify);
            }
        }
    }

    session->send_message(resp);
}

void MessageHandler::handle_register(std::shared_ptr<ISession> session, const Message& msg) {
    auto colon = msg.extra.find(':');
    if (colon == std::string::npos) {
        Message resp;
        resp.type = MsgType::REGISTER_RESP;
        resp.extra = "fail:格式错误（应为 password:nickname）";
        resp.request_id = msg.request_id;
        session->send_message(resp);
        return;
    }
    std::string password = msg.extra.substr(0, colon);
    std::string nickname = msg.extra.substr(colon + 1);

    auto result = auth_svc_.register_user(password, nickname);

    Message resp;
    resp.type       = MsgType::REGISTER_RESP;
    resp.extra      = result.message;
    resp.request_id = msg.request_id;
    session->send_message(resp);
}


// ==================== 聊天 ====================

void MessageHandler::handle_private_chat(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err;
        err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录";
        session->send_message(err);
        return;
    }

    auto result = chat_svc_.send_private(session->user_id(), msg.receiver_id, msg.content);

    if (result.ok) {
        // 推送在线接收者
        Message push;
        push.type        = MsgType::CHAT_PRIVATE;
        push.sender_id   = session->user_id();
        push.sender_name = result.record.sender_nickname;
        push.content     = msg.content;
        push.request_id  = msg.request_id;

        auto tcp_sess = tcp_acceptor_.find_by_user(msg.receiver_id);
        auto ws_sess  = ws_acceptor_.find_by_user(msg.receiver_id);
        if (tcp_sess) tcp_sess->send_message(push);
        if (ws_sess)  ws_sess->send_message(push);

        // 给发送者回确认
        Message ack;
        ack.type = MsgType::SYSTEM_NOTIFY;
        ack.content = "私聊消息已发送";
        ack.request_id = msg.request_id;
        session->send_message(ack);
    } else {
        Message err;
        err.type    = MsgType::SYSTEM_NOTIFY;
        err.content = result.message;
        session->send_message(err);
    }
}

void MessageHandler::handle_group_chat(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err;
        err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录";
        session->send_message(err);
        return;
    }

    auto result = chat_svc_.send_group(session->user_id(), msg.group_id, msg.content);

    if (result.ok) {
        // 群发给群内所有在线成员
        auto members = group_svc_.list_members(msg.group_id);
        for (auto& member : members.members) {
            if (member.user_id == session->user_id()) continue;

            auto tcp_sess = tcp_acceptor_.find_by_user(member.user_id);
            auto ws_sess  = ws_acceptor_.find_by_user(member.user_id);

            Message push;
            push.type        = MsgType::CHAT_GROUP;
            push.sender_id   = session->user_id();
            push.sender_name = result.record.sender_nickname;
            push.group_id    = msg.group_id;
            push.content     = msg.content;

            if (tcp_sess) tcp_sess->send_message(push);
            if (ws_sess)  ws_sess->send_message(push);
        }

        Message ack;
        ack.type = MsgType::SYSTEM_NOTIFY;
        ack.content = "群聊消息已发送";
        session->send_message(ack);
    } else {
        Message err;
        err.type    = MsgType::SYSTEM_NOTIFY;
        err.content = result.message;
        session->send_message(err);
    }
}

void MessageHandler::handle_history_req(std::shared_ptr<ISession> session, const Message& msg){
    // extra是JSON{"target_id": 2, "is_group": false, "limit": 50}
    try{
        auto j = nlohmann::json::parse(msg.extra.empty() ? "{}" : msg.extra);
        int target_id = j.value("target_id",0);
        bool is_group = j.value("is_group",false);
        int limit     = j.value("limit",50);

        std::vector<MessageRecord> records;
        if(is_group){
            records = chat_svc_.fetch_group_history(target_id,limit).messages;
        }else{
            records = chat_svc_.fetch_private_history(session->user_id(),target_id,limit).messages;
        }

        //打包为JSON返回
        nlohmann::json result_json;
        result_json["count"] = records.size();
        nlohmann::json msgs = nlohmann::json::array();
        for(auto&r : records){
            nlohmann::json item;
            item["sender_id"]   = r.sender_id;
            item["sender_name"] = r.sender_nickname;
            item["content"]     = r.content;
            item["time"]        = r.created_at;
            msgs.push_back(item);
        } 
        result_json["messages"] = msgs;

        Message resp;
        resp.type       = MsgType::HISTORY_RESP;
        resp.extra      = result_json.dump();
        resp.request_id = msg.request_id;
        session->send_message(resp);

    }catch(...){
        Message err;
        err.type    = MsgType::SYSTEM_NOTIFY;
        err.content = "历史记录查询失败：参数格式错误";
        session->send_message(err);
    }
}


// ======================= 群组 =========================
void MessageHandler::handle_group_create(std::shared_ptr<ISession>session,const Message&msg){
    if(session->user_id() == 0){
        Message err; 
        err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; 
        session->send_message(err); 
        return;
    }

    auto result = group_svc_.create_group(msg.extra.empty()?"未命名群组":msg.extra , session->user_id());

    Message resp;
    resp.type       = MsgType::SYSTEM_NOTIFY;
    resp.content    = result.ok?("群组创建成功: id=" + std::to_string(result.group.id)
                                   + " name=" + result.group.name)
                                : ("创建失败: " + result.message);
    resp.receiver_id    = msg.request_id;
    session->send_message(resp);
}

void MessageHandler::handle_group_join(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    auto result = group_svc_.join_group(msg.group_id, session->user_id());

    Message resp;
    resp.type       = MsgType::SYSTEM_NOTIFY;
    resp.content    = result.ok ? "成功加入群组" : ("加入失败: " + result.message);
    resp.request_id = msg.request_id;
    session->send_message(resp);
}

void MessageHandler::handle_group_leave(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    auto result = group_svc_.leave_group(msg.group_id, session->user_id());

    Message resp;
    resp.type       = MsgType::SYSTEM_NOTIFY;
    resp.content    = result.ok ? "已离开群组" : ("离开失败: " + result.message);
    resp.request_id = msg.request_id;
    session->send_message(resp);
}

void MessageHandler::handle_group_list(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    auto result = group_svc_.list_my_groups(session->user_id());

    nlohmann::json j;
    j["count"] = result.groups.size();
    nlohmann::json grps = nlohmann::json::array();
    for (auto& g : result.groups) {
        nlohmann::json item;
        item["id"]   = g.id;
        item["name"] = g.name;
        item["owner_id"] = g.owner_id;
        grps.push_back(item);
    }
    j["groups"] = grps;

    Message resp;
    resp.type       = MsgType::GROUP_LIST;
    resp.extra      = j.dump();
    resp.request_id = msg.request_id;
    session->send_message(resp);
}

void MessageHandler::handle_group_members(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    auto result = group_svc_.list_members(msg.group_id);

    nlohmann::json j;
    j["count"]   = result.members.size();
    j["group_id"] = msg.group_id;
    nlohmann::json mems = nlohmann::json::array();
    for (auto& m : result.members) {
        nlohmann::json item;
        item["user_id"]  = m.user_id;
        item["nickname"] = m.nickname;
        mems.push_back(item);
    }
    j["members"] = mems;

    Message resp;
    resp.type       = MsgType::GROUP_MEMBERS;
    resp.extra      = j.dump();
    resp.request_id = msg.request_id;
    session->send_message(resp);
}
// ==================== 好友 (v2.1新增) ====================

void MessageHandler::handle_friend_add_req(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    // 前端传的是账号（extra），需要先查 user_id
    std::string target_account = msg.extra;
    auto target_user = user_repo_->find_by_account(target_account);
    if (!target_user) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "fail:账号 " + target_account + " 不存在"; session->send_message(err); return;
    }

    auto result = friend_svc_.send_request(session->user_id(), target_user->id);

    Message resp;
    resp.type       = MsgType::FRIEND_ADD_RESP;
    resp.extra      = result.ok ? "ok" : ("fail:" + result.message);
    resp.request_id = msg.request_id;
    session->send_message(resp);

    // 推送通知给被请求方：有人想加你为好友
    if (result.ok) {
        auto tcp_sess = tcp_acceptor_.find_by_user(target_user->id);
        auto ws_sess  = ws_acceptor_.find_by_user(target_user->id);
        Message notify;
        notify.type = MsgType::SYSTEM_NOTIFY;
        notify.content = "收到一条好友请求，请点击右侧[好友请求]查看";
        if (tcp_sess) tcp_sess->send_message(notify);
        if (ws_sess)  ws_sess->send_message(notify);
    }
}

void MessageHandler::handle_friend_accept(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    int request_id = 0;
    try { request_id = std::stoi(msg.extra); } catch (...) { request_id = 0; }
    auto result = friend_svc_.accept_request(session->user_id(), request_id);

    Message resp;
    resp.type       = MsgType::SYSTEM_NOTIFY;
    resp.content    = result.message;
    resp.request_id = msg.request_id;
    session->send_message(resp);
}

void MessageHandler::handle_friend_reject(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    int request_id = 0;
    try { request_id = std::stoi(msg.extra); } catch (...) { request_id = 0; }
    auto result = friend_svc_.reject_request(session->user_id(), request_id);

    Message resp;
    resp.type       = MsgType::SYSTEM_NOTIFY;
    resp.content    = result.message;
    resp.request_id = msg.request_id;
    session->send_message(resp);
}

void MessageHandler::handle_friend_list(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    auto list = friend_svc_.get_friends(session->user_id());

    nlohmann::json j;
    j["count"] = list.size();
    nlohmann::json arr = nlohmann::json::array();
    for (auto& f : list) {
        nlohmann::json item;
        item["user_id"]  = f.user_id;
        item["account"]  = f.account;
        item["nickname"] = f.nickname;
        item["status"]   = f.status;
        arr.push_back(item);
    }
    j["friends"] = arr;

    Message resp;
    resp.type       = MsgType::FRIEND_LIST_RESP;
    resp.extra      = j.dump();
    resp.request_id = msg.request_id;
    session->send_message(resp);
}

void MessageHandler::handle_friend_pending(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    auto list = friend_svc_.get_pending_requests(session->user_id());

    nlohmann::json j;
    j["count"] = list.size();
    nlohmann::json arr = nlohmann::json::array();
    for (auto& r : list) {
        nlohmann::json item;
        item["request_id"] = r.request_id;
        item["user_id"]    = r.from_user_id;
        item["nickname"]   = r.from_nickname;
        item["account"]    = r.from_account;
        item["time"]       = r.created_at;
        arr.push_back(item);
    }
    j["requests"] = arr;

    Message resp;
    resp.type       = MsgType::FRIEND_PENDING_RESP;
    resp.extra      = j.dump();
    resp.request_id = msg.request_id;
    session->send_message(resp);
}

void MessageHandler::handle_online_users(std::shared_ptr<ISession> session, const Message& msg) {
    if (session->user_id() == 0) {
        Message err; err.type = MsgType::SYSTEM_NOTIFY;
        err.content = "请先登录"; session->send_message(err); return;
    }

    auto list = friend_svc_.get_online_users(session->user_id());

    nlohmann::json j;
    j["count"] = list.size();
    nlohmann::json arr = nlohmann::json::array();
    for (auto& u : list) {
        nlohmann::json item;
        item["user_id"]  = u.user_id;
        item["account"]  = u.account;
        item["nickname"] = u.nickname;
        item["status"]   = u.status;
        arr.push_back(item);
    }
    j["users"] = arr;

    Message resp;
    resp.type       = MsgType::ONLINE_USERS_RESP;
    resp.extra      = j.dump();
    resp.request_id = msg.request_id;
    session->send_message(resp);
}
