/**
 * @file ws_frame.cpp
 * @brief WebSocket帧编解码实现（RFC6455)
 * 
 * 核心算法：
 *  1. 解析帧头（2-14字节变长头）
 *  2. 如果MASK=1,对payload 逐字节XOR mask_key[i%4]解码
 *  3. 如果是CLOSE帧，标记连接关闭
 *  4. 如果是PING帧，应回复PONG（由transport层处理）
 * 
 * mask_frame构造的是服务器->客户端的帧（MASK=0，不需要掩码）
 */

#include "protocol/ws_frame.h"
#include <spdlog/spdlog.h>
#include <arpa/inet.h>
#include <cstring>

// ================= 解析帧 =====================

int WsFrameCodec::parse_frame(const std::string &data, WsFrame& frame){
    if(data.length()<2){
        return 0;   //不够帧头最小长度（2字节）
    }

    const uint8_t*p = reinterpret_cast<const uint8_t*>(data.data());
    size_t pos = 0;
    
    // ---- 第1个字节：FIN + RSV1-3 + opcode ----
    uint8_t byte0 = p[pos++];
    frame.fin = (byte0>>7)&0x01;
    frame.opcode = static_cast<WsOpcode>(byte0 & 0x0F);

    // ---- 第2个字节：MASK + payload length(7 bits) ----
    uint8_t byte1 = p[pos++];
    frame.masked = (byte1 >> 7)&0x01;
    uint64_t payload_len = byte1 & 0x7F;

    //校验长度
    if(payload_len == 126){
        //7+16=23位长度
        if(data.length()<pos+2)return 0;
        uint16_t len16;
        memcpy(&len16,p+pos,2);
        payload_len=ntohs(len16); //网络序->主机序
        pos+=2;
    }else if(payload_len==127){
        //7+64=71位长度（支持超大帧，实际很少用）
        if(data.length()<pos+8)return 0;
        uint64_t len64;
        memcpy(&len64,p+pos,8);
        //ntohll 不是标准函数，简单处理；
        payload_len=((uint64_t)ntohl(len64>>32)) | ((uint64_t)ntohl(len64 & 0xFFFFFFFF) << 32);
        pos+=8;
    }

    // ---- 掩码密钥 ----
    if(frame.masked){
        if(data.length()<pos+4)return 0;
        memcpy(frame.mask_ksy,p+pos,4);
        pos+=4;
    }

    // ---- payload ----
    if(data.length()<pos+payload_len) return 0;//数据不完整
    frame.payload.assign(data.begin()+pos,data.begin()+pos+payload_len);
    pos+=payload_len;

    // ---- XOR解码 ----
    if(frame.masked){
        for(size_t i=0;i<frame.payload.length();i++){
            frame.payload[i]^=frame.mask_ksy[i%4];
        }
    }

    return static_cast<int>(pos);   //返回消耗的字节数
    
}


// =================== 构造帧 ====================

std::string WsFrameCodec::make_frame(const std::string& payload, WsOpcode opcode){
    std::string frame;

    // ---- 第1字节：FIN=1 + opcode ----
    frame.push_back(static_cast<char>(0x80 | static_cast<uint8_t>(opcode)));
    // 0x80=FIN bit =1(单帧消息，不分片)

    // ---- 第2字节+扩展长度:MASK=0(服务端不掩码)+payload length ----
    uint64_t len = payload.length();

    if(len<=125){
        //7位长度够用
        frame.push_back(static_cast<char>(len));
    }else if(len<=65535){
        //7+16位长度
        frame.push_back(static_cast<char>(126));
        uint16_t net = htons(static_cast<uint16_t>(len));
        frame.append(reinterpret_cast<const char*>(&net),2);
    }else{
        //7+64位长度
        frame.push_back(static_cast<char>(127));
        //64位大端，高32位在前
        uint32_t high = htonl(static_cast<uint32_t>(len>>32));
        uint32_t low  = htonl(static_cast<uint32_t>(len&0xFFFFFFFF));
        frame.append(reinterpret_cast<const char*>(&high),4);
        frame.append(reinterpret_cast<const char*>(&low),4);
    }

    // ---- payload(不用掩码) ----
    frame.append(payload);

    return frame;

}
