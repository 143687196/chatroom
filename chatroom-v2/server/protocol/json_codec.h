/**
 * @file json_codec.h
 * @brief JSON 协议编解码——Web前端使用
 * 
 * JSON 格式设计：
 *  为什么不直接用Message的字段名？
 *  用简短字段名减少带宽（"type"比"message_type" 短8字节）
 *  虽然JSON本身有冗余，但简短字段名能省不少
 * 
 * JSON实例：
 *  登录请求：
 *      {"type":"LOGIN_REQ","extra":"800001:123456","rid":1}
 * 
 *  私聊消息(客户端发给服务端)：
 *      {"type":"CHAT_PRIVATE","rid":2,"content":"你好","recv":2}
 * 
 *  私聊消息(服务端推给客户端，多了发送者消息)：
 *      {"type":"CHAT_PRIVATE","sid":1,"sname":"Alice","content":"你好","rid":0}
 * 
 * 字段名缩写对照：
 *   type  → 消息类型字符串
 *   sid   → sender_id
 *   sname → sender_name
 *   rid   → receiver_id / request_id（根据上下文）
 *   gid   → group_id
 *   rid   → request_id
 *   ext   → extra
 * 
 * 为什么用字符串表示type而不是数字？
 *  JSON本身是给开发者看的——"LOGIN_REQ"比"0x10"更容易调试
 *  浏览器F12网络面板中直接可读
 */

#ifndef CHATROOM_PROTOCOL_JSON_CODEC_H_
#define CHATROOM_PROTOCOL_JSON_CODEC_H_

#include "protocol/message.h"
#include <string>

class JsonCodec{
public:
    /// 编码：Message -> JSON字符串
    static std::string encode(const Message&msg);

    /// 解码：JSON字符串 -> Message
    static Message decode(const std::string&json_str);
    
};

#endif  //CHATROOM_PROTOCOL_JSON_CODEC_H_