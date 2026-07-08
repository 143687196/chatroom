/**
 * @file binary_codec.h
 * @brief 二进制协议编解码——终端客户端使用
 * 
 * 帧格式（兼容v1.0并在包体内扩展字段）：
 *   ┌──────────────────┬────────────────────────────────────────────┐
 *   │ 4 字节 (uint32_t) │               N 字节 (包体)                │
 *   │ 包体长度 (网络序)  │                                           │
 *   └──────────────────┴────────────────────────────────────────────┘
 * 
 * 包体格式（v2.0扩展版，在v1.0基础上增加字段）
 *   ┌──────────┬────────┬──────────┬──────────┬────────┬───────┬──────────┐
 *   │ 1B type  │ 1B 昵称│ 4B       │ 4B       │ 4B     │ 4B     │ 变长     │
 *   │ (uint8)  │ 长度   │ sender_id│ receiver │ group_ │ req_id │ content  │
 *   │          │        │ (网络序)  │ _id(网络序)│_id(序)│ (序)  │ + extra  │
 *   └──────────┴────────┴──────────┴──────────┴────────┴───────┴──────────┘
 * 
 * 为什么用网络字节序（大端）？
 *   不同CPU架构的字节序不同（x86是小端序，ARM可以配置大小端）
 *   网络传输统一使用大端（网络字节序），用htonl/ntohl转换
 *   接收端的ntohl会自动转回本机字节序——不管本机是什么架构
 */


#ifndef CHATROOM_PROTOCOL_BINARY_CODEC_H_
#define CHATROOM_PROTOCOL_BINARY_CODEC_H_

#include "protocol/message.h"
#include <string>

// 二进制协议头固定长度：4字节（存储包体长度）
constexpr int BINARY_HEADER_LEN = 4;

class BinaryCodec{
public:
    /**
     * @brief 编码：Message -> 网络传输格式
     * 
     * @param msg 消息对象
     * @return 完整的二进制帧（4字节头+包体），可以直接send
     */
    static std::string encode(const Message& msg);

    /**
     * @brief 解码：网络传输格式 -> Message
     * 
     * @param frame 完整帧数据（4字节头+包体）
     * @return 解析后的Message对象；失败时type不变
     */
    static Message decode(const std::string& frame);

};

/**
 * @brief 确保从socket 读取指定字节数（解决TCP拆包）
 * 
 * TCP是字节流协议——recv(fd,buf,1024)不一定一次性读满1024字节
 * 这个函数在循环中累加读取，直到读够len字节为止。
 * 
 * @param fd socket文件描述符
 * @param buffer 接收缓冲区（调用方分配lenzi字节）
 * @param len 需要读取的总字节数
 * @return true 读取成功， false 连接断开或出错
 */
bool recv_all(int fd, char* buffer, int len);

/**
 * @brief 确保向socket 发送指定字节数（解决TCP部分发送）
 * 
 * send 也不保证一次发完——发送缓冲区满时会只发一部分
 * 循环发送直到全部发完
 */
bool send_all(int fd,const char* data, int len);

#endif //CHATROOM_PROTOCOL_BINARY_CODEC_H_