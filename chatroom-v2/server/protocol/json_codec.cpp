/**
 * @file json_codec.cpp
 * @brief JSON 协议编解码实现
 * 
 *  使用nlohman-json库（C++ JSON 的事实标准）
 *  
 *  nlohmann-json的基本用法：
 *    //构造JSON对象
 *    nlohmann::json j;
 *    j["name"] = "Alice";
 *    j["age"] = 25;
 * 
 *    //序列化：JSON对象 -> 字符串
 *    std::string s = j.dump();// → {"name":"Alice","age":25}
 * 
 *    //反序列化：字符串 -> JSON对象
 *    auto j2 = nlohmann::json::parse(s);
 *    std::string name = j2["name"];
 * 
 * MessageType -> 字符串的映射
 *    因为JSON中的type是字符串
 *    需要两个辅助函数做Marray和字符串的互转 
 */

#include "protocol/json_codec.h"
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <unordered_map>

using json = nlohmann::json;

// ====================MsgType <-> 字符串 =============

// 为什么用static?
//  映射表只在本文件使用，不暴露给外部
//  static限制作用域。避免多个cpp文件定义同名符号冲突
static const std::unordered_map<std::string,MsgType>
    str_to_type = {
        {"LOGIN_REQ",       MsgType::LOGIN_REQ},
        {"LOGIN_RESP",      MsgType::LOGIN_RESP},
        {"REGISTER_REQ",    MsgType::REGISTER_REQ},
        {"REGISTER_RESP",   MsgType::REGISTER_RESP},
        {"CHAT_PRIVATE",    MsgType::CHAT_PRIVATE},
        {"CHAT_GROUP",      MsgType::CHAT_GROUP},
        {"HISTORY_REQ",     MsgType::HISTORY_REQ},
        {"HISTORY_RESP",    MsgType::HISTORY_RESP},
        {"GROUP_CREATE",    MsgType::GROUP_CREATE},
        {"GROUP_JOIN",      MsgType::GROUP_JOIN},
        {"GROUP_LEAVE",     MsgType::GROUP_LEAVE},
        {"GROUP_LIST",      MsgType::GROUP_LIST},
        {"GROUP_MEMBERS",   MsgType::GROUP_MEMBERS},
        {"SYSTEM_NOTIFY",   MsgType::SYSTEM_NOTIFY},
        {"PING",            MsgType::PING},
        {"PONG",            MsgType::PONG},
        {"FRIEND_ADD_REQ",  MsgType::FRIEND_ADD_REQ},
        {"FRIEND_ADD_RESP", MsgType::FRIEND_ADD_RESP},
        {"FRIEND_ACCEPT",   MsgType::FRIEND_ACCEPT},
        {"FRIEND_REJECT",   MsgType::FRIEND_REJECT},
        {"FRIEND_LIST",     MsgType::FRIEND_LIST},
        {"FRIEND_LIST_RESP",MsgType::FRIEND_LIST_RESP},
        {"FRIEND_PENDING",  MsgType::FRIEND_PENDING},
        {"FRIEND_PENDING_RESP",MsgType::FRIEND_PENDING_RESP},
        {"ONLINE_USERS",    MsgType::ONLINE_USERS},
        {"ONLINE_USERS_RESP",MsgType::ONLINE_USERS_RESP},
    };


// 反向映射：type -> 字符串
static const std::unordered_map<MsgType,std::string>
    type_to_str = [](){
        //C++初始化技巧：用lambda立即执行来初始化const变量
        std::unordered_map<MsgType,std::string>m;
        for(auto&[str,type]:str_to_type){
            m[type]=str;
        }
        return m;
    }();


// ====================== 编码 =========================

std::string JsonCodec::encode(const Message&msg){
    json j;

    //type:数字消息类型 -> 字符串
    auto it = type_to_str.find(msg.type);
    if(it!=type_to_str.end()){
        j["type"] = it->second;
    }else{
        j["type"] = "UNKNOWN";
    }

    //发送者消息（只在服务端推送消息时填充）
    if(msg.sender_id>0){
        j["sid"] = msg.sender_id;
    }
    if(!msg.sender_name.empty()){
        j["sname"] = msg.sender_name;
    }

    //消息路由
    if(msg.receiver_id>0){
        j["rid"] = msg.receiver_id; //注意：这里rid=receiver_id
    }
    if(msg.group_id>0){
        j["gid"] = msg.group_id;
    }

    //消息内容（非空才写入，减少JSON体积）
    if(!msg.content.empty()){
        j["content"] = msg.content;
    }

    //扩展字段
    if(!msg.extra.empty()){
        j["ext"] = msg.extra;
    }

    //请求ID(非0才写入)
    if(msg.request_id>0){
        j["req_id"] = msg.request_id;
    }
    
    return j.dump();  //dump()=序列化为紧凑JSON字符串
}

Message JsonCodec::decode(const std::string&json_str){
    Message msg;

    try{

        json j = json::parse(json_str);

        //type:字符串 -> MsgType枚举
        if(j.contains("type") && j["type"].is_string()){
            auto it =str_to_type.find(j["type"].get<std::string>());
            if(it!=str_to_type.end()){
                msg.type = it->second;
            }
        }

        //发送者
        if(j.contains("sid")){ if(j["sid"].is_number()) msg.sender_id = j["sid"].get<int>(); else if(j["sid"].is_string()) msg.sender_id = std::stoi(j["sid"].get<std::string>()); }

        if (j.contains("sname")) msg.sender_name  = j["sname"].get<std::string>();

        // 消息路由（容忍字符串：前端可能传 "2" 而不是 2）
        if(j.contains("rid")){ if(j["rid"].is_number()) msg.receiver_id = j["rid"].get<int>(); else if(j["rid"].is_string()) msg.receiver_id = std::stoi(j["rid"].get<std::string>()); }
        if(j.contains("gid")){ if(j["gid"].is_number()) msg.group_id = j["gid"].get<int>(); else if(j["gid"].is_string()) msg.group_id = std::stoi(j["gid"].get<std::string>()); }

        // 内容
        if (j.contains("content")) msg.content    = j["content"].get<std::string>();

        // 扩展
        if (j.contains("ext"))     msg.extra      = j["ext"].get<std::string>();

        //请求ID（容忍字符串）
        if(j.contains("req_id")){ if(j["req_id"].is_number()) msg.request_id = j["req_id"].get<int>(); else if(j["req_id"].is_string()) msg.request_id = std::stoi(j["req_id"].get<std::string>()); }

    }catch(const json::exception&e){
        spdlog::error("JsonCodec::decode 失败：{}",e.what());
    }

    return msg;
}
