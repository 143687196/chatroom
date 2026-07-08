/**
 * @file logger.h
 * @brief 日志系统封装——基于 spdlog 的企业级日志
 *
 * 从 v1.0 的 printf 宏到 v2.0 的 spdlog：进化了什么？
 *
 *   ┌──────────────┬──────────────────┬──────────────────────┐
 *   │ 特性          │ v1.0 (手写宏)     │ v2.0 (spdlog)        │
 *   ├──────────────┼──────────────────┼──────────────────────┤
 *   │ 格式          │ << 流式拼接       │ fmt 风格 "{}" 占位符   │
 *   │ 线程安全       │ 无               │ 内置 mutex            │
 *   │ 文件输出       │ 无               │ 每日滚动文件           │
 *   │ 日志级别       │ 3 级宏           │ 6 级标准 (trace→error)│
 *   │ 性能           │ 每次 flush       │ 异步模式(可选)         │
 *   │ 彩色终端       │ 无               │ 按级别着色             │
 *   └──────────────┴──────────────────┴──────────────────────┘
 *
 * spdlog 核心概念：
 *   - logger：日志记录器，可包含多个 sink
 *   - sink：  日志输出目标（控制台、文件、syslog、网络…）
 *   - level： 日志级别过滤器（trace < debug < info < warn < error < critical）
 *   - pattern：日志格式串，控制时间戳、级别、消息的显示样式
 *
 * 为什么用每日滚动文件 (daily_file_sink)？
 *   生产环境的日志文件会变得巨大（数 GB）。
 *   每天 0:00 自动将当前日志改名（chatroom_2026-06-12.log），
 *   新日志写入新的 chatroom.log，方便归档和问题定位。
 *
 * 全局默认 logger：
 *   spdlog::set_default_logger() 后，可直接用 spdlog::info()、spdlog::error() 等
 *   全局函数写日志，无需在每个类中传递 logger 对象。
 */

#ifndef CHATROOM_COMMON_LOGGER_H_
#define CHATROOM_COMMON_LOGGER_H_

#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/daily_file_sink.h>
#include <memory>
#include <iostream>
#include <string>

/**
 * @brief 初始化日志系统
 *
 * 应在 main() 函数的最开始调用，早于任何日志输出。
 * 创建两个 sink 并组合成一个 logger：
 *
 *   1. stdout_color_sink_mt（控制台输出）
 *      - level: debug（开发阶段输出所有调试日志）
 *      - 彩色：ERROR 红色, WARN 黄色, INFO 绿色, DEBUG 灰色
 *      - pattern: "[时间] [级别] 消息"
 *      - _mt 后缀 = multi-thread safe（带 mutex 保护）
 *
 *   2. daily_file_sink_mt（文件输出）
 *      - level: info（文件只记录 INFO 及以上，减少磁盘写入）
 *      - 路径: logs/chatroom.log
 *      - 每天 0:00 自动滚动（旧文件保留在 logs/ 目录）
 *      - pattern: 同控制台但无彩色代码
 *
 * 异常处理：
 *   日志系统初始化失败不应导致程序崩溃。
 *   catch 异常后输出到 stderr，程序可以继续运行（只是没了日志）。
 */
inline void init_logger() {
    try {
        // --- 控制台 sink：彩色 + debug 级别 ---
        auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
        console_sink->set_level(spdlog::level::debug);
        console_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");
        // %^ %$ 之间为彩色输出区域，%l = 日志级别缩写

        // --- 文件 sink：每日滚动 + info 级别 ---
        auto file_sink = std::make_shared<spdlog::sinks::daily_file_sink_mt>(
            "logs/chatroom.log", 0, 0);   // 0, 0 = 每天午夜 00:00 滚动
        file_sink->set_level(spdlog::level::info);
        file_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");

        // --- 组合 sink ---
        std::vector<spdlog::sink_ptr> sinks {console_sink, file_sink};
        auto logger = std::make_shared<spdlog::logger>("chatroom", sinks.begin(), sinks.end());
        logger->set_level(spdlog::level::debug);   // logger 级别是天花板，sink 级别可以收紧

        spdlog::set_default_logger(logger);
        spdlog::info("日志系统初始化完成");
    } catch (const spdlog::spdlog_ex& ex) {
        // 日志系统初始化失败不应该导致程序崩溃
        std::cerr << "日志初始化失败: " << ex.what() << std::endl;
    }
}

#endif  // CHATROOM_COMMON_LOGGER_H_
