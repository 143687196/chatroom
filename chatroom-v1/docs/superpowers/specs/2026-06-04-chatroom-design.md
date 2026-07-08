# Linux C++ 多人 TCP 聊天室 — 架构设计文档

**日期**：2026-06-04  
**状态**：已确认  
**关联文档**：`docs/PROJECT_SPEC.md`

---

## 一、项目概览

Linux 环境下基于 C++11 的多人 TCP 聊天室，5 阶段迭代开发，以学习为核心目标。纯 WSL2 Ubuntu 24.04 开发。

## 二、技术选型

| 项 | 选型 | 理由 |
|---|------|------|
| 语言 | C++11 | 文档要求，标准普及度高 |
| 网络 | Linux Socket TCP | 可靠传输，适合聊天 |
| IO模型 | epoll (阶段4) | 高并发，Linux 下最佳实践 |
| 并发 | std::thread + mutex + lock_guard | C++11 标准库，无需第三方 |
| 协议 | 4字节长度前缀 + 消息体 | 简单直观，解决粘包，适合教学 |
| 构建 | CMake + Make | 跨平台标准，工程化必备 |
| 心跳 | 应用层 PING/PONG | 检测死连接，自动清理 |

## 三、目录结构

```
chatroom/
├── build/                # 编译输出
├── docs/                 # 文档
│   ├── PROJECT_SPEC.md   # 开发规范
│   ├── DEV_RECORD.md     # 开发过程记录
│   └── superpowers/      # 超能力设计文档
├── include/              # 头文件
│   ├── common.h          # 公共类型、宏
│   ├── tcp_server.h      # 基础 TCP 服务端
│   ├── tcp_client.h      # 基础 TCP 客户端
│   ├── chat_server.h     # 群聊服务端（阶段2+）
│   ├── chat_client.h     # 群聊客户端（阶段2+）
│   ├── protocol.h        # 协议编解码（阶段3+）
│   └── heartbeat.h       # 心跳检测（阶段4+）
├── src/                  # 源文件
│   ├── common.cpp
│   ├── tcp_server.cpp
│   ├── tcp_client.cpp
│   ├── chat_server.cpp
│   ├── chat_client.cpp
│   ├── protocol.cpp
│   ├── heartbeat.cpp
│   ├── server_main.cpp   # 服务端入口
│   └── client_main.cpp   # 客户端入口
├── CMakeLists.txt
└── README.md
```

## 四、自定义协议设计

### 4.1 长度前缀格式

```
┌──────────────────────┬─────────────────────────┐
│  4 字节 (uint32_t)   │     N 字节               │
│  包体长度（网络序）   │     消息体（UTF-8文本）   │
└──────────────────────┴─────────────────────────┘
```

### 4.2 编解码流程

**发送**：
1. 将消息内容转为字节序列
2. 计算长度 N
3. 将 N 转为网络字节序（htonl）写入4字节头
4. 发送 4字节头 + N字节消息体

**接收**：
1. 循环 `recv()` 直到读满 4 字节
2. 用 `ntohl` 解析出消息长度 N
3. 循环 `recv()` 直到读满 N 字节
4. 得到完整消息

### 4.3 消息类型设计（阶段3+）

```
┌──────────┬──────────┬──────────────────┐
│ 1字节类型 │ 1字节昵称长│ 变长昵称 + 消息内容 │
└──────────┴──────────┴──────────────────┘

类型定义：
  0x01 - 普通消息
  0x02 - 系统消息（加入/离开通知）
  0x03 - PING 心跳
  0x04 - PONG 心跳响应
```

## 五、阶段演进路线

### 阶段 1：单线程 TCP 基础通信
- `tcp_server` 监听，`accept` 一个客户端
- `tcp_client` 连接，发送/接收消息
- 单线程，一对一，跑通 Socket API 全流程

### 阶段 2：多线程群聊
- 服务端为每个客户端创建 `std::thread`
- `ChatServer` 维护在线客户端列表
- `mutex + lock_guard` 保护共享数据
- 消息群发（广播给所有客户端）

### 阶段 3：协议 + 粘包解决
- 引入 `protocol.h/cpp` 实现长度前缀编解码
- 客户端支持设置昵称
- 消息带上昵称，服务端解析后转发
- 系统消息（XX加入/离开聊天室）

### 阶段 4：epoll + 心跳
- 用 epoll 替代 accept 后每客户端一线程模型
- 单线程事件循环管理所有连接
- 心跳：30秒检查，60秒无消息发PING，90秒无响应断开
- 优雅处理客户端异常断开（EPOLLRDHUP / EPOLLERR）

### 阶段 5：工程化
- CMakeLists.txt 多目标构建（server + client）
- 代码模块化整理
- README 完善
- 最终测试 + DEV_RECORD 补全

## 六、线程安全策略（阶段 2）

- 客户端列表：`std::vector<std::shared_ptr<ClientInfo>>`，由 `std::mutex client_mutex_` 保护
- 所有对客户端列表的增删改查都包裹在 `std::lock_guard<std::mutex> lock(client_mutex_)` 中
- 广播时复制客户端的 socket fd 列表后解锁再发送，避免持锁时间过长

## 七、心跳机制（阶段 4）

```
服务端定时器（每30秒触发）：
  for each 客户端:
    if (now - last_active > 90秒):
      断开连接，清理资源
    else if (now - last_active > 60秒):
      发送 PING 包

客户端收到 PING → 立即回复 PONG
服务端收到任何消息 → 更新 last_active
```

## 八、错误处理

- 所有系统调用检查返回值
- `errno` 打印可读错误信息
- 客户端断开时优雅清理（close fd, 移除列表, 通知其他用户）
- 日志分级：INFO（连接/断开）、ERROR（系统错误）、DEBUG（收发内容）
