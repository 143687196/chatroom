#  C++ 即时通讯系统

C++17 + epoll + MySQL + WebSocket + Vue3 全栈聊天室。从零开始，经历 5 个阶段迭代（v1.0 学习版）→ 全面重构为四层架构（v2.0）。

---

## 项目结构

```
chatroom/
├── chatroom-v1/                   # v1.0 学习版（5 阶段迭代）
│   ├── include/ src/              # 阶段1-4 代码
│   └── legacy/                    # 阶段1 历史代码（学习参考）
│
└── chatroom-v2/                   # v2.0
    ├── server/                    # C++ 服务端（5300 行）
    │   ├── common/                # 基础设施：日志/配置/类型/工具
    │   ├── model/                 # 数据模型
    │   ├── repository/            # 数据访问层（MySQL CRUD）
    │   ├── service/               # 业务逻辑层
    │   ├── protocol/              # 协议编解码（二进制+JSON+WebSocket）
    │   ├── transport/             # 传输层（epoll 事件循环）
    │   └── handler/               # 消息分发
    ├── client_terminal/           # 终端客户端
    ├── client_web/                # Vue 3 Web 前端
    ├── sql/                       # 数据库建表脚本
    └── docs/                      # 5 份完整文档
```

---

## 技术栈

| 层级 | 技术 | 说明 |
|------|------|------|
| 语言 | C++17 | optional, shared_ptr, enum class, structured bindings |
| IO 模型 | epoll (Linux) | 单线程事件驱动，水平触发 |
| 数据库 | MySQL 8.0 | C API, 5 表 (users/messages/groups/group_members/friends) |
| 日志 | spdlog | 终端彩色 + 每日文件滚动 |
| 密码 | OpenSSL SHA256 + 随机盐 | 抗彩虹表攻击 |
| 构建 | CMake 3.16+ | Debug/Release 双模式 |
| 前端 | Vue 3 + Vite | SFC 单文件组件，Flexbox 布局 |
| 通信 | WebSocket (RFC 6455) + 自定义二进制协议 | 双协议支持 |
| JSON | nlohmann-json | 前后端统一消息格式 |

---

## 快速开始

### 环境要求

- Linux (WSL2 Ubuntu 24.04 测试通过)
- g++ 8+ (C++17), CMake 3.16+
- MySQL 8.0, libmysqlclient-dev
- Node.js 18+ (前端)

### 安装依赖

```bash
# C++ 依赖
sudo apt install -y libmysqlclient-dev libssl-dev libspdlog-dev nlohmann-json3-dev cmake g++

# 前端依赖
cd chatroom-v2/client_web && npm install
```

### 初始化数据库

```bash
sudo mysql -e "CREATE DATABASE IF NOT EXISTS chatroom DEFAULT CHARSET=utf8mb4;"
sudo mysql -e "CREATE USER IF NOT EXISTS 'chat'@'%' IDENTIFIED BY '123456';"
sudo mysql -e "GRANT ALL PRIVILEGES ON chatroom.* TO 'chat'@'%'; FLUSH PRIVILEGES;"
mysql -u chat -p123456 chatroom < chatroom-v2/sql/schema.sql
```

### 启动服务端

```bash
cd chatroom-v2/build
cmake .. -DCMAKE_BUILD_TYPE=Debug && make -j$(nproc)
cd server && ./chat_server 8888 8889
```

### 启动 Web 前端

```bash
cd chatroom-v2/client_web
npm run dev
# 浏览器打开 http://localhost:5173
```

---

## 功能特性

| 功能 | v1.0 | v2.0 |
|------|------|------|
| TCP 通信 | ✅ | ✅ |
| epoll 高并发 | ✅ (阶段4) | ✅ (核心架构) |
| 自定义协议 | ✅ 简单二进制 | ✅ 完整字段 + JSON |
| WebSocket | — | ✅ RFC 6455 自实现 |
| 用户注册/登录 | — | ✅ SHA256 + 随机盐 |
| 私聊 | — | ✅ (仅限好友) |
| 群聊 | ✅ 广播 | ✅ 群组管理 |
| 好友系统 | — | ✅ 添加/同意/拒绝 |
| 心跳检测 | ✅ 60s PING/90s 断开 | ✅ 同上 + WS 帧级 |
| 数据库 | — | ✅ MySQL 5 表 |
| 日志 | printf 宏 | ✅ spdlog 文件+终端 |
| Web 前端 | — | ✅ Vue 3 仿 QQ 界面 |
| 终端客户端 | ✅ | ✅ v2.0 协议升级 |

---

## 架构图

```
浏览器 (Vue 3)          终端客户端 (C++)
     │                       │
     │ WebSocket + JSON       │ TCP + 二进制协议
     ▼                       ▼
┌─────────────────────────────────────────┐
│  transport 层: TcpAcceptor / WsAcceptor │
│              ISession 抽象接口           │
├─────────────────────────────────────────┤
│  protocol 层: BinaryCodec / JsonCodec   │
│              WsFrameCodec / Message     │
├─────────────────────────────────────────┤
│  service 层: Auth / Chat / Group / Friend│
├─────────────────────────────────────────┤
│  repository 层: User / Message / Group / Friend │
├─────────────────────────────────────────┤
│              MySQL 8.0                  │
└─────────────────────────────────────────┘
```

---

## 并发测试

```bash
cd chatroom-v2/tests
g++ -std=c++17 -pthread stress_client.cpp -o stress_client
./stress_client 127.0.0.1 8888 1000 5
# 输出: 1000 连接, 0 失败, 1851 QPS, 9259 消息/秒
```

---

## 文档

| 文档 | 说明 |
|------|------|
| `服务端架构文档.md` | 数据流全景、设计模式、快速定位指南 |
| `服务端API参考.md` | 每个接口签名、枚举值、消息类型速查表 |
| `全技术栈详解.md` | 17 个技术点从零讲解 |
| `阶段6-Web前端教程.md` | Vue 3 零基础教程 |
| `开发记录.md` | 完整开发过程 + Bug 复盘 |

---

## 学习路线

| 阶段 | 主题 | 核心收获 |
|------|------|------|
| **v1.0 阶段1** | 单线程 TCP | socket/bind/listen/accept/connect/send/recv |
| **v1.0 阶段2** | 多线程群聊 | std::thread, mutex, lock_guard |
| **v1.0 阶段3** | 粘包 + 协议 | htonl/ntohl, 长度前缀定界, termios |
| **v1.0 阶段4** | epoll + 心跳 | epoll_create/ctl/wait, 事件驱动 |
| **v2.0 Phase 0-1** | 基础设施 + 数据层 | CMake, spdlog, MySQL C API, Repository 模式 |
| **v2.0 Phase 2** | 业务层 | 分层架构, 密码加盐, 依赖注入 |
| **v2.0 Phase 3** | 协议层 | 二进制/JSON 编解码, RFC 6455, 双协议设计 |
| **v2.0 Phase 4** | 传输层 | ISession 抽象, reactor 模式, HTTP Upgrade |
| **v2.0 Phase 5.5** | 好友系统 | 多对多关系, 服务端推送 |
| **v2.0 Phase 6** | Web 前端 | Vue 3 SFC, WebSocket, Flexbox |
