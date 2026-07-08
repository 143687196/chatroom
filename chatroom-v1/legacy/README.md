# 历史版本（学习参考）

本目录存放阶段1的代码，作为 Socket API 入门学习参考。

## 文件说明

| 文件 | 说明 | 对应阶段 |
|------|------|------|
| `include/tcp_server.h` | 单线程 TCP 服务端声明 | 阶段1 |
| `include/tcp_client.h` | 单线程 TCP 客户端声明 | 阶段1 |
| `src/tcp_server.cpp` | 单线程 TCP 服务端实现 | 阶段1 |
| `src/tcp_client.cpp` | 单线程 TCP 客户端实现 | 阶段1 |

## 阶段1 功能

- 服务端启动监听
- 客户端连接
- 一对一消息 Echo 回显
- quit 退出

## 知识点

- `socket()` / `bind()` / `listen()` / `accept()` — TCP 服务端标准启动流程
- `connect()` — 客户端发起三次握手
- `send()` / `recv()` — 收发数据
- `SO_REUSEADDR` — 端口复用
- 从阶段2 开始，项目使用 `chat_server` / `chat_client` 替代这两个简单版本

这些代码**不参与编译**，仅供阅读对比学习。
