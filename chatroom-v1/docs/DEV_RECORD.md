# 开发过程记录

## 项目信息
- **项目名称**：Linux C++ 多人 TCP 聊天室
- **开始日期**：2026-06-04
- **开发环境**：WSL2 Ubuntu 24.04, g++, CMake 3.10+
- **C++ 标准**：C++11
- **学习目标**：Socket API → 多线程 → 协议设计 → epoll → 工程化

---

## 阶段 1：单线程 TCP 基础通信

### 2026-06-04 - Task 1.1 创建目录结构 + 公共头文件
- **状态**：✅ 完成
- **创建文件**：include/common.h, src/common.cpp, docs/DEV_RECORD.md
- **创建目录**：build/, include/, src/, docs/
- **知识点**：
  - `constexpr`：C++11 编译期常量，替代传统 #define 宏，类型安全
  - `do { ... } while(0)`：宏定义的安全包裹技巧，确保在任何控制流中都能正确使用
  - `errno`：Linux 系统全局错误码，`strerror()` 可将错误码转为可读字符串
  - `__FILE__` / `__LINE__`：预处理器宏，编译期自动展开为文件名和行号
  - `NDEBUG`：标准发布宏，Release 构建时自动定义，可用于条件编译
  - 日志分级：INFO（正常流程）/ ERROR（错误+errno）/ DEBUG（调试细节）
- **测试**：无需测试（仅头文件和宏定义）

### 2026-06-04 - Task 1.2-1.4 TCP 服务端/客户端实现 + CMake
- **状态**：✅ 完成
- **创建文件**：include/tcp_server.h, src/tcp_server.cpp, include/tcp_client.h, src/tcp_client.cpp, src/server_main.cpp, src/client_main.cpp, CMakeLists.txt
- **编译**：cmake + make 通过，0 警告
- **知识点**：
  - socket()/bind()/listen()/accept()：TCP 服务端标准四步启动
  - SO_REUSEADDR：允许端口复用，避免 TIME_WAIT 等待
  - sockaddr_in：IPv4 地址结构体（sin_family, sin_port, sin_addr）
  - htons()：主机字节序→网络字节序（大端）转换
  - recv() 返回值：>0 数据, =0 对方关闭, <0 错误
  - connect()：客户端发起三次握手
  - inet_pton()：IP 字符串→二进制（替代过时的 inet_addr）
- **测试项目**：
  1. ✅ 服务端启动监听 8888 端口
  2. ✅ 客户端连接成功（TCP 三次握手）
  3. ✅ 客户端发送中文消息"你好，聊天室！"，服务端回显正确
  4. ✅ quit 命令正常退出

---

## 阶段 2：多线程群聊版本

### 2026-06-04 - Task 2.1-2.3 多线程群聊实现 + 测试
- **状态**：✅ 完成
- **创建文件**：include/chat_server.h, src/chat_server.cpp, include/chat_client.h, src/chat_client.cpp
- **修改文件**：src/server_main.cpp, src/client_main.cpp, CMakeLists.txt (v1.0 → v2.0)
- **编译**：cmake + make 通过，0 警告
- **知识点**：
  - `std::thread`：C++11 线程类，构造即启动，join() 等待结束，detach() 分离独立运行
  - `std::mutex` + `std::lock_guard`：RAII 互斥锁，构造加锁析构解锁，防止忘记解锁
  - 锁粒度控制：不在持锁期间做 send/recv（阻塞操作），先复制 fd 列表解锁后再发送
  - 收发线程分离：主线程处理用户输入+发送，子线程持续 recv 接收，两者互不阻塞
  - `std::atomic<bool>`：原子布尔变量，多线程读写无需 mutex，适合标志位
  - `shutdown(fd, SHUT_RDWR)`：优雅关闭，先中断阻塞的 recv，再 join 线程，最后 close
  - `std::remove_if` + lambda：C++11 erase-remove 惯用法，O(n) 条件删除 vector 元素
  - `SIGINT/SIGTERM` + `signal()`：捕获 Ctrl+C 实现优雅退出
- **测试项目**：
  1. ✅ 两个客户端同时连接（fd=4, fd=5）
  2. ✅ Client1 消息 → Client2 收到，Client2 消息 → Client1 收到
  3. ✅ 系统消息：`[系统] 127.0.0.1 加入了聊天室`
  4. ✅ 在线人数正确跟踪：1→2→1→0
  5. ✅ /quit 正常退出，服务端清理资源
  6. ✅ 异常断开（Ctrl+C）服务端正确处理
- **当前文件清单**：
  ```
  include/  → common.h, tcp_server.h, tcp_client.h, chat_server.h, chat_client.h
  src/      → common.cpp, tcp_server.cpp, tcp_client.cpp, chat_server.cpp, chat_client.cpp, server_main.cpp, client_main.cpp
  build/    → chat_server, chat_client (ELF 64-bit)
  docs/     → PROJECT_SPEC.md, DEV_RECORD.md
  ```

---

## 阶段 3：TCP 粘包 + 自定义协议

### 2026-06-05 - Task 3.1-3.4 协议实现 + 终端原始模式 + 测试
- **状态**：✅ 完成
- **创建文件**：include/protocol.h, src/protocol.cpp
- **修改文件**：src/chat_server.cpp, src/chat_client.cpp, include/chat_client.h, src/client_main.cpp, CMakeLists.txt (v2.0 → v3.0)
- **编译**：cmake + make 通过，0 警告
- **知识点**：
  - TCP 粘包/拆包的本质：TCP 是字节流，没有消息边界；Nagle 算法合并小包；接收缓冲区堆积
  - 长度前缀定界法：4字节包头存包体长度，接收端先读头再按长度读体
  - htonl/ntohl：主机字节序与网络字节序（大端）互转；x86 是小端，网络用大端
  - recv_all：循环 recv 累加读取，直到读满指定字节数（解决拆包）
  - send_all：循环 send 累加发送，直到全部发完（解决部分发送）
  - EINTR 处理：系统调用被信号中断时应该重试，不是真正的错误
  - termios 终端原始模式：
    - ICANON off：关闭行缓冲，每次按键立即可读
    - ECHO off：关闭自动回显，程序自己控制显示
    - VMIN/VCONT：控制 read() 阻塞行为
    - tcgetattr/tcsetattr：保存/恢复终端配置（退出时必须恢复）
  - 输入缓冲管理：程序自己维护 input_buffer，收到消息时清行→打印消息→重绘输入
  - 退格处理：pop_back + `\b \b`（退格+空格覆盖+再退格）
  - \r + 空格清行：解决短消息覆盖不完整的问题（80空格覆盖整行）
- **协议帧格式**：
  ```
  [4字节长度(网络序)] [1字节类型] [1字节昵称长度] [变长昵称] [变长内容]
  类型：0x01=普通消息 0x02=系统消息 0x03=PING 0x04=PONG
  ```
- **测试项目**：
  1. ✅ Alice → "今天天气不错" → Bob 收到 `[Alice]: 今天天气不错`（昵称正确）
  2. ✅ Bob → "确实不错" → Alice 收到 `[Bob]: 确实不错`（双向通信正常）
  3. ✅ 系统消息：`[系统] 127.0.0.1 加入了聊天室`（加入通知）
  4. ✅ 离开通知：`[系统] Alice 离开了聊天室`（离开通知）
  5. ✅ /quit 命令正确退出（本地处理，不发到服务端）
  6. ✅ 消息无粘包/粘连/乱码（协议帧精确定界）
  7. ✅ 退格编辑正常（屏幕字符正确擦除）
  8. ✅ 收到消息时自动清行重绘（80空格覆盖，无残留）
- **终端原始模式说明**：在真实终端中启用原始模式（逐字节读取+退格编辑+消息重绘）。管道输入时 tcgetattr 失败（ENOTTY），自动降级为行缓冲模式，兼容自动化测试。
- **当前文件清单**：
  ```
  include/  → common.h, tcp_server.h, tcp_client.h, chat_server.h, chat_client.h, protocol.h
  src/      → common.cpp, tcp_server.cpp, tcp_client.cpp, chat_server.cpp, chat_client.cpp, protocol.cpp, server_main.cpp, client_main.cpp
  build/    → chat_server, chat_client (ELF 64-bit)
  docs/     → PROJECT_SPEC.md, DEV_RECORD.md
  ```

---

## 阶段 4：epoll 高并发 + 心跳检测

### 2026-06-08 - Task 4.1-4.3 epoll 事件驱动 + 心跳实现
- **状态**：✅ 完成
- **重写文件**：include/chat_server.h, src/chat_server.cpp
- **修改文件**：src/chat_client.cpp (PING/PONG响应), src/server_main.cpp (版本号), CMakeLists.txt (v3.0→v4.0)
- **编译**：cmake + make 通过，0 警告
- **知识点**：
  - epoll 三部曲：`epoll_create1(0)` — `epoll_ctl(ADD/MOD/DEL)` — `epoll_wait(events, timeout)`
  - 水平触发(LT, 默认)：只要缓冲区有数据就持续通知，不会漏事件
  - 边缘触发(ET, EPOLLET)：只在状态变化时通知一次，需循环读到 EAGAIN，效率更高但易出错
  - `EPOLLRDHUP`：对端关闭写端（半关闭），可优雅检测客户端 close()
  - 事件分发：通过 `epoll_event.data.fd` 识别是哪个连接触发的事件
  - 单线程事件循环替代多线程模型
    - 优势：无线程切换开销、无锁（mutex 彻底消失）、内存占用恒定
    - 劣势：一个客户端的慢处理会阻塞所有客户端（本项目通过 recv_buffer 快速处理解决）
  - `unordered_map<int, ClientInfo*>`：fd→客户端 O(1) 快速查找
  - recv_buffer 累积接收：一次 recv 可能收到多个帧的数据，缓冲区中循环解析
  - 应用层心跳机制：
    - 服务端定时器：利用 epoll_wait 的 1000ms 超时执行心跳检查
    - 三级阈值：60秒无消息发 PING → 90秒无响应断开连接
    - 客户端收到 PING 自动回复 PONG
    - 任何消息（包括 PONG）都更新 last_active
  - `epoll_ctl(DEL)` 必须在 `close()` 之前调用
- **架构对比**：
  | | 阶段3 | 阶段4 |
  |------|------|------|
  | 线程模型 | accept线程 + N个客户端线程 | 单线程事件循环 |
  | 同步机制 | std::mutex | 无需锁 |
  | IO模型 | 阻塞 recv/send | epoll 事件驱动 |
  | 断开检测 | recv返回0或-1 | EPOLLRDHUP + EPOLLERR |
  | 心跳 | 无 | PING/PONG 60s/90s |
  | 粘包处理 | 两次recv_all | recv_buffer累积+循环解析 |
  | 内存 | 每连接一个线程栈(~8MB) | 每连接一个recv_buffer |
- **测试项目**：
  1. ✅ 多客户端同时连接，消息正常收发
  2. ✅ 昵称正确显示：`[Alice]: Hello everyone`, `[Bob]: Hi Alice`
  3. ✅ 系统消息：加入/离开通知正常
  4. ✅ 客户端异常断开被 EPOLLRDHUP 立即检测（flags=0x2001）
  5. ✅ /quit 正常退出，离开通知正确
  6. ⏳ 心跳测试（需60秒+等待，手动验证）

---

## 阶段 5：工程化优化

### 2026-06-10 - Task 5.1-5.3 工程化收尾
- **状态**：✅ 完成
- **操作**：
  - 移动 `legacy/`：tcp_server.h/cpp, tcp_client.h/cpp → `legacy/include/` + `legacy/src/`
  - 创建 `legacy/README.md`：说明历史文件用途
  - 创建 `README.md`：项目使用说明（编译、运行、协议、目录结构、学习路线）
  - 完善 `CMakeLists.txt`：添加 `find_package(Threads)` + `target_link_libraries(Threads::Threads)`
  - Debug + Release 双模式编译验证，0 警告
  - 更新 `DEV_RECORD.md`
- **编译结果**：
  - Debug: `chat_server` (74KB) + `chat_client` (121KB)，含调试符号
  - Release: `chat_server` (51KB) + `chat_client` (46KB)，O2 优化
  - 两模式均 0 警告

---

## 项目完成总结

| 阶段 | 主题 | 核心知识点 | 状态 |
|------|------|-----------|------|
| 1 | 单线程 TCP 通信 | socket/bind/listen/accept/connect/send/recv | ✅ |
| 2 | 多线程群聊 | std::thread, mutex, lock_guard, atomic | ✅ |
| 3 | 粘包 + 协议 + 终端 | 长度前缀, htonl/ntohl, recv_all/send_all, termios 原始模式, UTF-8 退格 | ✅ |
| 4 | epoll + 心跳 | epoll_create/ctl/wait, EPOLLRDHUP, PING/PONG, 事件驱动 | ✅ |
| 5 | 工程化 | CMake Debug/Release, README, 目录整理, Threads 链接 | ✅ |

### 最终目录结构

```
chatroom/
├── build/                # 编译输出
├── docs/                 # 文档
│   ├── PROJECT_SPEC.md   # 开发规范
│   └── DEV_RECORD.md     # 完整开发过程记录
├── include/              # 当前头文件
│   ├── common.h          # 公共定义
│   ├── chat_server.h     # epoll 服务端
│   ├── chat_client.h     # 协议客户端
│   └── protocol.h        # 协议编解码
├── src/                  # 当前源文件
│   ├── common.cpp
│   ├── chat_server.cpp
│   ├── chat_client.cpp
│   ├── protocol.cpp
│   ├── server_main.cpp
│   └── client_main.cpp
├── legacy/               # 历史版本（学习参考）
│   ├── README.md
│   ├── include/          # 阶段1：tcp_server.h, tcp_client.h
│   └── src/              # 阶段1：tcp_server.cpp, tcp_client.cpp
├── CMakeLists.txt
└── README.md
```
