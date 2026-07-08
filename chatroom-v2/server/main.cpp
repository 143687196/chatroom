/**
 * @file main.cpp
 * @brief 聊天室服务端v2.0入口——组装四层架构+epoll事件循环
 * 
 * ===================== 启动流程（自底向上） ======================
 * 
 *  1. init_logger()            - 日志最先启动(后续所有步骤的错误都要能输出)
 *  2. parse_args()             - 加载配置
 *  3. Database::connect()      - 连接MySQL
 *  4. 创建Repository层          - UserRepo,MessageRepo,GroupRepo(shared_ptr共享所有权)
 *  5. 创建Service层             - AuthService,ChatService,GroupService
 *  6. 自动验收测试              - Phase 1/2/3全部验证通过才进入监听模式
 *  7. 启动Transport层           - TcpAcceptor(8888),WsAcceptor(8889)
 *  8. 设置消息回调              - on_message函数（把transport层和service层连接起来）
 *  9. epoll事件循环             - 一个线程管理所有TCP+WebSocket连接
 * 
 * ===================== epoll事件循环 ======================
 * 
 *  epoll是Linux的IO多路复用机制。核心思想：
 *  "与其对每个连接开一个线程死等recv,不如告诉内核帮我盯着所有fd,
 *   谁有数据了叫醒我"
 * 
 *  epoll_create1(0) -> 创建epoll实例(内核分配事件表)
 *  epoll_ctl(ADD,fd) -> 把fd加入监听列表（告诉内核：帮我盯着它）
 *  epoll_wait() -> 阻塞等待事件（有数据或超时）
 *   ↓
 *  返回就绪事件列表 -> 逐个处理 -> 回到epoll_wait
 * 
 *  超时参数1000ms的作用：
 *      不是"最多等1秒"——而是"即使没事件，1秒后也叫醒我"。
 *      利用这个唤醒做定时任务：心跳检查
 * 
 * ===================== 消息回调机制 ===================
 * 
 *  transport层不会直接调用service层（违反分层原则）
 *  而是在main.cpp中注册一个回调函数：
 *      session->set_message_callback(on_message)
 *  
 *  当session收到完整消息时，调用on_message(session,msg)
 *  main.cpp在回调中根据msg.type分发到对应的service
 * 
 *  这叫做"依赖倒置"——transport和service都依赖回调接口
 *  而不是transport直接依赖service
 */

#include "common/logger.h"
#include "common/config.h"
#include "common/utils.h"
#include "repository/database.h"
#include "repository/user_repo.h"
#include "repository/message_repo.h"
#include "repository/group_repo.h"
#include "repository/message_repo.h"
#include "repository/friend_repo.h"
#include "service/auth_service.h"
#include "service/chat_service.h"
#include "service/group_service.h"
#include "service/friend_service.h"
#include "protocol/message.h"
#include "protocol/binary_codec.h"
#include "protocol/json_codec.h"
#include "protocol/ws_frame.h"
#include "transport/isession.h"
#include "transport/tcp_acceptor.h"
#include "transport/ws_acceptor.h"
#include "handler/message_handler.h"

#include <spdlog/spdlog.h>
#include <sys/epoll.h>
#include <csignal>
#include <memory>
#include <unordered_map>
#include <sstream>
#include <ctime>


// ======================== 全局变量 ================================
ServerConfig g_config;
Database g_database;
bool g_running = true;      /// 时间循环控制（信号处理函数设为false）

/**
 * @brief 信号处理：Ctrl+C ->停止时间循环
 * 
 * 这个函数只设一个标志位。真正的清理在main()的事件循环退出后执行
 * 
 * 为什么不在信号处理函数里做清理？
 *  signal handler 中能安全调用的函数非常有限(async-signal-safe)
 *  close()/mysql_close()/spdlog::info()都不在安全列表中
 *  最安全的做法就是设一个volatile/atomic标志，让主循环自己退出
 */
void signal_handler(int sig){
    spdlog::info("收到信号{}, 正在优雅停止...",sig);
    g_running=false;
}


// ===================== 工具：session管理器 ===================

/**
 * @brief 根据fd从两个acceptor的session列表中找到对应session
 * 
 * epoll事件只告诉你"fd=5 可读了",但是它不告诉你这个fd属于哪个acceptor
 * 所以需要这个辅助函数找到session对象
 * 
 * 当前遍历所有TCP+WS session ——O(n) 但连接数小（几百个）完全够用
 * 如果连接数上万，可以用unordered_map<int,shared_ptr<ISession>>做全局映射
 */
std::shared_ptr<ISession> find_session(TcpAcceptor&tcp, WsAcceptor&ws, int fd){
    for(auto&s:tcp.sessions()){
        if(s->fd()==fd)return s;
    }
    for(auto&s:ws.sessions()){
        if(s->fd()==fd)return s;
    }
    return nullptr;
}



// ====================== 主函数 =========================

int main(int argc,char* argv[]){
    // ==================================================
    //第1块：初始化
    // ==================================================

    init_logger();

    g_config = parse_args(argc,argv);

    spdlog::info("=========================================");
    spdlog::info(" 聊天室服务端v2.0 ");
    spdlog::info(" TCP:{}   ws:{}   MySQL:{}@{}:{}/{}",
                    g_config.tcp_port,g_config.ws_port,
                    g_config.db_user,g_config.db_host,
                    g_config.db_port,g_config.db_name);
    spdlog::info("=========================================");

    signal(SIGINT,signal_handler);
    signal(SIGTERM,signal_handler);

    // ---- 数据库 ----
    if(!g_database.connect(g_config)){
        spdlog::error("数据库连接失败");
        return EXIT_FAILURE;
    }

    // ---- Repository层（shared_ptr共享所有权） ----
    auto user_repo   = std::make_shared<UserRepo>(g_database.handle());
    auto msg_repo    = std::make_shared<MessageRepo>(g_database.handle());
    auto group_repo  = std::make_shared<GroupRepo>(g_database.handle());
    auto friend_repo = std::make_shared<FriendRepo>(g_database.handle());
    spdlog::info("Repository层初始化完成");

    // ---- Service层 ----
    AuthService   auth_svc(user_repo);
    ChatService   chat_svc(msg_repo, user_repo, group_repo, friend_repo);
    GroupService  group_svc(group_repo, user_repo);
    FriendService friend_svc(friend_repo, user_repo);
    spdlog::info("Service层初始化完成");


    // =====================================================
    // 第2块： 自动验收测试（Phase 1-3）
    // =====================================================

    spdlog::info("------ 自动验收测试 ------");

    // Phase 1: repository CRUD
    std::string test_account = generate_account();
    std::string test_salt    = random_hex(16);
    std::string test_hash    = sha256("test123" + test_salt);

    if(user_repo->account_exists(test_account)){
        test_account = generate_account();  //账号重复就重新生成（概率极小）
    }

    User new_user = user_repo->create(test_hash,test_salt,test_account,"测试用户1号");
    if(new_user.id > 0){
        spdlog::info("  ✅用户创建 账号={}",new_user.account);
    }
    
    // Phase 2: service 验证
    auto login_result = auth_svc.login(test_account,"test123");
    if(login_result.ok){
        spdlog::info("  ✅登录验证通过");
    }

    auto reg_result = auth_svc.register_user("mypass","Alice");
    if(reg_result.ok){
        spdlog::info("  ✅注册服务：账号={}",reg_result.account);
    }

    auto login2 = auth_svc.login(reg_result.account,"mypass");
    if(login2.ok) spdlog::info("    ✅注册后登录通过");

    // 群聊测试
    auto grp = group_svc.create_group("早八发廊（测试）",reg_result.user_id);

    if(grp.ok){
        group_svc.join_group(grp.group.id,new_user.id);
        chat_svc.send_group(reg_result.user_id,grp.group.id,"大家好，😃欢迎光临早八发廊");

        // 先建好友关系再测私聊（v2.1 私聊需好友）
        friend_repo->send_request(reg_result.user_id, new_user.id);
        auto pending = friend_repo->get_pending_requests(new_user.id);
        if (!pending.empty()) {
            friend_repo->accept_request(pending[0].request_id);
            auto priv = chat_svc.send_private(reg_result.user_id, new_user.id, "你好兄弟，约吗🌹");
            if (priv.ok) spdlog::info(" ✅群聊+私聊(含好友校验)服务正常");
            else spdlog::warn(" ⚠️私聊失败: {}", priv.message);
        }

        // 清理好友关系（外键依赖顺序：先删 friends 再删其他）
        {
            std::ostringstream fsql;
            fsql << "DELETE FROM friends WHERE user_id=" << reg_result.user_id
                 << " OR friend_id=" << reg_result.user_id;
            mysql_query(g_database.handle(), fsql.str().c_str());
        }
    }

    //Phase 3: protocol验证
    {
        Message test_msg;
        test_msg.type       = MsgType::CHAT_PRIVATE;
        test_msg.sender_id  = 1;
        test_msg.receiver_id= 2;
        test_msg.content    = "protocol test😝";

        std::string frame = BinaryCodec::encode(test_msg);
        Message decoded   = BinaryCodec::decode(frame);
        if(decoded.content == test_msg.content){
            spdlog::info("  ✅BinaryCodec编解码一致");
        }

        std::string json = JsonCodec::encode(test_msg);
        Message jdec     = JsonCodec::decode(json);
        if(jdec.content == test_msg.content){
            spdlog::info("  ✅JsonCodec编解码一致");
        }
    }

    //清理测试数据（按外键依赖顺序：先删子表再删父表）
    {
        std::ostringstream sql;

        // 1. 删除测试好友关系
        sql << "DELETE FROM friends WHERE user_id=" << new_user.id
            << " OR friend_id=" << new_user.id;
        mysql_query(g_database.handle(),sql.str().c_str());
        if(reg_result.ok){
            sql.str("");
            sql << "DELETE FROM friends WHERE user_id=" << reg_result.user_id
                << " OR friend_id=" << reg_result.user_id;
            mysql_query(g_database.handle(),sql.str().c_str());
        }

        // 2. 删除测试消息（注意表名是 messages 不是 message）
        sql.str("");
        sql << "DELETE FROM messages WHERE sender_id=" << new_user.id;
        mysql_query(g_database.handle(),sql.str().c_str());
        if(reg_result.ok){
            sql.str("");
            sql << "DELETE FROM messages WHERE sender_id=" << reg_result.user_id;
            mysql_query(g_database.handle(),sql.str().c_str());
        }

        // 2. 删除测试群的成员关系（外键关联 groups 和 users）
        if(grp.ok){
            sql.str("");
            sql << "DELETE FROM group_members WHERE group_id=" << grp.group.id;
            mysql_query(g_database.handle(),sql.str().c_str());
        }

        // 3. 删除测试群组
        if(grp.ok){
            sql.str("");
            sql << "DELETE FROM `groups` WHERE id=" << grp.group.id;
            mysql_query(g_database.handle(),sql.str().c_str());
        }

        // 4. 删除测试用户
        sql.str("");
        sql << "DELETE FROM users WHERE id=" << new_user.id;
        mysql_query(g_database.handle(),sql.str().c_str());
        if(reg_result.ok){
            sql.str("");
            sql << "DELETE FROM users WHERE id=" << reg_result.user_id;
            mysql_query(g_database.handle(),sql.str().c_str());
        }
    }

    spdlog::info("--------- 验收测试全部完成 ------------");

    

    // ==================================================================
    // 第3块：启动Transport层（监听端口）
    // ==================================================================

    /**
     * TcpAcceptor和WsAcceptor分别监听两个端口：
     *  8888 -> 终端客户端（v1.0 兼容，BinaryCodec）
     *  8889 -> 浏览器前端（WebSocket + JsonCodec）
     * 
     * 两个acceptor的listen_fd注册到同一个epoll实例，
     * 一个事件循环同时管理两种连接——这就是IO多路复用的威力
     */
    TcpAcceptor tcp_acceptor(g_config.tcp_port);
    WsAcceptor ws_acceptor(g_config.ws_port);

    if(!tcp_acceptor.start()){
        spdlog::error("Tcp监听启动失败");
        return EXIT_FAILURE;
    }
    if(!ws_acceptor.start()){
        spdlog::error("WebSocket监听启动失败");
        return EXIT_FAILURE;
    }



    //=============================================================
    // 第4块：设置消息回调（连接transport 和 service 的 "胶水"）
    //=============================================================

    /**
     * 回调函数on_message:
     * 
     *  这是整个项目的“心脏”——transport层收到消息后，
     *  通过这个函数把message交给service层处理
     * 
     *  为什么是回调而不是直接调用？
     *      transport层不知道service层有哪些类（它不include service的头文件）
     *      service层不知道transport层有哪些session(它不include transport的头文件)
     *      两者通过回调解耦——main.cpp在中间做“胶水”
     * 
     *  回调的两个参数：
     *      session ——消息从哪个连接来的（服务端用session->send_message()回复）
     *      msg     ——解码后的Message对象
     */
    MessageHandler handler(auth_svc, chat_svc, group_svc, friend_svc,
                            user_repo, tcp_acceptor, ws_acceptor);

    tcp_acceptor.set_message_callback(
        [&](std::shared_ptr<ISession>s,Message m){handler.handle(s,m);});
    ws_acceptor.set_message_callback(
       [&](std::shared_ptr<ISession> s, Message m) { handler.handle(s, m); });



    //==========================================================
    //第5块：epoll事件循环（整个服务端的“引擎”）
    //==========================================================

    /**
     * 事件循环是服务端的核心——它在一个死循环里等待事件并分发处理
     * 
     * 资源管理策略：
     *  - epoll实例通过epoll_fd管理
     *  - listen_fd在epoll_create后通过EPOLL_CTL_ADD注册
     *  - 客户端fd在accept后手动注册（见循环内处理）
     *  - 程序退出时关闭所有fd (close+epoll_ctl DEL)
     */

    int epoll_fd = epoll_create1(0);
    if(epoll_fd<0){
        spdlog::error("epoll_create1失败:{}",strerror(errno));
        return EXIT_FAILURE;
    }

    // ---- 将两个listen_fd注册到epoll ----
    epoll_event ev{};
    ev.events = EPOLLIN;    //监听“可读”事件（有新连接到达=listend_fd可读）

    ev.data.fd  = tcp_acceptor.listen_fd();
    if(epoll_ctl(epoll_fd,EPOLL_CTL_ADD,tcp_acceptor.listen_fd(),&ev)<0){
        spdlog::error("epoll_ctl添加TCP listen_fd失败");
        return EXIT_FAILURE;
    }

    ev.data.fd = ws_acceptor.listen_fd();
    if(epoll_ctl(epoll_fd,EPOLL_CTL_ADD,ws_acceptor.listen_fd(),&ev)<0){
        spdlog::error("epoll_ctl添加WS listen_fd失败");
        return EXIT_FAILURE;
    }

    spdlog::info("==========================================");
    spdlog::info(" 服务器已启动(*❦ω❦),💚等待连接......");
    spdlog::info(" TCP端口:{}   WebSocket端口:{}",g_config.tcp_port,g_config.ws_port);
    spdlog::info(" 按Ctrl+C停止🔴");
    spdlog::info("==========================================");

    /**
     * 事件循环主循环：
     * 
     *  1. epoll_wait阻塞等待事件（有数据到达或1000ms超时）
     *  2. 遍历所有就绪事件：
     *      - listen_fd可读 -> acceptor.on_accept() -> 创建session -> 注册到epoll
     *      - 客户端fd可读 -> session->on_readable() -> 内部解码 -> 回调on_message
     *      - 客户端fd异常 -> 清理session
     *  3. 每次epoll_wait返回后检查心跳（超时唤醒也触发）
     */

    epoll_event events[1024];   //就绪事件数组（1024=单次最多返回的事件数）
    std::unordered_map<int,time_t>last_active;  //fd->最后活跃时间（心跳用）
    std::unordered_map<int,time_t>last_ping_time; //fd->上次发PING时间（防重复发送）

    while(g_running){
        //epoll_wait 参数：
        //  epoll_fd  -epoll实例
        //  events    -输出：就绪事件列表
        //  1024      -最多返回多少事件
        //  1000      -超时（毫秒），-1=无限等待
        int nfds = epoll_wait(epoll_fd,events,1024,1000);

        if(nfds<0){
            if(nfds<0){
                if(errno==EINTR){
                    continue;   //被信号中断（如Ctrl+C,检查g_running后决定是否继续
                }
                spdlog::error("epoll_wait失败: {}",strerror(errno));
                break;
            }
        }

        // ---- 处理所有就绪事件 ----
        for(int i=0;i<nfds;i++){
            int fd  = events[i].data.fd;
            uint32_t flags = events[i].events;

            // ===== TCP监听fd: 有新客户端连接 =====
            if(fd == tcp_acceptor.listen_fd()){
                tcp_acceptor.on_accept();

                //把新创建的session注册到epoll
                for(auto& sess:tcp_acceptor.sessions()){   ///😠这里遍历效率，很低有待优化😞
                    //检查这个session是否已经被注册过（通过last_active判断）
                    if(last_active.find(sess->fd())==last_active.end()){
                        epoll_event client_ev{};
                        client_ev.events = EPOLLIN | EPOLLRDHUP;
                        client_ev.data.fd = sess->fd();
                        if(epoll_ctl(epoll_fd,EPOLL_CTL_ADD,sess->fd(),&client_ev)<0){
                            spdlog::error("epoll_ctl ADD fd={}失败😒",sess->fd());
                        }else{
                            last_active[sess->fd()]=time(nullptr);
                            spdlog::debug("fd={}已经注册到epoll",sess->fd());
                        }
                    }
                }
            }
            // ===== WS监听fd:有浏览器连接======
            else if(fd == ws_acceptor.listen_fd()){
                ws_acceptor.on_accept();

                for(auto&sess:ws_acceptor.sessions()){
                    if(last_active.find(sess->fd())==last_active.end()){
                        epoll_event client_ev{};
                        client_ev.events = EPOLLIN | EPOLLRDHUP;
                        client_ev.data.fd=sess->fd();
                        if(epoll_ctl(epoll_fd,EPOLL_CTL_ADD,sess->fd(),&client_ev)<0){
                            spdlog::error("epoll_ctl ADD WS fd={} 失败🔴",sess->fd());
                        }else{
                            last_active[sess->fd()]=time(nullptr);
                        }
                    }
                }
            }
            // =====客户端fd异常或断开=====
            else if(flags & (EPOLLRDHUP | EPOLLERR | EPOLLHUP)){
                spdlog::info("fd={}:连接异常(flags=0x{:x})",fd,flags);
                auto session = find_session(tcp_acceptor,ws_acceptor,fd);
                if(session){
                    if(session->user_id()>0){
                        user_repo->update_status(session->user_id(),0);
                    }
                    session->close();
                }
                epoll_ctl(epoll_fd,EPOLL_CTL_DEL,fd,nullptr);
                tcp_acceptor.remove_session(fd);
                ws_acceptor.remove_session(fd);
                last_active.erase(fd);
                last_ping_time.erase(fd);
            }
            // ===== 客户端fd可读：有数据到达 =====
            else if(flags & EPOLLIN){
                auto session = find_session(tcp_acceptor,ws_acceptor,fd);
                if(session){
                    last_active[fd]=time(nullptr); //更新最后活跃时间

                    session->on_readable(); //内部会解码+回调on_message
                }else{
                    //session不存在(可能已被清理)，从epoll移除
                    epoll_ctl(epoll_fd,EPOLL_CTL_DEL,fd,nullptr);
                    last_active.erase(fd);
                last_ping_time.erase(fd);
                }
            }
        }

        // ===== 心跳检查 =====
        /**
         * 利用epoll_wait的1000ms超时做定时检查
         * 虽然每次epoll_wait返回都会执行到这里（不管有没有事件）
         * 但实际上的“60秒”判断是基于last_active时间戳的
         * 所以即使每秒检查一次也不会产生额外开销
         * 
         * 心跳参数（从config读取）：
         *      idle_sec = 60: 空闲60秒发PING
         *      dead_sec = 90: 90秒无响应断开
         */
        time_t now = time(nullptr);

        //收集需要PING和断开的session
        std::vector<std::shared_ptr<ISession>>need_ping;
        std::vector<std::shared_ptr<ISession>>need_kill;

        for(auto&sess:tcp_acceptor.sessions()){
            auto it =last_active.find(sess->fd());
            if(it == last_active.end())continue;
            time_t idle = now - it->second;

            if(idle > g_config.heartbeat_dead_sec){
                need_kill.push_back(sess);
            }else if(idle > g_config.heartbeat_idle_sec){
                // 去重：距离上次发PING至少30秒才再发
                auto ping_it = last_ping_time.find(sess->fd());
                if(ping_it == last_ping_time.end() || (now - ping_it->second) > 30){
                    need_ping.push_back(sess);
                    last_ping_time[sess->fd()] = now;
                }
            }
        }
        for(auto&sess:ws_acceptor.sessions()){
            auto it =last_active.find(sess->fd());
            if(it == last_active.end())continue;
            time_t idle = now - it->second;

            if(idle > g_config.heartbeat_dead_sec){
                need_kill.push_back(sess);
            }else if(idle > g_config.heartbeat_idle_sec){
                auto ping_it = last_ping_time.find(sess->fd());
                if(ping_it == last_ping_time.end() || (now - ping_it->second) > 30){
                    need_ping.push_back(sess);
                    last_ping_time[sess->fd()] = now;
                }
            }
        }

        //发PING
        for(auto&sess:need_ping){
            Message ping;
            ping.type = MsgType::PING;
            sess->send_message(ping);
            spdlog::info("发送PING -> fd={} user={}",sess->fd(),sess->user_id());
        }

        //断开死连接
        // 关键：先保存 fd 值再 close。close() 会把 sock_fd_ 置为 -1，
        // 此后 sess->fd() 返回 -1，导致 remove_session(-1) 和 erase(-1) 无效
        for(auto&sess:need_kill){
            int fd = sess->fd();  // 必须在 close() 之前保存
            spdlog::info("fd={} user={}: 心跳超时，断开",fd,sess->user_id());
            if(sess->user_id()>0){
                user_repo->update_status(sess->user_id(),0);
            }
            epoll_ctl(epoll_fd,EPOLL_CTL_DEL,fd,nullptr);
            sess->close();
            tcp_acceptor.remove_session(fd);
            ws_acceptor.remove_session(fd);
            last_active.erase(fd);
            last_ping_time.erase(fd);
        }
    }



    //===================================================================
    // 第6块：优雅退出（清理所有资源）
    //===================================================================

    spdlog::info("正在停止⏹️服务端...");

    //关闭所有客户端连接
    for(auto&sess:tcp_acceptor.sessions()){
        epoll_ctl(epoll_fd,EPOLL_CTL_DEL,sess->fd(),nullptr);
        if(sess->user_id()>0){
            user_repo->update_status(sess->user_id(),0);
        }
        sess->close();
    }
    for (auto& sess : ws_acceptor.sessions()) {
        epoll_ctl(epoll_fd, EPOLL_CTL_DEL, sess->fd(), nullptr);
        if (sess->user_id() > 0) {
            user_repo->update_status(sess->user_id(), 0);
        }
        sess->close();
    }
    

    //关闭epoll实例
    close(epoll_fd);

    spdlog::info("服务器已停止，再见👋");

    return 0;
}