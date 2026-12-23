/*
1. 读配置文件 my.cnf（IP、端口、线程数）
2. 监听端口，接受客户端连接
3. 用 epoll 监听哪些连接有数据
4. 有数据就交给线程池，工作线程去处理
5. 处理时解析 JSON，查 MySQL（注册/登录/查票/预定/取消）
6. 把结果用 JSON 发回客户端
*/
// 围绕这六件事设计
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
#include <fcntl.h>
#include <sys/epoll.h>
#include <jsoncpp/json/json.h>
#include <mysql/mysql.h>
#include <pthread.h>
#define EV_MAX 128

using namespace std;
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
// 1.SerConf配置结构体
//  服务端配置：对应my.cnf里的内容
struct SerConf
{
    SerConf()
    {
        ips = "127.0.0.1";
        port = 6000;
        lismax = 128;
        taskmax = 512;
        threadnum = 4;
    }

    bool ReadConf(const string filename); // 读声明
    void PrintInfo();                     // 打印声明

    string ips;    // 服务端IP
    short port;    // 服务端端口
    int lismax;    // listen的backlog（监听队列长度）
    int taskmax;   // 线程池任务队列大小
    int threadnum; // 线程池工作线程数
};
// 2.socket多态家族
// socket基类：规定所有socket都要实现Handle_data()
// 目的：用多态统一“处理事件”的接口。线程池拿到 Socket* 直接调 Handle_data()，不用判断是监听 socket 还是客户端 socket。
class Socket
{
public:
    Socket(int fd, int epfd) : m_fd(fd), m_epfd(epfd)
    {
    }
    virtual ~Socket()
    {
        close(m_fd);
    }
    virtual void Handle_data() = 0;
    int m_fd;   // socket文件描述符
    int m_epfd; // epoll文件描述符
};
// 监听socket：负责accept新连接
class LisSocket : public Socket
{
public:
    LisSocket(int fd, int epfd) : Socket(fd, epfd)
    {
    }
    void Handle_data() override; // 接新客户端
private:
    void RestEvent(); // 重新注册epoll

private:
    unsigned int m_Count = 1;
};
// 已连接socket：负责recv收数据，解析JSON，处理业务
class ConSocket : public Socket
{
public:
    ConSocket(int fd, int epfd) : Socket(fd, epfd), m_OpType(-1)
    {
    }
    void Handle_data() override;

private:
    void RestEvent();
    void DeleteFromEpoll();

    void Get_OpType(char buff[]);

    void Send_Ok();
    void Send_Err();
    void Send_JsonObj(Json::Value &root);

    void User_Register();
    void User_Login();
    void Show_Ticket();
    void Yd_Ticket();
    void My_Orders();
    void Cancel_Order();

private:
    int m_OpType;      // 客户端这次要执行的操作类型
    Json::Value m_val; // 解析出来的客户端JSON
};

// 3.MysqlClient数据库封装类
// MySQL封装类：负责连接数据库和具体的SQL操作
class MysqlClient
{
public:
    MysqlClient() // 设置默认链接信息
    {
        db_ip = "127.0.0.1";
        db_port = 3306;
        db_name = "c2507db";
        db_username = "root";
        db_passwd = "123456";
    }
    MysqlClient(string ip, short port, string dbname, string dbusername, string dbpasswd)
    {
        db_ip = ip;
        db_port = port;
        db_name = dbname;
        db_username = dbusername;
        db_passwd = dbpasswd;
    }
    ~MysqlClient()
    {
        mysql_close(&mysql_con);
    }
    bool Connect_MysqlServer();                                                         // 连接数据库
    string Escape(const string &s);                                                     // 字符串转义，防 SQL 注入（连接成功后调用）
    bool Db_User_Register(const string &tel, const string &name, const string &passwd); // 往 user_info 表插入一条用户记录
    bool Db_User_Login(const string &tel, string &name, const string &passwd);          // 按手机号和密码查询 user_info，验证登录
    bool Db_Show_Ticket(Json::Value &res);                                              // 查询 ticket_table，把票务信息装进 JSON 返回
    bool Db_Yd_Ticket(const string &tel, const string &tk_id);                          // 预定：检查票数 + 更新 count + 插入 yd_table
    bool Db_My_Orders(const string &tel, Json::Value &res);
    bool Db_Cancel_Order(const string &tel, const string &yd_id);

private:
    // 预定用的数据库事务控制
    void Mysql_Begin();    // 开启事务
    void Mysql_RollBack(); // 回滚事务
    void Mysql_Commit();   // 提交事务
private:
    string db_ip;       // 数据库IP
    short db_port;      // 数据库端口
    string db_name;     // 数据库名
    string db_username; // 数据库用户名
    string db_passwd;   // 数据库密码

    MYSQL mysql_con; // MySQL 连接句柄
};
// 4.线程池ThreadPool声明
// 线程池任务节点：每个任务就是一个待处理的Socket*
typedef struct
{
    Socket *con;

} task_t;
// 线程池
class ThreadPool
{
public:
    ThreadPool(int num, int task_num) : thread_num(num), max_queue(task_num)
    {
        queue = nullptr;
        front = 0;
        rear = 0;
        count = 0;
        stop = 0;
    }
    bool Thread_Pool_Init();        // 初始化任务队列，锁，条件变量
    void Add_Task(Socket *csocket); // 主线程往队列里放任务
    void Start_Thread();            // 创建工作线程
    void Work();                    // 工作线程的执行函数

private:
    task_t *queue;  // 任务队列
    int front;      // 队头
    int rear;       // 队尾
    int count;      // 当前任务数量
    int stop;       // 线程池停止标志
    int max_queue;  // 任务队列最大容量
    int thread_num; // 工作线程数

    pthread_mutex_t mutex; // 互斥锁 保护任务队列和count
    pthread_cond_t cond;   // 条件变量 没有任务时工作线程等待，有任务时唤醒
};
// 6.TcpSer服务端总控类
// 服务端总控类：负责初始化网络，启动线程池，运行epoll事件循环
class TcpSer
{
public:
    TcpSer(SerConf &sc) : m_conf(sc), m_pool(sc.threadnum, sc.taskmax)
    {
        m_sockfd = -1;
        m_epfd = -1;
        m_num = 0;
    }

    bool Ser_Init(); // 初始化：建 socket、建 epoll、启动线程池
    void Run();      // 主循环：epoll_wait 等事件

private:
    bool create_socket(); // socket + bind + listen
    void do_events();     // 处理就绪事件，把 Socket* 丢进线程池

private:
    SerConf m_conf;                   // 服务端配置
    int m_sockfd;                     // 监听套接字
    int m_epfd;                       // epoll 文件描述符
    struct epoll_event m_evs[EV_MAX]; // 存放就绪事件的数组
    int m_num;                        // 本次 epoll_wait 返回几个就绪事件

    ThreadPool m_pool; // 线程池对象
};
