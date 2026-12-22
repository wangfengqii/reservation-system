# 基于 C/S 结构的在线预约系统

## 项目简介

基于 C++ / Linux socket / epoll / 线程池 / JSON / MySQL 的在线预约系统。

## 技术栈

- C++11
- Linux socket
- epoll + EPOLLONESHOT
- 线程池（pthread）
- JSON（jsoncpp）
- MySQL

## 功能

- 用户注册
- 用户登录
- 查看可预约项目
- 预定
- 查看我的预约
- 取消预约
- 退出

## 编译

```bash
mysql -u root -p < init.sql
g++ server.cpp -o server -I/usr/include/mysql -lmysqlclient -ljsoncpp -lpthread
g++ client.cpp -o client -ljsoncpp