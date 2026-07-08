/** 
 * @file message.h
 * @brief 统一消息对象——protocol层和service层的“共同语言”
 * 
 * 设计原则：
 *  1. 一个Message能表达所有消息类型（登录/注册/私聊/群聊/心跳/历史...）
 *  2. 字段按“最常用的排在前面”排列（减少解析时的查找成本）
 *  3. 整数字段默认0，字符串默认空——未设置的字段不会产生歧义
 * 
 * 消息类型枚举（对应types.h中的MsgType）:
 *  认证：LOGIN_REQ/RESP,REGISTER_REQ/RESP
 *  聊天：CHAT_PRIVATE,CHAT_GROUP,HISTORY_
 *  群组：GROUP_CREATE,GROUP_JOIN,GROUP_LEAVE,GROUP_LIST,GROUP_MEMBERS
 *  心跳：PING,PONG
 *  系统：SYSTEM_NOTIFY
 * 
 * 为什么不用union 或者variant?
 *  所有消息类型共用一套字段，通过type区分
 *  如果用variant<LoginMsg,ChatMsg, ...>,每种消息要单独定义结构体，
 *  对于17种消息类型来说过于啰嗦。简单struct+type 字段更直观
*/

#ifndef CHATROOM_PROTOCOL_MESSAGE_H_
#define CHATROOM_PROTOCOL_MESSAGE_H_

#include "common/types.h"
#include <string>

struct Message{
    // ========== 消息类型 ==========
    MsgType type = MsgType::CHAT_PRIVATE; //默认为私聊消息（最安全的不做任何事的类型）

    // ========== 发送者消息 ==========
    int sender_id = 0;          //发送者用户ID(0 = 未认证/系统消息)
    std::string sender_name;    //发送者昵称（服务端填充，客户端发来的为空）

    // ========== 消息路由（三者互斥） ==========
    // 私聊：receiver_id 有效，group_id = 0
    // 群聊：group_id 有效，receiver_id = 0
    // 系统：两者都为0
    int receiver_id = 0;        //私聊接受者ID
    int group_id = 0;           //群聊目标群ID

    // ========== 消息内容 ==========
    std::string content;        //消息正文

    // ========== 扩展字段 ==========
    // 用途随type变化：
    //   登录/注册请求：存"account:password" 或 "password:nickname"
    //   登录/注册响应：存"ok:account:nickname" 或 "fail:原因"
    //   历史请求：存JSON参数{"target_id":1,"is_group":false,"limit":50}
    std::string extra;

    // ========== 请求-响应对应 ==========
    // 客户端每次都请求生成一个request_id,服务端原样返回
    // 这样客户端可以知道"这个响应是对应哪个请求的"
    int request_id = 0;


};


#endif // CHATROOM_PROTOCOL_MESSAGE_H_