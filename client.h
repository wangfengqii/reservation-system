#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <iostream>
#include <string>
#include <jsoncpp/json/json.h>

using namespace std;
// 客户端操作类型，和服务端保持一致
enum OPTYPE
{
    DL = 1, // 登录
    ZC,     // 注册
    CKYY,   // 查看可预约
    YD,     // 预定
    WDYY,   // 我的预约
    QXYY,   // 取消预约
    TC = 0  // 退出
};
class TcpClient
{
public:
    TcpClient()
    {
        ips = "127.0.0.1";
        port = 6000;
        runing = true;
        login_status = false;
        op_type = -1;
    }

    TcpClient(string ser_ip, short ser_port) : ips(ser_ip), port(ser_port)
    {
        runing = true;
        login_status = false;
        op_type = -1;
    }

    ~TcpClient()
    {
        close(sockfd);
    }

    bool Socket_Init(); // 创建socket并connect服务端
    void Run();         // 主循环：打印菜单，读输入，调对应功能

private:
    void Print_info();    // 显示菜单，让用户选择
    void User_Register(); // 注册：发JSON注册请求，收响应
    void User_Login();    // 登录：发JSON登录请求，收响应
    void Show_Ticket();   // 查看可预约
    void Yd_Ticket();     // 预定
    void My_Orders();     // 我的预定
    void Cancel_Order();  // 取消预定

private:
    string ips; // 服务器 IP
    short port; // 服务器端口

    int sockfd;        // 客户端 socket
    bool runing;       // 是否继续运行
    bool login_status; // 是否已登录

    string username; // 用户名
    string usertel;  // 手机号

    int op_type; // 用户选择的操作
};
// 里面有两类东西：成员变量和成员函数