# 基于 C/S 结构的在线预约系统

## 项目简介

C++11 实现的在线预约系统：客户端命令行菜单操作，通过 TCP 发送 JSON 请求；服务端用 Linux epoll + 线程池处理并发请求，MySQL 持久化数据。

## 技术栈

- C++11 / Linux socket
- epoll + EPOLLONESHOT
- 线程池（pthread + 互斥锁 + 条件变量 + 环形队列）
- JSON（jsoncpp）
- MySQL C API

## 功能

- 用户注册
- 用户登录
- 查看可预约项目
- 预定
- 查看我的预约
- 取消预约

## 目录结构

| 文件 | 作用 |
| --- | --- |
| `server.h` / `server.cpp` | 服务端：配置读取、Socket 多态、线程池、epoll 主循环、MySQL 封装 |
| `client.h` / `client.cpp` | 客户端：菜单交互、JSON 请求/响应 |
| `init.sql` | 建库建表 + 测试数据 |
| `my.snf.example` | 服务端配置示例（复制为 `my.cnf` 使用） |
| `Makefile` | 编译规则 |

## 环境依赖（Ubuntu 20.04）

```bash
sudo apt install g++ make libmysqlclient-dev libjsoncpp-dev
```

## 快速开始

```bash
# 1. 初始化数据库（会 DROP 重建表，清空已有数据）
mysql -u root -p < init.sql

# 2. 准备配置文件（my.cnf 被 .gitignore 忽略，需要自己复制）
cp my.snf.example my.cnf

# 3. 编译（生成 server / client）
make

# 4. 启动服务端（当前目录需有 my.cnf）
./server

# 5. 另开一个终端启动客户端
./client
```

## 数据库连接信息

默认连接 `127.0.0.1:3306`、库 `c2507db`、用户 `root`、密码在 `server.h` 的 `MysqlClient` 构造函数里，**请改成你本机的密码**。

## 设计要点

- **epoll + EPOLLONESHOT**：同一个连接同一时刻只允许一个线程处理；事件触发后 fd 自动从就绪队列移除，处理完由 `RestEvent()` 重新注册。
- **Socket 多态**：`LisSocket` 负责 accept 新连接，`ConSocket` 负责收数据与业务分发；线程池统一持有 `Socket*`，虚函数 `Handle_data()` 完成分派。
- **线程池**：环形任务队列 + 互斥锁 + 条件变量，主线程只做 `epoll_wait` 与入队，工作线程阻塞取任务。
- **事务**：预定、取消预约使用 `begin / commit / rollback` 保证票数与预约记录一致。
