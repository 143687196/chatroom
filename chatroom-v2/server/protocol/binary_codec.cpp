/**
 * @file binary_codec.cpp
 * @brief 二进制协议编解码实现
 * 
 * 编码流程（Message -> 字节流）：
 *  1. 构造包体：type(1B) + 昵称（变长） + sender_id(4B) + ... + content + extra
 *  2. 计算包体长度N
 *  3. htonl(N) -> 4字节头
 *  4. 返回4字节头 + N字节包体
 * 
 * 解码流程（字节流->Message）：
 *  1. 校验长度 >= 4 (至少有包头)
 *  2. ntohl(前4字节) -> 包体长度N
 *  3. 校验长度 >= 4+N
 *  4. 按字段顺序逐个解析：type -> 昵称长度 -> 昵称 -> sender_id -> ... -> content -> extra
 * 
 * 为什么需要recv_all/send_all?
 *  看protocol/binary_codec.h的注释
 *  这是v1.0项目的核心知识点之一，v2.0完整保留
 */

#include "protocol/binary_codec.h"
#include <spdlog/spdlog.h>
#include <cstring>      // memcpy
#include <arpa/inet.h>  //htonl,ntohl

// =================== 编码 =====================

std::string BinaryCodec::encode(const Message&msg){
    std::string body;       //包体

    // ---- 1字节：消息类型 ----
    body.push_back(static_cast<char>(msg.type));

    // ----昵称（变长：1字节长度+N字节内容）----
    // sender_name 只在服务端发给客户端时有值（服务端需要填充）
    uint8_t name_len = static_cast<uint8_t>(std::min(msg.sender_name.length(),size_t(255)));
    body.push_back(static_cast<char>(name_len));
    if(name_len>0){
        body.append(msg.sender_name.substr(0,name_len));
    }

    // ---- 4字节 x 4:sender_id, receiver_id, group_id, request_id ----
    //每个整数4字节，网络字节序（大端）
    auto append_int32 = [&body](int32_t val){
        uint32_t net = htonl(static_cast<uint32_t>(val));
        body.append(reinterpret_cast<const char*>(&net),4);
    };
    append_int32(msg.sender_id);
    append_int32(msg.receiver_id);
    append_int32(msg.group_id);
    append_int32(msg.request_id);

    // ---- 4字节：content长度 + content 正文 ----
    uint32_t  content_len = static_cast<uint32_t>(msg.content.length());
    uint32_t net_clen = htonl(content_len);
    body.append(reinterpret_cast<const char*>(&net_clen),4);
    if(content_len > 0){
        body.append(msg.content);
    }

    // ----4字节 ；extra长度+extra正文 ----
    uint32_t extra_len = static_cast<u_int32_t>(msg.extra.length());
    uint32_t net_elen = htonl(extra_len);
    body.append(reinterpret_cast<const char*>(&net_elen),4);
    if(extra_len > 0){
        body.append(msg.extra);
    }

    // ---- 构造完整帧：4字节包头 + 包体 ----
    uint32_t body_len = static_cast<uint32_t>(body.length());
    uint32_t net_len = htonl(body_len);

    std::string frame(4,'\0');
    memcpy(&frame[0],&net_len,4);
    frame.append(body);

    return frame;

}

// ================= 解码 ====================

Message BinaryCodec::decode(const std::string& frame){
    Message msg;

    // ---- 第1步：校验包头 ----
    if(frame.length() < BINARY_HEADER_LEN){
        spdlog::error("BinaryCodec::decode: 数据长度不足包头（{} < 4）",frame.length());
        return msg;
    }

    // ---- 第2步：解析包体长度 ----
    uint32_t net_len;
    memcpy(&net_len,frame.data(),4);
    uint32_t body_len = ntohl(net_len);

    if(frame.length() < BINARY_HEADER_LEN + body_len){
        spdlog::error("BinaryCodec: 包体不完整(预期{} 实际{})",BINARY_HEADER_LEN + body_len,frame.length());
        return msg;
    }

    // ---- 第3步：逐字段解析 ----
    const char*p = frame.data()+4;      //跳过包头
//    const char* end = p+ body_len;      //包体末尾
    size_t remain = body_len;

    auto read_byte = [&]()-> uint8_t{
        if(remain<1)return 0;
        remain--;
        return static_cast<uint8_t>(*p++);
    };
    
    auto read_int32 = [&]()-> int32_t{
        if(remain<4)return 0;
        uint32_t net;
        memcpy(&net,p,4);
        p+=4;
        remain-=4;

        return static_cast<int32_t>(ntohl(net));
    };

    auto read_string = [&](uint32_t len)->std::string{
        if(len==0||remain<len)return "";
        std::string s(p,len);
        p+=len;
        remain-=len;
        return s;
    };

    //按编码顺序读取
    msg.type = static_cast<MsgType>(read_byte());
    uint8_t name_len = read_byte();
    msg.sender_name  = read_string(name_len);
    msg.sender_id    = read_int32();
    msg.receiver_id  = read_int32();
    msg.group_id     = read_int32();
    msg.request_id   = read_int32();

    uint32_t content_len = static_cast<uint32_t>(read_int32());
    msg.content      = read_string(content_len);

    uint32_t extra_len = static_cast<uint32_t>(read_int32());
    msg.extra        = read_string(extra_len);

    return msg;
}


// ================= recv_all ====================

bool recv_all(int fd,char* buffer,int len){
    int total = 0;
    while(total<len){
        int n = recv(fd, buffer+total , len-total , 0);
        if(n>0){
            total+=n;
        }else if(n==0){
            //对端调用了close(),TCP四次挥手完成
            spdlog::debug("recv_all: 对端关闭连接（已接收{}/{} ）",total,len);
            return false;
        }else{
            if(errno == EINTR){
                //被信号中断（如gdb断点），不是错误，重试
                continue;
            }
            spdlog::error("recv_all: 读取失败（已接收{}/{} ）:{}",total,len,strerror(errno));
            return false;
        }
    }
    return true;
}

// =================== send_all ========================

bool send_all(int fd,const char*data,int len){
    int total = 0 ;
    while(total<len){
        int n = send(fd,data+total,len-total,0);
        if(n>0){
            total+=n;
        }else if(n==0){
            spdlog::debug("send_all:send返回0（已发送{}/{} ）",total,len);
            return false;
        }else{
            if(errno == EINTR){
                continue;
            }
            spdlog::error("send_all :发送失败（已发送{}/{} ）:{}",total,len,strerror(errno));
            return false;
        }
    }
    return true;
}