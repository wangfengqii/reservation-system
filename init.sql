-- 在线预约系统 · 建库建表脚本
-- 用法: mysql -u root -p < init.sql
-- 注意: 会 DROP 重建表，已有数据会被清空

-- 1. 创建数据库
CREATE DATABASE IF NOT EXISTS c2507db DEFAULT CHARSET utf8mb4;

USE c2507db;

-- 2. 删除旧表，保证重复执行不会冲突
DROP TABLE IF EXISTS yd_table;
DROP TABLE IF EXISTS ticket_table;
DROP TABLE IF EXISTS user_info;

-- 3. 用户表
CREATE TABLE user_info (
    id INT PRIMARY KEY AUTO_INCREMENT,   -- 用户编号
    tel VARCHAR(20) NOT NULL UNIQUE,     -- 手机号
    name VARCHAR(32) NOT NULL,           -- 用户名
    passwd VARCHAR(64) NOT NULL,         -- 密码
    status INT DEFAULT 1,                -- 状态
    reg_date DATE                        -- 注册日期
);

-- 4. 票务表
CREATE TABLE ticket_table (
    tk_id INT PRIMARY KEY AUTO_INCREMENT, -- 票编号
    tk_name VARCHAR(64) NOT NULL,         -- 名称
    tk_max INT NOT NULL,                  -- 总票数
    count INT DEFAULT 0,                  -- 已预定数
    tk_date DATE                          -- 日期
);

-- 5. 预约记录表
CREATE TABLE yd_table (
    yd_id INT PRIMARY KEY AUTO_INCREMENT, -- 预约编号
    tel VARCHAR(20) NOT NULL,             -- 谁预约的
    tk_id INT NOT NULL,                   -- 票编号
    ctime DATETIME,                       -- 预约时间
    status TINYINT                        -- 状态: 1 有效 / 0 已取消
);

-- 6. 插入两条测试票务数据
INSERT INTO ticket_table (tk_name, tk_max, count, tk_date) VALUES
('周杰伦演唱会', 100, 0, '2025-06-01'),
('电影A', 50, 0, '2025-05-20');
