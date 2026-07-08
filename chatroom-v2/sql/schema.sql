-- ============================================================
--  聊天室 v2.0 数据库建表脚本
--
--  使用方式:
--    mysql -u chat -p123456 chatroom < sql/schema.sql
--
--  验证:
--    mysql -u chat -p123456 chatroom -e "SHOW TABLES;"
--    mysql -u chat -p123456 chatroom -e "DESC users;"
-- ============================================================

USE chatroom;

-- 按依赖顺序删除（先删子表再删父表，否则外键约束报错）
DROP TABLE IF EXISTS group_members;
DROP TABLE IF EXISTS messages;
DROP TABLE IF EXISTS `groups`;
DROP TABLE IF EXISTS users;

-- ============================================================
--  users — 用户表
--  存储所有注册用户的基本信息、密码哈希和在线状态
-- ============================================================
CREATE TABLE users (
    id          INT PRIMARY KEY AUTO_INCREMENT  COMMENT '用户唯一ID（自增主键）',
    account     VARCHAR(20)  NOT NULL UNIQUE    COMMENT '登录账号（6位数字，服务端分配，如 809970）',
    password    VARCHAR(128) NOT NULL           COMMENT '密码哈希值（SHA256(明文密码+随机盐)，64字符hex）',
    salt        VARCHAR(32)  NOT NULL           COMMENT '密码盐值（16字符随机hex，每个用户独立）',
    nickname    VARCHAR(32)  NOT NULL           COMMENT '显示昵称（用户自定义，如 Alice、小明）',
    status      TINYINT      DEFAULT 1          COMMENT '在线状态：0=离线 1=在线（注册后默认在线）',
    last_login  DATETIME                        COMMENT '最后登录时间（登录成功时更新为 NOW()）',
    created_at  DATETIME     DEFAULT CURRENT_TIMESTAMP COMMENT '注册时间（插入时自动填充）',
    INDEX idx_account (account)                 -- 加速按账号登录的查询
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='用户表';

-- ============================================================
--  messages — 消息表
--  统一存储私聊和群聊消息，通过 receiver_id/group_id 区分类型
--  BIGINT 自增主键支持海量消息（每天 100 万条可用 2500 万年）
-- ============================================================
CREATE TABLE messages (
    id          BIGINT PRIMARY KEY AUTO_INCREMENT COMMENT '消息唯一ID（BIGINT 自增，支持海量数据）',
    sender_id   INT          NOT NULL              COMMENT '发送者用户ID（FK → users.id）',
    receiver_id INT          DEFAULT NULL          COMMENT '私聊接收者ID（NULL=非私聊；非NULL=私聊目标用户）',
    group_id    INT          DEFAULT NULL          COMMENT '群聊ID（NULL=非群聊；非NULL=群聊目标群）',
    content     TEXT         NOT NULL              COMMENT '消息正文（TEXT 支持长消息，utf8mb4 支持 emoji）',
    created_at  DATETIME     DEFAULT CURRENT_TIMESTAMP COMMENT '发送时间（插入时自动填充）',

    -- idx_group_time: 加速群聊历史按时间倒序查询（最常用查询之一）
    INDEX idx_group_time   (group_id, created_at DESC),

    -- idx_private: 加速私聊历史查询（A↔B 双向消息）
    INDEX idx_private      (sender_id, receiver_id, created_at DESC),

    -- idx_user_msgs: 加速"我的所有消息"查询（登录后拉取最近记录）
    INDEX idx_user_msgs    (sender_id, created_at DESC),

    -- 外键约束：发送者和接收者必须存在于 users 表
    FOREIGN KEY (sender_id)   REFERENCES users(id),
    FOREIGN KEY (receiver_id) REFERENCES users(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='消息表（私聊+群聊统一存储）';

-- ============================================================
--  groups — 群组表
--  存储群组基本信息
--  注意：groups 是 MySQL 8.0.2+ 的保留字，必须用反引号包裹
-- ============================================================
CREATE TABLE `groups` (
    id          INT PRIMARY KEY AUTO_INCREMENT  COMMENT '群组唯一ID（自增主键）',
    name        VARCHAR(50)  NOT NULL           COMMENT '群名称（如 技术交流群、篮球群）',
    owner_id    INT          NOT NULL           COMMENT '群主用户ID（FK → users.id，创建者自动成为群主）',
    created_at  DATETIME     DEFAULT CURRENT_TIMESTAMP COMMENT '创建时间',
    FOREIGN KEY (owner_id) REFERENCES users(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='群组表';

-- ============================================================
--  group_members — 群成员表
--  多对多关联表：一个群有多个成员，一个用户属于多个群
--  联合主键保证同一用户不能重复加入同一群
-- ============================================================
CREATE TABLE group_members (
    group_id    INT         COMMENT '群组ID（FK → groups.id）',
    user_id     INT         COMMENT '用户ID（FK → users.id）',
    joined_at   DATETIME DEFAULT CURRENT_TIMESTAMP COMMENT '加入时间',
    PRIMARY KEY (group_id, user_id),              -- 联合主键：防重复加入
    FOREIGN KEY (group_id) REFERENCES `groups`(id),
    FOREIGN KEY (user_id)  REFERENCES users(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='群成员关联表（多对多）';

-- ============================================================
--  friends — 好友关系表
--  双向好友：A加B为好友后，双方互为好友（status=1时双向生效）
--  status：0=待同意 1=已同意 2=已拒绝
-- ============================================================
CREATE TABLE friends (
    id          INT PRIMARY KEY AUTO_INCREMENT  COMMENT '好友关系ID',
    user_id     INT       NOT NULL              COMMENT '发起请求的用户ID（FK → users.id）',
    friend_id   INT       NOT NULL              COMMENT '被添加的用户ID（FK → users.id）',
    status      TINYINT   DEFAULT 0             COMMENT '0=待同意 1=已同意 2=已拒绝',
    created_at  DATETIME  DEFAULT CURRENT_TIMESTAMP COMMENT '请求发起时间',
    updated_at  DATETIME  DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP COMMENT '最后更新时间',
    UNIQUE KEY uk_friendship (user_id, friend_id),
    FOREIGN KEY (user_id)   REFERENCES users(id),
    FOREIGN KEY (friend_id) REFERENCES users(id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='好友关系表';
