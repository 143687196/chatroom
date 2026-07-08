# Linux C++ 多人 TCP 聊天室

基于 C++11 的 Linux TCP 多人聊天室，支持 epoll 高并发、自定义协议、心跳检测、终端原始模式。

## 技术栈

| 组件 | 技术 | 说明 |
|------|------|------|
| 语言标准 | C++11 | 跨平台标准 |
| 网络模型 | Linux Socket TCP + epoll | 单线程事件驱动 |
| 通信协议 | 自定义长度前缀 | 4字节包头+类型+昵称+内容 |
| 构建工具 | CMake 3.10+ | Debug/Release 双模式 |
| 终端 | termios 原始模式 | 逐字节读取，UTF-8 安全 |

## 快速开始

### 环境要求

- Linux 操作系统（WSL2 Ubuntu 24.04 测试通过）
- g++ 4.8+ (支持 C++11)
- CMake 3.10+

### 编译

```bash
cd chatroom
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Debug
make -j$(nproc)
```

编译产物：

| 文件 | 说明 |
|------|------|
| `build/chat_server` | 聊天室服务端 |
| `build/chat_client` | 聊天室客户端 |

### 运行

**启动服务端：**

```bash
./build/chat_server [端口号]
# 默认端口: 8888
```

**启动客户端：**

```bash
./build/chat_client [服务器IP] [端口号]
# 默认: 127.0.0.1:8888
```

**聊天操作：**

| 操作 | 说明 |
|------|------|
| 输入消息 + 回车 | 发送群聊消息 |
| 退格键 | 删除字符（UTF-8 安全，中文一次删一个） |
| `/quit` | 退出聊天室 |
| Ctrl+C | 退出聊天室 |

## 通信协议

```
┌──────────────────┬───────────────────────────────────────────┐
│ 4 字节 (uint32_t) │               N 字节 (消息体)              │
│ 包体长度 (网络序)  │                                           │
└──────────────────┴───────────────────────────────────────────┘

消息体格式：
┌──────────┬──────────────┬──────────────────────────┐
│ 1字节类型 │ 1字节昵称长度  │ 变长昵称 + 变长消息内容    │
└──────────┴──────────────┴──────────────────────────┘

类型定义：
  0x01 MSG_NORMAL — 普通聊天消息
  0x02 MSG_SYSTEM — 系统消息（加入/离开通知）
  0x03 MSG_PING   — 心跳请求
  0x04 MSG_PONG   — 心跳响应
```

**粘包解决**：发送端先发 4 字节长度头再发消息体；接收端循环 recv 读满 4 字节头 → 解析长度 N → 循环 recv 读满 N 字节 → 得到完整消息。

## 功能特性

- 多人实时群聊（消息广播）
- 自定义昵称
- 系统消息（加入/离开通知）
- 长度前缀协议解决 TCP 粘包/拆包
- epoll IO 多路复用（单线程高并发）
- 应用层心跳检测（60s PING / 90s 断开）
- 异常断开实时检测（EPOLLRDHUP）
- 终端原始模式（UTF-8 安全退格、消息到达清行重绘）
- 详细中文注释（适合学习）

## 目录结构

```
chatroom/
├── build/                # 编译输出
├── docs/                 # 文档
│   ├── PROJECT_SPEC.md   # 开发规范
│   └── DEV_RECORD.md     # 开发过程记录
├── include/              # 当前头文件
│   ├── common.h          # 公共定义（日志宏、常量）
│   ├── chat_server.h     # epoll 服务端
│   ├── chat_client.h     # 协议客户端
│   └── protocol.h        # 协议编解码
├── src/                  # 当前源文件
│   ├── common.cpp
│   ├── chat_server.cpp   # epoll 事件循环 + 心跳
│   ├── chat_client.cpp   # 协议收发 + 终端原始模式
│   ├── protocol.cpp      # 长度前缀编解码
│   ├── server_main.cpp   # 服务端入口
│   └── client_main.cpp   # 客户端入口
├── legacy/               # 历史版本（学习参考）
│   ├── include/
│   │   ├── tcp_server.h  # 阶段1：单线程 TCP 服务端
│   │   └── tcp_client.h  # 阶段1：单线程 TCP 客户端
│   └── src/
│       ├── tcp_server.cpp
│       └── tcp_client.cpp
├── CMakeLists.txt
└── README.md
```

## 学习路线

项目按 5 个阶段迭代开发，每个阶段对应独立的知识点：

| 阶段 | 主题 | 核心知识点 |
|------|------|-----------|
| 1 | 单线程 TCP 通信 | socket/bind/listen/accept/connect/send/recv |
| 2 | 多线程群聊 | std::thread, mutex, lock_guard, atomic |
| 3 | 粘包 + 协议 | 长度前缀, htonl/ntohl, recv_all/send_all, termios |
| 4 | epoll + 心跳 | epoll_create/ctl/wait, EPOLLRDHUP, PING/PONG |
| 5 | 工程化 | CMake, Debug/Release, 文档 |

阶段1 的代码移到了 `legacy/` 目录，可作为 Socket API 入门参考。
