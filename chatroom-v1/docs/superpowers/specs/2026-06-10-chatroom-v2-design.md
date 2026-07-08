# C++聊天室 v2 — 架构设计文档

**日期**：2026-06-10  
**状态**：已确认  
**前置项目**：chatroom v1.0 (5阶段学习项目)  
**目标**：从学习项目升级为接近企业级的中型 C++ 后端 + Web 前端项目

---

## 一、项目定位

| 维度 | v1.0 (已完成) | v2.0 (本文档) |
|------|------|------|
| 定位 | 课程设计级学习项目 | 接近企业级的中型项目 |
| 架构 | 扁平单文件堆叠 | 四层分层架构 |
| 数据 | 纯内存，无持久化 | MySQL 持久化用户+消息 |
| 认证 | 无（昵称自由输入） | 账号密码注册/登录 |
| 聊天模式 | 仅广播群聊 | 私聊 + 群聊 |
| 日志 | printf 宏 | spdlog 文件+终端双输出 |
| 前端 | 纯终端 | Web (Vue3) + 终端 (保留) |
| C++ 标准 | C++11 | C++17 |
| 通信协议 | TCP 自定义二进制 | TCP 二进制 + WebSocket JSON 双协议 |
| 构建 | CMake + Make | CMake + vcpkg (依赖管理) |

## 二、技术栈

| 层 | 技术 | 理由 |
|------|------|------|
| 语言标准 | C++17 | `string_view`, `optional`, `variant`, structured bindings, `filesystem` |
| 构建系统 | CMake 3.16+ + vcpkg | 管理第三方依赖(MySQL, spdlog, WebSocket) |
| 网络层(TCP) | 自实现 epoll | 继承 v1.0，改造为 transport 层 |
| 网络层(WebSocket) | 自实现 RFC 6455 握手 + 帧编解码 | 核心协议学习价值高，避免引入重量级 HTTP 库 |
| 数据库 | MySQL 8.0 (C API) | 工业标准，Ubuntu 仓库直接安装 |
| 日志 | spdlog | 头文件库，异步日志，支持文件轮转 |
| 密码哈希 | OpenSSL EVP (SHA-256 + 盐) | 避免引入 bcrypt 额外依赖 |
| 前端框架 | Vue 3 (CDN 引入，无需 Node.js 构建) | 渐进式学习，浏览器直接可用 |
| 前端通信 | WebSocket (原生 JS API) | 双工实时通信，零依赖 |

### 为什么 C++17 而不是 C++20

C++20 的 `ranges`、`coroutines` 对学习价值高但项目复杂度会增加过多。C++17 的主要改进（`string_view`、`optional`、`variant`、结构化绑定、`if constexpr`）已经足够提升代码质量且编译器支持非常成熟。

## 三、项目目录结构

```
chatroom-v2/
├── CMakeLists.txt                  # 顶层 CMake
├── vcpkg.json                      # vcpkg 依赖声明
├── README.md
├── docs/
│   ├── PROJECT_SPEC_V2.md          # 新版本开发规范
│   ├── DEV_RECORD_V2.md            # 新版本开发过程记录
│   ├── ARCHITECTURE.md             # 架构说明文档
│   └── API.md                      # 协议 / 消息类型参考
│
├── server/                         # ====== 服务端 ======
│   ├── CMakeLists.txt
│   │
│   ├── main.cpp                    # 入口：启动 transport 层
│   │
│   ├── transport/                  # 传输层：网络 IO
│   │   ├── isession.h              #   抽象接口：统一 TCP/WS 连接
│   │   ├── tcp_acceptor.h/cpp      #   TCP acceptor (epoll)
│   │   ├── tcp_session.h/cpp       #   TCP 客户端会话
│   │   ├── ws_acceptor.h/cpp       #   WebSocket acceptor
│   │   └── ws_session.h/cpp        #   WebSocket 会话（含握手+帧编解码）
│   │
│   ├── protocol/                   # 协议层：字节流 ↔ Message
│   │   ├── message.h               #   统一消息对象
│   │   ├── binary_codec.h/cpp      #   二进制编解码（终端客户端用）
│   │   ├── json_codec.h/cpp        #   JSON 编解码（Web 前端用）
│   │   └── ws_frame.h/cpp          #   WebSocket 帧编解码 (RFC 6455)
│   │
│   ├── service/                    # 业务层：业务逻辑
│   │   ├── auth_service.h/cpp      #   登录 / 注册
│   │   ├── chat_service.h/cpp      #   私聊 / 群聊消息处理
│   │   ├── user_service.h/cpp      #   用户管理
│   │   └── group_service.h/cpp     #   群组管理
│   │
│   ├── repository/                 # 数据访问层：MySQL CRUD
│   │   ├── database.h/cpp          #   MySQL 连接池 + 初始化
│   │   ├── user_repo.h/cpp         #   用户表操作
│   │   ├── message_repo.h/cpp      #   消息表操作
│   │   └── group_repo.h/cpp        #   群组表操作
│   │
│   ├── model/                      # 数据模型（纯结构体）
│   │   ├── user.h                  #   User {id, account, nickname, ...}
│   │   ├── message.h               #   Message (已在 protocol/ 中)
│   │   └── group.h                 #   Group {id, name, owner_id, ...}
│   │
│   └── common/                     # 公共基础设施
│       ├── config.h/cpp            #   配置读取（端口、DB连接串等）
│       ├── logger.h/cpp            #   日志系统封装 (spdlog)
│       ├── types.h                 #   公共类型定义
│       └── utils.h/cpp             #   工具函数
│
├── client_terminal/                # ====== 终端客户端 (保留+升级) ======
│   ├── CMakeLists.txt
│   ├── main.cpp                    #   入口（新增登录流程）
│   ├── chat_client.h/cpp           #   升级：支持协议扩展+认证
│   └── (保留 v1.0 的其他文件结构)
│
├── client_web/                     # ====== Web 前端 ======
│   ├── index.html                  #   入口页面
│   ├── css/
│   │   └── style.css               #   样式
│   └── js/
│       ├── app.js                  #   Vue 3 应用入口
│       ├── components/             #   Vue 组件
│       │   ├── login.js            #     登录/注册页面
│       │   ├── chat.js             #     聊天主界面
│       │   ├── sidebar.js          #     会话列表（好友/群组）
│       │   ├── message-list.js     #     消息列表
│       │   └── input-area.js       #     消息输入区
│       └── services/
│           └── websocket.js        #     WebSocket 连接管理
│
└── sql/                            # ====== 数据库脚本 ======
    ├── schema.sql                  #   建表语句
    └── seed.sql                    #   测试数据
```

## 四、数据库设计

### 4.1 ER 关系

```
users ──1:N──→ messages (sender)
users ──1:N──→ messages (receiver)
users ──1:N──→ group_members
groups ─1:N──→ group_members
groups ─1:N──→ messages
```

### 4.2 表结构

```sql
-- 用户表
CREATE TABLE users (
    id          INT PRIMARY KEY AUTO_INCREMENT,
    account     VARCHAR(20)  NOT NULL UNIQUE,   -- 登录账号(6位数字,服务端生成)
    password    VARCHAR(128) NOT NULL,           -- SHA-256(密码+盐) 的 hex 字符串
    salt        VARCHAR(32)  NOT NULL,           -- 随机盐(16字节hex)
    nickname    VARCHAR(32)  NOT NULL,           -- 显示昵称
    status      TINYINT      DEFAULT 1,         -- 1=在线 0=离线
    last_login  DATETIME,                        -- 最后登录时间
    created_at  DATETIME     DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_account (account)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- 消息表（私聊+群聊统一）
CREATE TABLE messages (
    id          BIGINT PRIMARY KEY AUTO_INCREMENT,
    sender_id   INT          NOT NULL,           -- FK → users.id
    receiver_id INT          DEFAULT NULL,       -- NULL=群聊 非NULL=私聊
    group_id    INT          DEFAULT NULL,       -- NULL=私聊 非NULL=群聊
    content     TEXT         NOT NULL,
    created_at  DATETIME     DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_group_time   (group_id, created_at DESC),
    INDEX idx_private      (sender_id, receiver_id, created_at DESC),
    INDEX idx_user_messages (sender_id, created_at DESC),
    FOREIGN KEY (sender_id)   REFERENCES users(id),
    FOREIGN KEY (receiver_id) REFERENCES users(id),
    FOREIGN KEY (group_id)    REFERENCES groups(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- 群组表
CREATE TABLE groups (
    id          INT PRIMARY KEY AUTO_INCREMENT,
    name        VARCHAR(50)  NOT NULL,
    owner_id    INT          NOT NULL,           -- FK → users.id
    created_at  DATETIME     DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (owner_id) REFERENCES users(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- 群成员表
CREATE TABLE group_members (
    group_id    INT,
    user_id     INT,
    joined_at   DATETIME DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (group_id, user_id),
    FOREIGN KEY (group_id) REFERENCES groups(id),
    FOREIGN KEY (user_id)  REFERENCES users(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
```

### 4.3 查询场景

| 场景 | SQL |
|------|-----|
| 用户登录 | `SELECT * FROM users WHERE account=?` |
| 注册 | `INSERT INTO users (account,password,salt,nickname) VALUES (...)` |
| 拉取最近50条群聊 | `SELECT m.*,u.nickname FROM messages m JOIN users u ON m.sender_id=u.id WHERE m.group_id=? ORDER BY m.created_at DESC LIMIT 50` |
| 拉取两人私聊记录 | `... WHERE ((sender_id=? AND receiver_id=?) OR (sender_id=? AND receiver_id=?)) ORDER BY created_at DESC LIMIT 50` |
| 在线用户列表 | `SELECT id,account,nickname FROM users WHERE status=1` |

## 五、分层架构详解

### 5.1 transport 层

```
职责：管理网络连接，接收原始字节流，交给 protocol 层解析
输入：epoll 事件 → recv() → 字节流
输出：字节流 → ISession::on_data(bytes)

核心接口：
  class ISession {
  public:
      virtual ~ISession() = default;
      virtual int  fd() const = 0;
      virtual void on_data(const std::string& bytes) = 0;  // 收到数据时回调
      virtual void send(const std::string& bytes) = 0;     // 发送数据
      virtual void close() = 0;                            // 关闭连接
  protected:
      // 子类调用此方法通知上层有新消息
      std::function<void(std::shared_ptr<ISession>, Message)> on_message_;
  };

关键实现：
  TcpSession  — 实现 ISession，on_data() 调用 BinaryCodec::decode()
  WsSession   — 实现 ISession，on_data() 先解析 WebSocket 帧，再调用 JsonCodec::decode()
```

### 5.2 protocol 层

```
职责：字节流 ↔ Message 对象 双向转换
输入：字节流 → decode() → Message
输出：Message → encode() → 字节流

核心类型：
  struct Message {
      Type type;             // 消息类型枚举
      int  sender_id;
      int  receiver_id;
      int  group_id;
      int  request_id;       // 请求-响应对应
      std::string content;   // 消息正文
      std::string extra;     // 扩展字段(JSON)
  };

编解码器：
  BinaryCodec  — 终端客户端使用，扩展后的二进制协议
  JsonCodec    — Web 前端使用，JSON 字符串 ↔ Message
  WsFrameCodec — WebSocket 帧编解码 (RFC 6455)
```

### 5.3 扩展后的二进制协议

```
原有帧格式不变，MessageType 枚举扩展：

  数据方向 (0x01-0x04 保留)：
    0x01 MSG_NORMAL      — 普通聊天消息 (v1.0)
    0x02 MSG_SYSTEM      — 系统消息 (v1.0)
    0x03 MSG_PING        — 心跳请求 (v1.0)
    0x04 MSG_PONG        — 心跳响应 (v1.0)

  认证体系 (0x10-0x1F)：
    0x10 MSG_LOGIN_REQ       — 登录请求  (extra="account:password")
    0x11 MSG_LOGIN_RESP      — 登录响应  (extra="ok:account" 或 "fail:原因")
    0x12 MSG_REGISTER_REQ    — 注册请求  (extra="password:nickname")
    0x13 MSG_REGISTER_RESP   — 注册响应  (extra="ok:分配的账号" 或 "fail:原因")

  聊天扩展 (0x20-0x2F)：
    0x20 MSG_CHAT_PRIVATE    — 私聊消息  (receiver_id 有效)
    0x21 MSG_CHAT_GROUP      — 群聊消息  (group_id 有效)
    0x22 MSG_HISTORY_REQ     — 拉取历史  (extra=JSON参数)
    0x23 MSG_HISTORY_RESP    — 历史响应  (extra=JSON消息列表)

  群组管理 (0x30-0x3F)：
    0x30 MSG_GROUP_CREATE    — 创建群组
    0x31 MSG_GROUP_JOIN      — 加入群组
    0x32 MSG_GROUP_LEAVE     — 离开群组
```

### 5.4 service 层

```
AuthService:
  login(account, password) → {ok, user_id, nickname}
  register(password, nickname) → {ok, account}      // 服务端分配账号

ChatService:
  send_private(sender_id, receiver_id, content) → ok/fail
  send_group(sender_id, group_id, content) → ok/fail
  fetch_history(user_id, target_id, is_group, limit) → vector<Message>
  broadcast_online_users() → 通知所有在线用户列表变化

GroupService:
  create(owner_id, name) → {ok, group_id}
  join(group_id, user_id) → ok/fail
  leave(group_id, user_id) → ok/fail
  list_my_groups(user_id) → vector<Group>
  list_members(group_id) → vector<User>
```

### 5.5 repository 层

```
UserRepo:
  find_by_account(account) → optional<User>
  find_by_id(id) → optional<User>
  create(password_hash, salt, nickname) → User (含分配的 account)
  update_status(user_id, status)

MessageRepo:
  save(sender_id, receiver_id, group_id, content) → Message
  fetch_private_history(user_a, user_b, limit) → vector<Message>
  fetch_group_history(group_id, limit) → vector<Message>

GroupRepo:
  create(name, owner_id) → Group
  add_member(group_id, user_id)
  remove_member(group_id, user_id)
  find_by_user(user_id) → vector<Group>
  get_members(group_id) → vector<User>
```

## 六、消息流示例

### 6.1 终端客户端登录流程

```
终端客户端                        服务端
    │                               │
    │ MSG_LOGIN_REQ                  │
    │ extra="account:password"       │
    │ ──────────────────────────→   │
    │                               │ transport → BinaryCodec::decode → Message
    │                               │ service → AuthService::login()
    │                               │   → UserRepo::find_by_account()
    │                               │   → SHA256(password+salt) == stored?
    │                               │
    │ MSG_LOGIN_RESP                │
    │ extra="ok:80001:Alice"        │
    │ ←──────────────────────────   │
    │                               │
    │ (登录成功后进入聊天模式)         │ 更新在线状态 → 广播在线用户列表变化
```

### 6.2 Web 前端私聊流程

```
浏览器 A                          服务端                         浏览器 B
    │                               │                               │
    │ {"type":"CHAT_PRIVATE",       │                               │
    │  "receiver_id":2,             │                               │
    │  "content":"你好"}             │                               │
    │ ────────────────────────────→ │                               │
    │                               │ JsonCodec::decode → Message    │
    │                               │ ChatService::send_private()     │
    │                               │  → MessageRepo::save()          │
    │                               │  → 查找 B 的 session            │
    │                               │  → JsonCodec::encode(Message)   │
    │                               │  ────────────────────────────→ │
    │                               │  {"type":"CHAT_PRIVATE",       │
    │                               │   "sender_id":1,               │
    │                               │   "sender_name":"Alice",       │
    │                               │   "content":"你好"}             │
    │                               │                               │ 显示消息
```

## 七、WebSocket 协议实现

### 7.1 握手

```
客户端 → 服务端 (HTTP Upgrade):
  GET /chat HTTP/1.1
  Upgrade: websocket
  Connection: Upgrade
  Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==
  Sec-WebSocket-Version: 13

服务端 → 客户端:
  HTTP/1.1 101 Switching Protocols
  Upgrade: websocket
  Connection: Upgrade
  Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=
```

### 7.2 数据帧格式 (RFC 6455)

```
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
+-+-+-+-+-------+-+-------------+-------------------------------+
|F|R|R|R| opcode|M| Payload len |    Extended payload length    |
|I|S|S|S|  (4)  |A|     (7)     |             (16/64)           |
|N|V|V|V|       |S|             |   (if payload len==126/127)   |
| |1|2|3|       |K|             |                               |
+-+-+-+-+-------+-+-------------+ - - - - - - - - - - - - - - -+
|     Extended payload length continued, if payload len==127    |
+ - - - - - - - - - - - - - - - +-------------------------------+
|                               |Masking-key, if MASK set to 1  |
+-------------------------------+-------------------------------+
| Masking-key (only if masked)  |          Payload Data         |
+-------------------------------- - - - - - - - - - - - - - - -+
```

## 八、前端设计

### 8.1 页面结构

```
┌──────────────────────────────────────────────┐
│  ┌──────────┐  ┌───────────────────────────┐  │
│  │  侧边栏    │  │    消息区域                  │  │
│  │           │  │                            │  │
│  │  在线用户   │  │  [Alice]: 你好！            │  │
│  │  ─ Alice  │  │  [Bob]:   嗨，在吗？        │  │
│  │  ─ Bob    │  │  [Alice]: 在的！            │  │
│  │  ─ Carol  │  │                            │  │
│  │           │  │                            │  │
│  │  群组      │  │                            │  │
│  │  ─ 技术群   │  │                            │  │
│  │           │  │                            │  │
│  │           │  │                            │  │
│  └──────────┘  ├───────────────────────────┤  │
│                │  输入区                      │  │
│                │  ┌─────────────────────────┐│  │
│                │  │ 输入消息...          [发送]││  │
│                │  └─────────────────────────┘│  │
│                └───────────────────────────┘  │
└──────────────────────────────────────────────┘
```

### 8.2 Vue 3 组件树

```
App
├── LoginPanel (登录/注册界面)
│   ├── 账号输入框
│   ├── 密码输入框
│   ├── 登录按钮
│   └── 注册按钮
│
└── ChatPanel (聊天主界面，登录后显示)
    ├── Sidebar
    │   ├── OnlineUserList (在线用户列表，点击发起私聊)
    │   └── GroupList (我的群组列表，点击进入群聊)
    │
    └── ChatArea
        ├── MessageList (消息列表，自动滚动到底部)
        └── InputArea (消息输入框 + 发送按钮)
```

### 8.3 关键技术点

| 技术点 | 方案 |
|------|------|
| Vue 引入方式 | CDN (`unpkg.com/vue@3`) ，无需 Node.js 构建 |
| 组件定义 | 纯 JS 对象 `{template, data, methods}` |
| WebSocket | 浏览器原生 `new WebSocket("ws://host:8889/chat")` |
| 样式 | 纯 CSS，Flexbox 布局 |
| 状态管理 | Vue 3 `reactive()` API |

## 九、日志系统

### 9.1 spdlog 集成

```cpp
// common/logger.h
#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/daily_file_sink.h>

// 初始化（main 中调用一次）
void init_logger() {
    auto console = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    auto file = std::make_shared<spdlog::sinks::daily_file_sink_mt>("logs/chatroom.log", 0, 0);
    auto logger = std::make_shared<spdlog::logger>("chatroom", spdlog::sinks_init_list{console, file});
    spdlog::register_logger(logger);
    spdlog::set_level(spdlog::level::debug);  // 开发阶段
}
```

### 9.2 日志使用规范

| 级别 | 用途 | 示例 |
|------|------|------|
| `trace` | 协议帧原始字节 dump | 收到 WebSocket 帧的 hex dump |
| `debug` | 开发调试信息 | `recv 返回 128 字节` |
| `info` | 正常业务流程 | `用户 Alice(800001) 登录成功` |
| `warn` | 可恢复的异常 | `发送 PING 超时，idle=65s` |
| `error` | 系统错误 | `MySQL 连接失败: Connection refused` |

## 十、密码安全

### 10.1 注册流程

```
1. 用户输入密码 "mypassword"
2. 服务端生成随机盐: openssl rand -hex 16 → "a3f2b8c1..."
3. 计算哈希: SHA256("mypassword" + "a3f2b8c1...") → 64位hex字符串
4. 存入数据库: password=哈希值, salt=盐值
```

### 10.2 登录验证

```
1. 根据 account 查询 salt 和 password
2. SHA256(用户输入的密码 + 数据库中的salt) == 数据库中的password ?
3. 相等 → 登录成功，不等 → 密码错误
```

## 十一、构建与依赖

### 11.1 vcpkg.json

```json
{
  "name": "chatroom-v2",
  "version": "2.0.0",
  "dependencies": [
    "spdlog",
    "libmysql",
    "openssl",
    "nlohmann-json"
  ]
}
```

### 11.2 编译命令

```bash
# 安装依赖
vcpkg install --triplet=x64-linux

# 构建
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Debug \
         -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake
make -j$(nproc)
```

## 十二、实施阶段

| 阶段 | 内容 | 预计产物 |
|------|------|------|
| **Phase 0: 基础设施** | 目录结构、CMake+vcpkg、spdlog 集成、MySQL 建表 | 空项目骨架可编译 |
| **Phase 1: repository 层** | UserRepo、MessageRepo、GroupRepo + 单元测试 | 数据层完整可用 |
| **Phase 2: service 层** | AuthService、ChatService、UserService、GroupService | 业务逻辑可用 |
| **Phase 3: protocol 层** | Message 定义、BinaryCodec 扩展、JsonCodec、WsFrameCodec | 协议编解码完整 |
| **Phase 4: transport 层** | ISession 接口、TcpAcceptor/TcpSession、WsAcceptor/WsSession | 双协议接入可用 |
| **Phase 5: 集成** | main.cpp 组装、端到端联调、终端客户端升级 | 服务端完整可运行 |
| **Phase 6: Web 前端** | Vue3 页面、WebSocket 对接、样式 | 浏览器可用 |
| **Phase 7: 测试** | 功能测试、性能测试、安全测试 | 测试报告 |
