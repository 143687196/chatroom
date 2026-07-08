/**
 * @file user_repo.h
 * @brief 用户数据访问层（User Repository）
 *
 * 位置：四层架构中的 repository 层（数据访问层）
 *
 * 职责：
 *   封装所有对 users 表的 SQL 操作。
 *   上层（service 层）不直接写 SQL，而是调用 UserRepo 的方法。
 *   这样如果需要换数据库（MySQL → PostgreSQL），只需改 repository 层。
 *
 * 设计模式：Repository 模式（Martin Fowler《企业应用架构模式》）
 *   核心思想：在业务逻辑和数据存储之间加一层抽象。
 *   效果：
 *     - 业务代码不感知 SQL（可读性更好）
 *     - 数据库变更只影响 repository 层
 *     - 可以 mock repository 进行单元测试（不需要真实数据库）
 *
 * 为什么用 std::optional<T>？
 *   C++17 引入的 std::optional 表示"可能有值、可能无值"的语义。
 *   find_by_xxx 方法可能查不到用户——返回 std::nullopt 比返回空 User（id=0）
 *   更明确，因为能区分"没有这个用户"和"User 数据本身为空"。
 *   这是 C++ 类型的表达能力在 C++17 的重要提升。
 */

#ifndef CHATROOM_REPOSITORY_USER_REPO_H_
#define CHATROOM_REPOSITORY_USER_REPO_H_

#include "model/user.h"
#include <mysql/mysql.h>
#include <optional>
#include <vector>

class UserRepo {
public:
    /**
     * @brief 构造函数
     * @param conn MySQL 连接句柄（由 Database 管理生命周期）
     *
     * 参数是原始指针不是 shared_ptr：
     *   conn 的生命周期由 Database 对象管理，UserRepo 不持有所有权。
     *   这遵循"不拥有则不管理"的原则——UserRepo 只是 conn 的使用者。
     */
    explicit UserRepo(MYSQL* conn) : conn_(conn) {}

    // ==================== 查询 ====================

    /// 根据登录账号查找用户（用于登录验证）
    std::optional<User> find_by_account(const std::string& account);

    /// 根据数据库 ID 查找用户（用于已登录后的操作）
    std::optional<User> find_by_id(int id);

    // ==================== 创建 ====================

    /**
     * @brief 创建新用户（注册）
     *
     * @param password_hash SHA256(密码 + 盐) 的 64 字符 hex
     * @param salt          16 字符随机 hex
     * @param account       6 位数字账号（由 service 层调用 generate_account 生成）
     * @param nickname      用户昵称
     * @return 完整的 User 对象（包含数据库生成的 id）; 失败时返回 id=0 的 User
     *
     * 注意：注册后默认 status=1（在线）。
     */
    User create(const std::string& password_hash, const std::string& salt,
                const std::string& account, const std::string& nickname);

    // ==================== 更新 ====================

    /// 更新用户在线状态（登录/退出时调用）
    void update_status(int user_id, int status);

    /// 更新最后登录时间（登录成功时调用）
    void update_last_login(int user_id);

    // ==================== 其他查询 ====================

    /**
     * @brief 检查账号是否已存在
     *
     * 注册时用于检查账号是否重复。
     * 虽然 6 位数字范围 90 万足够大，但极端情况下可能碰撞。
     * 碰撞时 generate_account 重新生成一个即可。
     */
    bool account_exists(const std::string& account);

    /// 获取所有在线用户列表（用于广播在线状态变化）
    std::vector<User> get_online_users();

private:
    /// 将 MySQL 结果行转换为 User 对象（内部辅助函数）
    User row_to_user(MYSQL_ROW row);

    MYSQL* conn_;  ///< MySQL 连接句柄（不持有所有权）
};

#endif  // CHATROOM_REPOSITORY_USER_REPO_H_
