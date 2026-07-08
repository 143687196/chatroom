/**
 * @file config.h
 * @brief 服务端配置管理——所有可调参数集中存放处
 *
 * 配置来源优先级：命令行参数 > 配置文件 > 硬编码默认值
 *
 * 当前阶段（Phase 0-4）使用硬编码默认值 + 命令行覆盖。
 * 后续可扩展为读取 YAML/JSON 配置文件（nlohmann-json 已安装，可以直接用）。
 *
 * 为什么用 struct 而不是分散的全局变量？
 *   1. 类型安全：IDE 可以自动补全 cfg.db_host 而不是查找全局字符串
 *   2. 传递方便：一个 ServerConfig 对象就能传给所有需要配置的模块
 *   3. 测试友好：测试时可以构造不同的 Config 而不影响全局状态
 *
 * 每个字段都设置了合理的默认值，开箱即用。
 */

#ifndef CHATROOM_COMMON_CONFIG_H_
#define CHATROOM_COMMON_CONFIG_H_

#include <string>
#include <cstdint>

struct ServerConfig {
    // ==================== 网络配置 ====================
    int tcp_port = 8888;   ///< TCP 端口：终端客户端用（v1.0 默认端口）
    int ws_port  = 8889;   ///< WebSocket 端口：浏览器前端用

    // ==================== MySQL 数据库配置 ====================

    /**
     * 数据库连接信息
     *
     * 连接字符串等价于：
     *   mysql -h localhost -P 3306 -u chat -p123456 chatroom
     *
     * 生产环境注意：
     *   - 密码不应该硬编码在代码里，应从环境变量或配置文件读取
     *   - db_host 可以改为远程 IP 实现数据库分离部署
     */
    std::string db_host     = "localhost";
    int         db_port     = 3306;
    std::string db_user     = "chat";
    std::string db_password = "123456";
    std::string db_name     = "chatroom";

    // ==================== 心跳配置 ====================

    /**
     * 心跳三级阈值：
     *   客户端空闲 < heartbeat_idle_sec  → 正常，不做任何操作
     *   客户端空闲 >= heartbeat_idle_sec → 发送 PING 探测
     *   客户端空闲 >= heartbeat_dead_sec → 认定为死连接，断开
     *
     * idle_dead - idle_idle = 30 秒的缓冲窗口，
     * 允许 3 次 PING（每秒检查一次）无回应才断开，
     * 容忍网络短暂波动或客户端短暂卡顿。
     */
    int heartbeat_idle_sec = 60;   ///< 空闲多少秒开始发 PING 探测
    int heartbeat_dead_sec = 90;   ///< 多少秒无任何活动认定为死连接

    // ==================== 日志配置 ====================
    std::string log_path = "logs/";    ///< 日志文件存放目录
    bool   debug_mode    = true;       ///< true=输出 DEBUG 日志, false=仅 INFO+
};

/**
 * @brief 从命令行参数覆盖配置
 *
 * 参数格式：./chat_server [tcp_port] [ws_port]
 * 示例：  ./chat_server 9999 10000
 *
 * 这是最简单的方式，后续可扩展 getopt 长参数：
 *   ./chat_server --tcp-port=9999 --db-password=xxx
 *
 * @param argc main 的 argc
 * @param argv main 的 argv
 * @return 合并后的配置
 */
ServerConfig parse_args(int argc, char* argv[]);

#endif  // CHATROOM_COMMON_CONFIG_H_
