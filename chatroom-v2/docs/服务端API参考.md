# 聊天室 v2.0 服务端 API 参考

> **用途**：维护定位问题、二次开发查阅接口，无需翻源码。
> **最后更新**：2026-07-03

---

## 目录

- [一、项目入口](#一项目入口)
- [二、common/ 基础设施](#二common-基础设施)
- [三、model/ 数据模型](#三model-数据模型)
- [四、repository/ 数据访问层](#四repository-数据访问层)
- [五、service/ 业务逻辑层](#五service-业务逻辑层)
- [六、handler/ 消息分发层](#六handler-消息分发层v21-新增)
- [七、protocol/ 协议编解码层](#七protocol-协议编解码层)
- [八、transport/ 传输层](#八transport-传输层)
- [九、全局常量速查](#九全局常量速查)
- [十、消息类型速查表](#十消息类型速查表)

---

## 一、项目入口

### `server/main.cpp`

**职责**：组装四层架构 + epoll 事件循环 + 消息分发回调 + 心跳 + 优雅退出

**全局变量**：

| 变量 | 类型 | 说明 |
|------|------|------|
| `g_config` | `ServerConfig` | 服务端配置（命令行 > 默认值） |
| `g_database` | `Database` | 数据库连接（RAII，程序结束自动关闭） |
| `g_running` | `bool` | 事件循环开关（信号处理设为 false） |

**六块结构**：

| 块 | 行 | 内容 |
|------|------|------|
| 1 | ~30-80 | 初始化：日志→配置→数据库→Repository→Service |
| 2 | ~80-150 | 自动验收测试：Phase 1-3 全部验证 |
| 3 | ~150-170 | 启动 TcpAcceptor + WsAcceptor |
| 4 | ~170-330 | `on_message` 回调：switch(msg.type) 分发到各 service |
| 5 | ~330-490 | epoll 事件循环 + 心跳检查 |
| 6 | ~490-510 | 优雅退出：关连接→清 epoll→用户下线 |

**关键辅助函数**：

```cpp
// 根据 fd 查找 session（遍历 TCP + WS 两个 acceptor 的所有 session）
std::shared_ptr<ISession> find_session(TcpAcceptor& tcp, WsAcceptor& ws, int fd);
```

**消息回调分发表**（在 `on_message` lambda 中）：

| msg.type | 处理 |
|------|------|
| `SYSTEM_NOTIFY` + content="disconnected" | 用户离线 → `remove_session()` |
| `LOGIN_REQ` | 解析 extra → `auth_svc.login()` → `session->set_user_id()` |
| `REGISTER_REQ` | 解析 extra → `auth_svc.register_user()` |
| `CHAT_PRIVATE` | `chat_svc.send_private()` → `find_by_user()` 推送在线接收者 |
| `CHAT_GROUP` | `chat_svc.send_group()` → `list_members()` 群发所有在线成员 |
| `PONG` | 仅日志，活跃时间在事件循环中更新 |

**心跳参数**（在事件循环末尾）：

- 60s 空闲→发 PING（`g_config.heartbeat_idle_sec`）
- 90s 无响应→断开（`g_config.heartbeat_dead_sec`）
- 利用 `epoll_wait(1000ms)` 超时触发检查

---

## 二、common/ 基础设施

### `common/types.h`

**枚举 `MsgType`**（`uint8_t`，17 种消息类型）：

| 枚举值 | 数值 | 方向 | 说明 |
|------|------|------|------|
| `SYSTEM_NOTIFY` | `0x02` | S→C | 系统通知（加入/离开/错误提示） |
| `PING` | `0x03` | S→C | 心跳请求 |
| `PONG` | `0x04` | C→S | 心跳响应 |
| `LOGIN_REQ` | `0x10` | C→S | 登录请求，extra="account:password" |
| `LOGIN_RESP` | `0x11` | S→C | 登录响应，extra="ok:account:nickname" 或 "fail:原因" |
| `REGISTER_REQ` | `0x12` | C→S | 注册请求，extra="password:nickname" |
| `REGISTER_RESP` | `0x13` | S→C | 注册响应，extra="ok:account" 或 "fail:原因" |
| `CHAT_PRIVATE` | `0x20` | 双向 | 私聊消息，receiver_id=目标用户 |
| `CHAT_GROUP` | `0x21` | 双向 | 群聊消息，group_id=目标群 |
| `HISTORY_REQ` | `0x22` | C→S | 拉取历史记录请求，extra=JSON参数 |
| `HISTORY_RESP` | `0x23` | S→C | 历史记录响应，extra=JSON消息列表 |
| `GROUP_CREATE` | `0x30` | C→S | 创建群组，extra=群名 |
| `GROUP_JOIN` | `0x31` | C→S | 加入群组，group_id=目标群 |
| `GROUP_LEAVE` | `0x32` | C→S | 离开群组，group_id=目标群 |
| `GROUP_LIST` | `0x33` | C→S | 请求群组列表 |
| `GROUP_MEMBERS` | `0x34` | C→S | 请求群成员列表，group_id=目标群 |
| `FRIEND_ADD_REQ` | `0x40` | C→S | 添加好友请求，receiver_id=目标用户 |
| `FRIEND_ADD_RESP` | `0x41` | S→C | 添加好友结果，extra="ok"或"fail:原因" |
| `FRIEND_ACCEPT` | `0x42` | C→S | 同意好友请求，extra=请求ID |
| `FRIEND_REJECT` | `0x43` | C→S | 拒绝好友请求，extra=请求ID |
| `FRIEND_LIST` | `0x44` | C→S | 请求好友列表 |
| `FRIEND_LIST_RESP` | `0x45` | S→C | 好友列表响应，extra=JSON |
| `FRIEND_PENDING` | `0x46` | C→S | 请求待处理好友申请 |
| `FRIEND_PENDING_RESP` | `0x47` | S→C | 待处理申请响应，extra=JSON |
| `ONLINE_USERS` | `0x50` | C→S | 请求在线用户列表 |
| `ONLINE_USERS_RESP` | `0x51` | S→C | 在线用户列表响应，extra=JSON |

**枚举 `UserStatus`**（`uint8_t`）：

| 值 | 说明 |
|------|------|
| `OFFLINE = 0` | 离线 |
| `ONLINE = 1` | 在线 |

**结构体 `Result`**：

```cpp
struct Result {
    bool ok;              // 操作是否成功
    std::string message;  // 成功时为空或"ok:..."，失败时为错误描述
};
```

---

### `common/config.h`

**结构体 `ServerConfig`**：

```cpp
struct ServerConfig {
    // 网络
    int tcp_port = 8888;           // TCP 端口（终端客户端）
    int ws_port  = 8889;           // WebSocket 端口（浏览器）

    // MySQL
    std::string db_host     = "localhost";
    int         db_port     = 3306;
    std::string db_user     = "chat";
    std::string db_password = "123456";
    std::string db_name     = "chatroom";

    // 心跳
    int heartbeat_idle_sec = 60;   // 空闲多少秒发 PING
    int heartbeat_dead_sec = 90;   // 多少秒无响应断开

    // 日志
    std::string log_path = "logs/";
    bool   debug_mode    = true;
};
```

**函数**：

```cpp
// 解析命令行参数：./chat_server [tcp_port] [ws_port]
ServerConfig parse_args(int argc, char* argv[]);
```

---

### `common/logger.h`

**函数**：

```cpp
// 初始化日志系统：终端彩色(debug级) + 每日滚动文件(info级，路径 logs/chatroom.log)
// 应在 main() 最开始调用
void init_logger();
```

**使用方式**（spdlog 全局函数）：

```cpp
spdlog::trace("...");  // 最详细
spdlog::debug("...");  // 调试信息
spdlog::info("...");   // 正常运行日志
spdlog::warn("...");   // 警告
spdlog::error("...");  // 错误
// 格式化：spdlog::info("端口: {} 用户: {}", port, account);
```

---

### `common/utils.h`

**函数**：

```cpp
// SHA256 哈希（OpenSSL EVP），返回 64 字符 hex 字符串
// 示例：sha256("hello") → "2cf24dba5fb0a30e..."
std::string sha256(const std::string& input);

// 密码学安全随机 hex 字符串（OpenSSL RAND_bytes）
// 示例：random_hex(16) → "a3f2b8c1e9d45607"
std::string random_hex(int length);

// 生成 6 位数字账号（100000-999999）
// 示例：generate_account() → "809970"
std::string generate_account();
```

---

## 三、model/ 数据模型

### `model/user.h`

**结构体 `User`**：

```cpp
struct User {
    int         id         = 0;           // 自增主键，0=未初始化
    std::string account;                  // 6位数字登录账号
    std::string nickname;                 // 显示昵称
    std::string password_hash;            // SHA256(password + salt)，64字符hex
    std::string salt;                     // 随机盐，16字符hex
    int         status     = 0;           // 0=离线 1=在线
    std::string last_login;              // 最后登录时间(DATETIME字符串)
    std::string created_at;              // 注册时间
};
```

---

### `model/group.h`

**结构体 `Group`**：

```cpp
struct Group {
    int         id         = 0;           // 群组ID（自增）
    std::string name;                     // 群名称
    int         owner_id   = 0;           // 群主user.id
    std::string created_at;              // 创建时间
};
```

**结构体 `GroupMember`**：

```cpp
struct GroupMember {
    int    user_id;                       // 成员user.id
    std::string nickname;                 // 成员昵称（JOIN users获取）
    std::string joined_at;               // 加入时间
};
```

---

## 四、repository/ 数据访问层

### `repository/database.h`

**类 `Database`**：

```cpp
class Database {
public:
    // 连接 MySQL（mysql_init → mysql_real_connect），失败返回 false
    bool connect(const ServerConfig& cfg);

    // 析构时自动 mysql_close
    ~Database();

    // 获取 MYSQL* 句柄（供 repository 层使用）
    MYSQL* handle();

    // 检查连接是否存活（mysql_ping）
    bool is_connected();
};
```

---

### `repository/user_repo.h`

**类 `UserRepo`**：

```cpp
class UserRepo {
public:
    explicit UserRepo(MYSQL* conn);

    // ===== 查询 =====
    std::optional<User> find_by_account(const std::string& account);
    std::optional<User> find_by_id(int id);

    // ===== 创建 =====
    User create(const std::string& password_hash, const std::string& salt,
                const std::string& account, const std::string& nickname);
    // 返回完整 User 对象；失败时 id=0

    // ===== 更新 =====
    void update_status(int user_id, int status);      // 0=离线 1=在线
    void update_last_login(int user_id);

    // ===== 其他 =====
    bool account_exists(const std::string& account);
    std::vector<User> get_online_users();
};
```

**返回值说明**：

- `find_by_xxx` 返回 `std::optional<User>`——找不到返回 `std::nullopt`
- `create` 返回 `User`——`id=0` 表示失败
- `update_xxx` 无返回值——失败仅打日志
- `get_online_users` 返回所有 `status=1` 的用户

---

### `repository/message_repo.h`

**结构体 `MessageRecord`**：

```cpp
struct MessageRecord {
    int64_t     id;               // 消息ID（BIGINT自增）
    int         sender_id;        // 发送者ID
    std::string sender_nickname;  // 发送者昵称（JOIN users）
    int         receiver_id;      // 私聊接收者，0=不适用
    int         group_id;         // 群聊ID，0=不适用
    std::string content;          // 消息正文
    std::string created_at;       // 发送时间
};
```

**类 `MessageRepo`**：

```cpp
class MessageRepo {
public:
    explicit MessageRepo(MYSQL* conn);

    MessageRecord save(int sender_id, int receiver_id, int group_id,
                       const std::string& content);
    // receiver_id > 0 → 私聊；group_id > 0 → 群聊
    // 返回完整记录（含sender_nickname）；失败时 id=0

    std::vector<MessageRecord> fetch_private_history(int user_a, int user_b, int limit = 50);
    // A和B之间的最近limit条私聊，按时间正序返回

    std::vector<MessageRecord> fetch_group_history(int group_id, int limit = 50);
    // 指定群的最近limit条消息，按时间正序返回

    std::vector<MessageRecord> fetch_recent_for_user(int user_id, int limit = 20);
    // 用户相关的所有最近消息（私聊+所在群聊），登录后初始展示用
};
```

---

### `repository/group_repo.h`

**类 `GroupRepo`**：

```cpp
class GroupRepo {
public:
    explicit GroupRepo(MYSQL* conn);

    Group create(const std::string& name, int owner_id);
    // 创建群组，群主自动加入为第一个成员
    // 返回完整 Group；失败时 id=0

    std::optional<Group> find_by_id(int group_id);

    void add_member(int group_id, int user_id);
    void remove_member(int group_id, int user_id);

    std::vector<Group> find_by_user(int user_id);        // 用户加入的所有群
    std::vector<GroupMember> get_members(int group_id);  // 群成员列表（含昵称）
    bool is_member(int group_id, int user_id);           // 用户是否在群中
};
```

---

### `repository/friend_repo.h`（v2.1 新增）

**结构体 `FriendRecord`**：

```cpp
struct FriendRecord {
    int    id;              // 关系记录 ID
    int    user_id;         // 发起方 user.id
    int    friend_id;       // 接收方 user.id
    int    status;          // 0=待同意 1=已同意 2=已拒绝
    std::string created_at;
};
```

**结构体 `FriendRequestInfo`**：

```cpp
struct FriendRequestInfo {
    int         request_id;     // 请求 ID（用于 accept/reject）
    int         from_user_id;   // 发起方 user.id
    std::string from_nickname;  // 发起方昵称
    std::string from_account;   // 发起方账号
    std::string created_at;     // 请求时间
};
```

**结构体 `FriendInfo`**：

```cpp
struct FriendInfo {
    int         user_id;    // 好友 user.id
    std::string account;    // 好友账号
    std::string nickname;   // 好友昵称
    int         status;     // 在线状态：0=离线 1=在线
};
```

**类 `FriendRepo`**：

```cpp
class FriendRepo {
public:
    explicit FriendRepo(MYSQL* conn);

    // 好友请求
    bool send_request(int user_id, int friend_id);     // 发起好友请求（A→B），已存在返回 false
    bool accept_request(int request_id);               // 同意（status: 0→1）
    bool reject_request(int request_id);               // 拒绝（status: 0→2）

    // 查询
    std::vector<FriendInfo> get_friends(int user_id);            // 好友列表（双向查询，status=1）
    std::vector<FriendRequestInfo> get_pending_requests(int);    // 待处理请求（别人发给我的，status=0）
    bool is_friend(int user_a, int user_b);                     // 判断是否为好友
    std::optional<FriendRecord> find_friendship(int a, int b);  // 查关系记录（任一方向）
};
```

**说明**：
- 好友关系只存一条记录（A→B），查询 B 的好友时双向匹配：`(user_id=A AND friend_id=B) OR (user_id=B AND friend_id=A)`
- `is_friend` 只认 `status=1`
- `send_request` 会先检查是否已有记录（任一方向），有则返回 false

---

## 五、service/ 业务逻辑层

### `service/auth_service.h`

**结构体 `AuthResult`**：

```cpp
struct AuthResult {
    bool ok = false;
    std::string message;     // "ok:account:nickname" 或 "fail:原因"
    int    user_id  = 0;
    std::string account;
    std::string nickname;
};
```

**类 `AuthService`**：

```cpp
class AuthService {
public:
    explicit AuthService(std::shared_ptr<UserRepo> user_repo);

    AuthResult login(const std::string& account, const std::string& password);
    // 流程：查库→取salt→SHA256(输入+salt)→比对→更新last_login+status→返回

    AuthResult register_user(const std::string& password, const std::string& nickname);
    // 流程：generate_account（防碰撞）→random_hex(16)→SHA256→UserRepo::create→返回
};
```

**login 失败原因**：`"账号不存在"`, `"密码错误"`  
**register 失败原因**：`"账号生成失败"`, `"注册失败：数据库写入错误"`

---

### `service/chat_service.h`

**结构体 `ChatResult`**：

```cpp
struct ChatResult {
    bool ok = false;
    std::string message;      // 失败时的错误描述
    MessageRecord record;     // 成功时为刚存储的消息记录
};
```

**结构体 `HistoryResult`**：

```cpp
struct HistoryResult {
    bool ok = false;
    std::vector<MessageRecord> messages;
};
```

**类 `ChatService`**：

```cpp
class ChatService {
public:
    ChatService(std::shared_ptr<MessageRepo> msg_repo,
                std::shared_ptr<UserRepo>    user_repo,
                std::shared_ptr<GroupRepo>   group_repo);

    ChatResult send_private(int sender_id, int receiver_id, const std::string& content);
    // 校验：接收者存在 + 非自己 → 存储 → 返回

    ChatResult send_group(int sender_id, int group_id, const std::string& content);
    // 校验：发送者是群成员 → 存储 → 返回

    HistoryResult fetch_private_history(int user_a, int user_b, int limit = 50);
    HistoryResult fetch_group_history(int group_id, int limit = 50);
    HistoryResult fetch_recent_for_user(int user_id, int limit = 20);
};
```

**send_private 失败原因**：`"不能给自己发私聊消息"`, `"接收者不存在"`, `"消息存储失败"`  
**send_group 失败原因**：`"你不是该群成员，无法发送消息"`, `"消息存储失败"`

---

### `service/group_service.h`

**结构体**：

```cpp
struct GroupResult { bool ok; std::string message; Group group; };
struct MemberListResult { bool ok; std::vector<GroupMember> members; };
struct GroupListResult { bool ok; std::vector<Group> groups; };
```

**类 `GroupService`**：

```cpp
class GroupService {
public:
    GroupService(std::shared_ptr<GroupRepo> group_repo,
                 std::shared_ptr<UserRepo>  user_repo);

    GroupResult create_group(const std::string& name, int owner_id);
    // 校验：群名非空 + 创建者存在 → GroupRepo::create → 返回

    Result join_group(int group_id, int user_id);
    // 校验：群存在 + 非重复加入 → add_member

    Result leave_group(int group_id, int user_id);
    // 校验：是群成员 → remove_member

    GroupListResult list_my_groups(int user_id);
    MemberListResult list_members(int group_id);
};
```

---

### `service/friend_service.h`（v2.1 新增）

**类 `FriendService`**：

```cpp
class FriendService {
public:
    FriendService(std::shared_ptr<FriendRepo> friend_repo,
                  std::shared_ptr<UserRepo>  user_repo);

    Result send_request(int from_user_id, int to_user_id);
    // 校验：不能加自己、对方存在、不是已有好友、不是已有待处理请求
    // 成功："好友请求已发送"  失败："不能添加自己为好友"/"对方账号不存在"/"你们已经是好友了"/
    //       "你已经发送过好友请求"/"对方已经向你发送了好友请求，请直接同意"

    Result accept_request(int user_id, int request_id);
    // 安全：只能同意发给自己的请求（通过 get_pending_requests 验证）
    // 成功："已添加为好友"  失败："请求不存在或已处理"/"操作失败"

    Result reject_request(int user_id, int request_id);
    // 同上，将 status 更新为 2

    std::vector<FriendInfo> get_friends(int user_id);
    std::vector<FriendRequestInfo> get_pending_requests(int user_id);
    std::vector<FriendInfo> get_online_users(int user_id);
    // 获取在线用户列表（排除自己），用于添加好友时浏览
};
```

---

### `service/chat_service.h` — v2.1 更新

**构造函数变更**：

```cpp
// v2.0
ChatService(shared_ptr<MessageRepo>, shared_ptr<UserRepo>, shared_ptr<GroupRepo>);

// v2.1（新增 friend_repo 参数，用于私聊好友校验）
ChatService(shared_ptr<MessageRepo>, shared_ptr<UserRepo>, shared_ptr<GroupRepo>,
            shared_ptr<FriendRepo>);
```

**`send_private` 新增校验**：
- 校验 3：`!friend_repo_->is_friend(sender_id, receiver_id)` → 返回 `"你们还不是好友，无法发送私聊消息。请先添加好友"`

---

## 六、handler/ 消息分发层（v2.1 新增）

### `handler/message_handler.h`

**类 `MessageHandler`**：

```cpp
class MessageHandler {
public:
    MessageHandler(AuthService&, ChatService&, GroupService&, FriendService&,
                   shared_ptr<UserRepo>, TcpAcceptor&, WsAcceptor&);

    void handle(shared_ptr<ISession> session, const Message& msg);
    // 总入口：根据 msg.type 分发到以下私有方法

private:
    // ---- 认证 ----
    void handle_login(...);
    void handle_register(...);

    // ---- 聊天 ----
    void handle_private_chat(...);
    void handle_group_chat(...);
    void handle_history_req(...);

    // ---- 群组 ----
    void handle_group_create(...);
    void handle_group_join(...);
    void handle_group_leave(...);
    void handle_group_list(...);
    void handle_group_members(...);

    // ---- 好友 (v2.1新增) ----
    void handle_friend_add_req(...);   // FRIEND_ADD_REQ → friend_svc_.send_request()
    void handle_friend_accept(...);    // FRIEND_ACCEPT  → friend_svc_.accept_request()
    void handle_friend_reject(...);    // FRIEND_REJECT  → friend_svc_.reject_request()
    void handle_friend_list(...);      // FRIEND_LIST    → friend_svc_.get_friends()
    void handle_friend_pending(...);   // FRIEND_PENDING → friend_svc_.get_pending_requests()
    void handle_online_users(...);     // ONLINE_USERS   → friend_svc_.get_online_users()
};
```

**switch 分发表**（`handle()` 方法中）：

| msg.type | 调用 |
|------|------|
| `FRIEND_ADD_REQ` (0x40) | `handle_friend_add_req()` |
| `FRIEND_ACCEPT` (0x42) | `handle_friend_accept()` |
| `FRIEND_REJECT` (0x43) | `handle_friend_reject()` |
| `FRIEND_LIST` (0x44) | `handle_friend_list()` |
| `FRIEND_PENDING` (0x46) | `handle_friend_pending()` |
| `ONLINE_USERS` (0x50) | `handle_online_users()` |

**好友相关消息的字段约定**：

| 消息类型 | receiver_id 含义 | extra 含义 |
|------|------|------|
| `FRIEND_ADD_REQ` | 要添加的目标用户 ID | — |
| `FRIEND_ACCEPT` | — | 要同意的请求 ID（从 `FRIEND_PENDING_RESP` 中获取） |
| `FRIEND_REJECT` | — | 要拒绝的请求 ID |
| `FRIEND_LIST` | — | — |
| `FRIEND_PENDING` | — | — |
| `ONLINE_USERS` | — | — |

---

## 七、protocol/ 协议编解码层

### `protocol/message.h`

**结构体 `Message`**（所有层通用）：

```cpp
struct Message {
    MsgType type         = MsgType::CHAT_PRIVATE;  // 消息类型
    int     sender_id    = 0;        // 发送者用户ID（0=未认证）
    std::string sender_name;         // 发送者昵称（服务端推送时填充）
    int     receiver_id  = 0;        // 私聊接收者ID（0=非私聊）
    int     group_id     = 0;        // 群聊目标群ID（0=非群聊）
    std::string content;             // 消息正文
    std::string extra;               // 扩展字段（登录:account:pw, 注册:pw:nick, 历史:JSON参数）
    int     request_id   = 0;        // 请求-响应对应ID（客户端生成，服务端原样返回）
};
```

---

### `protocol/binary_codec.h`

**常量**：

```cpp
constexpr int BINARY_HEADER_LEN = 4;   // 二进制帧头固定4字节
```

**类 `BinaryCodec`**（静态方法）：

```cpp
class BinaryCodec {
public:
    static std::string encode(const Message& msg);   // Message → 二进制帧（4字节头+包体）
    static Message    decode(const std::string& frame); // 二进制帧 → Message
};
```

**工具函数**：

```cpp
bool recv_all(int fd, char* buffer, int len);  // 循环 recv 直到读满 len 字节
bool send_all(int fd, const char* data, int len); // 循环 send 直到发完 len 字节
```

**二进制帧格式**：

```
[4B包头(body_len,网络序)]
[1B type] [1B name_len] [name_len×B sender_name]
[4B sender_id] [4B receiver_id] [4B group_id] [4B request_id]
[4B content_len] [content_len×B content]
[4B extra_len] [extra_len×B extra]
```

---

### `protocol/json_codec.h`

**类 `JsonCodec`**（静态方法）：

```cpp
class JsonCodec {
public:
    static std::string encode(const Message& msg);    // Message → JSON字符串
    static Message    decode(const std::string& json); // JSON字符串 → Message
};
```

**JSON 字段名映射**：

| JSON 字段 | Message 字段 | 说明 |
|------|------|------|
| `"type"` | `type` | 消息类型字符串，如 `"LOGIN_REQ"` |
| `"sid"` | `sender_id` | 发送者 ID |
| `"sname"` | `sender_name` | 发送者昵称 |
| `"rid"` | `receiver_id` / `request_id` | 接收者或请求 ID（依上下文） |
| `"gid"` | `group_id` | 群组 ID |
| `"content"` | `content` | 消息正文 |
| `"ext"` | `extra` | 扩展字段 |

---

### `protocol/ws_frame.h`

**枚举 `WsOpcode`**（`uint8_t`）：

| 值 | 说明 |
|------|------|
| `CONTINUATION = 0x0` | 分片帧的后续帧 |
| `TEXT = 0x1` | 文本帧（JSON） |
| `BINARY = 0x2` | 二进制帧 |
| `CLOSE = 0x8` | 关闭连接 |
| `PING = 0x9` | WebSocket 层心跳请求 |
| `PONG = 0xA` | WebSocket 层心跳响应 |

**结构体 `WsFrame`**：

```cpp
struct WsFrame {
    bool     fin       = true;       // 是否为最后一帧
    WsOpcode opcode    = WsOpcode::TEXT;
    bool     masked    = false;      // 是否掩码（客户端→服务端必须true）
    uint8_t  mask_key[4] = {0};     // 掩码密钥（4字节）
    std::string payload;             // 解码后的负载数据（已XOR解码）
};
```

**类 `WsFrameCodec`**（静态方法）：

```cpp
class WsFrameCodec {
public:
    // 解析帧：返回消耗的字节数；0=数据不完整需等更多数据
    static int parse_frame(const std::string& data, WsFrame& frame);

    // 构造帧（服务端→客户端，不掩码）
    static std::string make_frame(const std::string& payload,
                                   WsOpcode opcode = WsOpcode::TEXT);
};
```

---

## 八、transport/ 传输层

### `transport/isession.h`

**抽象接口 `ISession`**（所有连接类型的基类）：

```cpp
class ISession {
public:
    virtual ~ISession() = default;

    // ===== 属性 =====
    virtual int  fd()       const = 0;  // socket fd
    virtual int  user_id()  const = 0;  // 登录后绑定的用户ID（0=未认证）
    virtual void set_user_id(int id) = 0;

    // ===== IO =====
    virtual void on_readable()           = 0;  // fd可读时被事件循环调用
    virtual void send_message(const Message& msg) = 0;  // 发送回复
    virtual void close()                 = 0;  // 关闭连接

    // ===== 回调 =====
    void set_message_callback(
        std::function<void(std::shared_ptr<ISession>, Message)> cb);
    // 设置消息到达回调（transport→上层）

protected:
    std::function<void(std::shared_ptr<ISession>, Message)> on_message_;
    int user_id_ = 0;
};
```

---

### `transport/tcp_session.h`

**类 `TcpSession`**：

```cpp
class TcpSession : public ISession,
                   public std::enable_shared_from_this<TcpSession> {
public:
    explicit TcpSession(int client_fd);
    ~TcpSession();

    // ISession 接口实现
    int  fd() const override;
    int  user_id() const override;
    void set_user_id(int id) override;
    void on_readable() override;      // recv→recv_buffer→循环解析→BinaryCodec::decode→回调
    void send_message(const Message& msg) override;  // BinaryCodec::encode→send_all
    void close() override;
};
```

**内部成员**：
- `sock_fd_`（int）— socket fd
- `recv_buffer_`（std::string）— 接收缓冲区，处理 TCP 粘包

---

### `transport/tcp_acceptor.h`

**类 `TcpAcceptor`**：

```cpp
class TcpAcceptor {
public:
    explicit TcpAcceptor(int port);

    bool start();        // socket→bind→listen，失败返回 false
    int  listen_fd() const;  // 返回监听 fd（给 epoll 注册用）

    void on_accept();    // accept 新连接 → 创建 TcpSession → 存入 sessions_
                         // 注意：main.cpp 负责把新 session->fd() 注册到 epoll

    std::vector<std::shared_ptr<TcpSession>> sessions();  // 所有活跃连接
    std::shared_ptr<TcpSession> find_by_user(int user_id);  // 按 user_id 查找（私聊推送）
    void remove_session(int fd);  // 关闭并移除

    void set_message_callback(
        std::function<void(std::shared_ptr<ISession>, Message)> cb);
    // 所有新创建的 session 都会绑定这个回调
};
```

---

### `transport/ws_session.h`

**类 `WsSession`**：

```cpp
class WsSession : public ISession,
                  public std::enable_shared_from_this<WsSession> {
public:
    explicit WsSession(int client_fd);
    ~WsSession();

    // ISession 接口实现
    int  fd() const override;
    int  user_id() const override;
    void set_user_id(int id) override;
    void on_readable() override;
    // recv→recv_buffer→循环:WsFrameCodec::parse_frame→按opcode分发:
    //   TEXT→JsonCodec::decode→回调
    //   PING→自动回PONG
    //   CLOSE→close()

    void send_message(const Message& msg) override;
    // JsonCodec::encode→WsFrameCodec::make_frame→send

    void close() override;
};
```

---

### `transport/ws_acceptor.h`

**类 `WsAcceptor`**：

```cpp
class WsAcceptor {
public:
    explicit WsAcceptor(int port);

    bool start();         // socket→bind→listen
    int  listen_fd() const;

    void on_accept();     // accept → handshake → 创建 WsSession

    std::vector<std::shared_ptr<WsSession>> sessions();
    std::shared_ptr<WsSession> find_by_user(int user_id);
    void remove_session(int fd);

    void set_message_callback(
        std::function<void(std::shared_ptr<ISession>, Message)> cb);

private:
    bool handshake(int client_fd);
    // HTTP Upgrade WebSocket 握手：
    //   读HTTP请求→提取Sec-WebSocket-Key→SHA1(key+GUID)→Base64→回复101
    //   GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"（RFC 6455 魔数）
};
```

---

## 九、全局常量速查

| 常量 | 位置 | 值 | 说明 |
|------|------|------|------|
| `BINARY_HEADER_LEN` | `protocol/binary_codec.h` | `4` | 二进制帧头字节数 |
| `WS_GUID` | `transport/ws_acceptor.cpp` | `"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"` | WebSocket 握手魔数 |
| `tcp_port` | `common/config.h` | `8888` | TCP 默认端口 |
| `ws_port` | `common/config.h` | `8889` | WebSocket 默认端口 |
| `heartbeat_idle_sec` | `common/config.h` | `60` | 空闲多少秒发 PING |
| `heartbeat_dead_sec` | `common/config.h` | `90` | 多少秒无响应断开 |
| `epoll_timeout` | `main.cpp` | `1000` | epoll_wait 超时（毫秒） |
| `MAX_EVENTS` | `main.cpp` | `1024` | epoll_wait 单次最大事件数 |

---

## 十、消息类型速查表

### 按数值排序

| 数值 | 枚举名 | 谁发 | 携带字段 | 说明 |
|------|------|------|------|------|
| `0x02` | `SYSTEM_NOTIFY` | 服务端 | content=消息正文 | 系统通知 |
| `0x03` | `PING` | 服务端 | (空) | 心跳请求 |
| `0x04` | `PONG` | 客户端 | (空) | 心跳响应 |
| `0x10` | `LOGIN_REQ` | 客户端 | extra="account:password" | 登录 |
| `0x11` | `LOGIN_RESP` | 服务端 | extra="ok:account:nickname" 或 "fail:原因" | 登录结果 |
| `0x12` | `REGISTER_REQ` | 客户端 | extra="password:nickname" | 注册 |
| `0x13` | `REGISTER_RESP` | 服务端 | extra="ok:account" 或 "fail:原因" | 注册结果 |
| `0x20` | `CHAT_PRIVATE` | 双向 | receiver_id, content | 私聊 |
| `0x21` | `CHAT_GROUP` | 双向 | group_id, content | 群聊 |
| `0x22` | `HISTORY_REQ` | 客户端 | extra=JSON参数 | 拉取历史 |
| `0x23` | `HISTORY_RESP` | 服务端 | extra=JSON消息列表 | 历史结果 |
| `0x30` | `GROUP_CREATE` | 客户端 | extra=群名 | 创建群 |
| `0x31` | `GROUP_JOIN` | 客户端 | group_id | 加入群 |
| `0x32` | `GROUP_LEAVE` | 客户端 | group_id | 离开群 |
| `0x33` | `GROUP_LIST` | 客户端 | (空) | 请求群列表 |
| `0x34` | `GROUP_MEMBERS` | 客户端 | group_id | 请求成员列表 |
| `0x40` | `FRIEND_ADD_REQ` | 客户端 | receiver_id | 添加好友请求 |
| `0x41` | `FRIEND_ADD_RESP` | 服务端 | — | 添加好友结果，extra="ok"或"fail:..." |
| `0x42` | `FRIEND_ACCEPT` | 客户端 | — | 同意请求，extra=请求ID |
| `0x43` | `FRIEND_REJECT` | 客户端 | — | 拒绝请求，extra=请求ID |
| `0x44` | `FRIEND_LIST` | 客户端 | — | 请求好友列表 |
| `0x45` | `FRIEND_LIST_RESP` | 服务端 | — | extra=JSON好友列表 |
| `0x46` | `FRIEND_PENDING` | 客户端 | — | 请求待处理申请 |
| `0x47` | `FRIEND_PENDING_RESP` | 服务端 | — | extra=JSON请求列表 |
| `0x50` | `ONLINE_USERS` | 客户端 | — | 请求在线用户 |
| `0x51` | `ONLINE_USERS_RESP` | 服务端 | — | extra=JSON用户列表 |

### Message 字段使用矩阵

| 消息类型 | sender_id | sender_name | receiver_id | group_id | content | extra | request_id |
|------|------|------|------|------|------|------|------|
| LOGIN_REQ | - | - | - | - | - | ✓ | ✓ |
| LOGIN_RESP | - | - | - | - | - | ✓ | ✓ |
| REGISTER_REQ | - | - | - | - | - | ✓ | ✓ |
| REGISTER_RESP | - | - | - | - | - | ✓ | ✓ |
| CHAT_PRIVATE | ✓ | ✓(S→C) | ✓ | - | ✓ | - | ✓ |
| CHAT_GROUP | ✓ | ✓(S→C) | - | ✓ | ✓ | - | ✓ |
| SYSTEM_NOTIFY | - | - | - | - | ✓ | - | - |
| PING/PONG | - | - | - | - | - | - | - |
| HISTORY_REQ | - | - | - | - | - | ✓ | ✓ |
| HISTORY_RESP | - | - | - | - | - | ✓ | ✓ |
| GROUP_* | ✓ | - | - | ✓(部分) | - | ✓(部分) | ✓ |
