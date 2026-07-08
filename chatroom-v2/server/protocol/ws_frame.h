/**
 * @file ws_frame.h
 * @brief WebSocket帧编解码（RFC 6455）
 * 
 * WebSocket 帧结构：
 *
 *   0                   1                   2                   3
 *   0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
 *  +-+-+-+-+-------+-+-------------+-------------------------------+
 *  |F|R|R|R| opcode|M| Payload len |    Extended payload length    |
 *  |I|S|S|S|  (4)  |A|     (7)     |             (16/64)           |
 *  |N|V|V|V|       |S|             |   (if payload len==126/127)   |
 *  | |1|2|3|       |K|             |                               |
 *  +-+-+-+-+-------+-+-------------+ - - - - - - - - - - - - - - -+
 *  |     Extended payload length continued, if payload len==127    |
 *  + - - - - - - - - - - - - - - - +-------------------------------+
 *  |                               |  Masking-key (4字节)           |
 *  +-------------------------------+-------------------------------+
 *  |  Masking-key (only if masked) |  Payload Data                 |
 *  +-------------------------------+ - - - - - - - - - - - - - - - +
 * 
 * 关键字段：
 *  FIN: 1bit    —— 0=还有后续帧，1=最后一帧
 *  opcode: 4bits  —— 0x1=文本帧，0x2=二进制帧，0x8=关闭，0x9=PING,0xA=PONG
 *  MASK: 1bit    —— 客户端->服务端必须为1，服务端到客户端必须为0
 *  Payload len:  7/16/64 bits  ——负载长度
 *  Masking-key: 4字节  —— 客户端发来的数据要用这4个字节做XOR解码
 * 
 * 为什么客户端必须掩码？
 *  防止"缓存投毒攻击"——恶意脚本通过浏览器WebSocket发送伪造的HTTP请求
 *  利用中间代理缓存来污染HTTP缓存。掩码后的数据不可预测，代理无法匹配缓存规则。
 *  服务端给客户端的数据不需要掩码——服务端不会被浏览器沙箱限制
 */

#ifndef CHATROOM_PROTOCOL_WS_FRAME_H_
#define CHATROOM_PROTOCOL_WS_FRAME_H_

#include <string>
#include <vector>
#include <cstdint>

/// WebSocket帧操作码
enum class WsOpcode:uint8_t{
    COUTINUATION = 0x0,     //分片帧的后续
    TEXT         = 0x1,     //文本帧（UTF-8 JSON）
    BINARY       = 0x2,     //二进制帧
    CLOSE        = 0x8,     //关闭连接
    PING         = 0x9,     //心跳请求
    PONG         = 0xA,     //心跳响应
};

/// 解析后的WebSocket帧
struct WsFrame{
    bool fin        = true;  //是否为最后一帧
    WsOpcode opcode = WsOpcode::TEXT;
    bool masked     = false;
    uint8_t mask_ksy[4] = {0};  //掩码密钥
    std::string payload;        //解码后的负载数据
};

class WsFrameCodec{
public:
    /**
     * @brief 解析WebSocket帧（从接收到的字节流中提取）
     * 
     * @param data 原始字节数据（可能包含多帧或不完整帧）
     * @param frame 输出参数：解析完后的帧
     * @return 实际消耗的字节数；0=数据不完整，需要等更多数据
     */
    static int parse_frame(const std::string &data,WsFrame& frame);

    /**
     * @brief 构造WebSocket帧（发送时使用）
     * 
     * @param payload 要发送的负载数据
     * @param opcode 帧类型
     * @return 完整的WebSocket帧字节（可以直接send）
     */
    static std::string make_frame(const std::string& payload,WsOpcode opcode=WsOpcode::TEXT);
};



#endif //CHATROOM_PROTOCOL_WS_FRAME_H_