#include "server.h"
#include <ctype.h>

// 判断字符串是不是纯数字：拼进 SQL 的 id 字段先校验，杜绝注入
static bool Is_Number(const string &s)
{
    if (s.empty() || s.size() > 10)
    {
        return false;
    }
    for (size_t i = 0; i < s.size(); i++)
    {
        if (!isdigit((unsigned char)s[i]))
        {
            return false;
        }
    }
    return true;
}
// 读取my.cnf配置文件
bool SerConf::ReadConf(const string filename) // 正真解析文件，给成员变量赋值
{
    FILE *fp = fopen(filename.c_str(), "r");
    if (fp == NULL)
    {
        cout << "open file:" << filename << " err!" << endl;
        return false;
    }

    char buff[128] = {0};
    int num = 1;
    // 一行一行读
    while (fgets(buff, 128, fp) != NULL)
    {
        // 跳过注释行和空行
        if (strncmp(buff, "#", 1) == 0 || strncmp(buff, "\n", 1) == 0)
        {
            num++;
            continue;
        }

        // 去掉末尾换行符
        if (buff[strlen(buff) - 1] == '\n')
        {
            buff[strlen(buff) - 1] = '\0';
        }

        // 按空格切成 key 和 value
        char *k = strtok(buff, " ");
        char *v = strtok(NULL, " ");

        if (k == NULL || v == NULL)
        {
            cout << "配置文件第: " << num++ << " 无法解析" << endl;
            continue;
        }

        // 根据 key 给配置项赋值
        if (strcmp(k, "ip") == 0)
        {
            ips = v;
        }
        else if (strcmp(k, "port") == 0)
        {
            port = atoi(v);
        }
        else if (strcmp(k, "lismax") == 0)
        {
            lismax = atoi(v);
        }
        else if (strcmp(k, "taskmax") == 0)
        {
            taskmax = atoi(v);
        }
        else if (strcmp(k, "threadnum") == 0)
        {
            threadnum = atoi(v);
        }
        else
        {
            cout << "第:" << num << " 无效k: " << k << endl;
        }

        num++;
    }
    // atoi把字符串形式的数字转成真正的整数
    // 目的：配置文件里存的是文本，程序里要用数字，所以必须转换

    fclose(fp);
    return true;
}
// 打印配置信息，方便确认读对了
void SerConf::PrintInfo() // 启动时把读到的配置打印出来，方便检查my.cnf有没有写错
{
    cout << "------serconf------" << endl;
    cout << "ip: " << ips << endl;
    cout << "port: " << port << endl;
    cout << "lismax: " << lismax << endl;
    cout << "taskmax: " << taskmax << endl;
    cout << "threadnum:" << threadnum << endl;
    cout << "--------------------" << endl;
}
// 2.LisSocket监听socket的处理

// 重新注册监听socket的事件
void LisSocket::RestEvent() // 把监听socket重新注册回epoll，关注可读事件
// 目的：处理完这次事件后，恢复监听，让下一次新连接还能被检测到
{
    struct epoll_event ev;
    ev.data.ptr = this;
    ev.events = EPOLLIN | EPOLLONESHOT; // 这个fd只触发一次，触发后自动从epoll就绪列表移除
    epoll_ctl(m_epfd, EPOLL_CTL_MOD, m_fd, &ev);
}
// 监听socket就绪：accept新客户端
void LisSocket::Handle_data()
{
    int c = accept(m_fd, NULL, NULL);
    if (c < 0)
    {
        return;
    }
    RestEvent(); // 重新注册，继续监听
    printf("accept c=%d,m_Count=%d\n", c, m_Count++);
    ConSocket *cs = new ConSocket(c, m_epfd);
    if (cs == nullptr)
    {
        close(c);
        return;
    }
    struct epoll_event ev;
    ev.data.ptr = cs;
    ev.events = EPOLLIN | EPOLLONESHOT; // 防止同一个客户端被多个工作线程同时处理
    if (epoll_ctl(m_epfd, EPOLL_CTL_ADD, c, &ev) == -1)
    {
        cout << "epoll ctl add c err" << endl;
        delete cs;
        return;
    }
}

// 3.ConSocket的辅助函数（重新注册，删除epoll，解析类型，发响应）
// 重新注册已连接 socket 的事件
void ConSocket::RestEvent() // 把当前已连接的 socket 重新注册回 epoll，关注 EPOLLIN | EPOLLONESHOT
{
    struct epoll_event ev;
    ev.data.ptr = this;
    ev.events = EPOLLIN | EPOLLONESHOT;
    if (epoll_ctl(m_epfd, EPOLL_CTL_MOD, m_fd, &ev) == -1)
    {
        cout << "resetEvent err" << endl;
    }
}

// 把已连接 socket 从 epoll 中删除
void ConSocket::DeleteFromEpoll()
{
    if (epoll_ctl(m_epfd, EPOLL_CTL_DEL, m_fd, NULL) == -1)
    {
        cout << "epoll delete err" << endl;
    }
}
// 解析客户端 JSON，拿到操作类型 type
void ConSocket::Get_OpType(char buff[])
{
    Json::Reader Read;
    m_val.clear();

    if (!Read.parse(buff, m_val))
    {
        cout << "json 解析失败" << endl;
        m_OpType = -1;
        return;
    }

    m_OpType = m_val["type"].asInt();
}
// 回复简单成功 JSON：{"status":"OK"}
void ConSocket::Send_Ok()
{
    Json::Value val;
    val["status"] = "OK";
    send(m_fd, val.toStyledString().c_str(), strlen(val.toStyledString().c_str()), 0);
}
// 回复简单失败 JSON：{"status":"ERR"}
void ConSocket::Send_Err()
{
    Json::Value val;
    val["status"] = "ERR";
    send(m_fd, val.toStyledString().c_str(), strlen(val.toStyledString().c_str()), 0);
}

// 回复带数据的 JSON
void ConSocket::Send_JsonObj(Json::Value &root)
{
    send(m_fd, root.toStyledString().c_str(), strlen(root.toStyledString().c_str()), 0);
}

// 4.ConSocket的四个业务函数
// 注册：从 JSON 里取手机号、用户名、密码，调 MySQL 插入
void ConSocket::User_Register()
{
    string usertel = m_val["user_tel"].asString();
    string username = m_val["user_name"].asString();
    string userpasswd = m_val["user_passwd"].asString();

    MysqlClient cli;
    if (!cli.Connect_MysqlServer())
    {
        Send_Err();
        return;
    }

    if (!cli.Db_User_Register(usertel, username, userpasswd))
    {
        Send_Err();
        return;
    }

    Send_Ok();
}
// 登录：从 JSON 里取手机号、密码，查 MySQL，成功把用户名带回去
void ConSocket::User_Login()
{
    string usertel = m_val["user_tel"].asString();
    string passwd = m_val["user_passwd"].asString();
    string username;

    MysqlClient cli;
    if (!cli.Connect_MysqlServer())
    {
        Send_Err();
        return;
    }

    if (!cli.Db_User_Login(usertel, username, passwd))
    {
        Send_Err();
        return;
    }

    Json::Value res;
    res["status"] = "OK";
    res["user_name"] = username;
    Send_JsonObj(res);
}
// 查看可预约票信息：查 MySQL，把结果 JSON 发回去
void ConSocket::Show_Ticket()
{
    Json::Value res;
    MysqlClient cli;
    if (!cli.Connect_MysqlServer())
    {
        Send_Err();
        return;
    }

    if (!cli.Db_Show_Ticket(res))
    {
        Send_Err();
        return;
    }

    Send_JsonObj(res);
}
// 预定：从 JSON 里取手机号、票 id，调 MySQL 做扣票数 + 写预约记录
void ConSocket::Yd_Ticket()
{
    string usertel = m_val["user_tel"].asString();
    string tk_id = m_val["ticket_id"].asString();

    MysqlClient cli;
    if (!cli.Connect_MysqlServer())
    {
        Send_Err();
        return;
    }

    if (!cli.Db_Yd_Ticket(usertel, tk_id))
    {
        Send_Err();
        return;
    }

    Send_Ok();
}
// 我的预约：取出客户端手机号，查 yd_table，回 JSON 列表
void ConSocket::My_Orders()
{
    string usertel = m_val["user_tel"].asString();

    Json::Value res;
    MysqlClient cli;
    if (!cli.Connect_MysqlServer())
    {
        Send_Err();
        return;
    }

    if (!cli.Db_My_Orders(usertel, res))
    {
        Send_Err();
        return;
    }

    Send_JsonObj(res);
}

// 取消预约：取出手机号和预约记录号，取消对应记录
void ConSocket::Cancel_Order()
{
    string usertel = m_val["user_tel"].asString();
    string yd_id = m_val["yd_id"].asString();

    MysqlClient cli;
    if (!cli.Connect_MysqlServer())
    {
        Send_Err();
        return;
    }

    if (!cli.Db_Cancel_Order(usertel, yd_id))
    {
        Send_Err();
        return;
    }

    Send_Ok();
}
// 5.ConSocket::Handle_data()（连接 socket 的核心收包与分发）
// 已连接 socket 就绪后：收数据 -> 解析 JSON -> 分发到对应业务 -> 重新注册 epoll
void ConSocket::Handle_data() // 负责处理某个已连接客户端的请求
{
    char buff[1024] = {0};
    int n = recv(m_fd, buff, 1023, 0);

    // 客户端断开或出错
    if (n <= 0)
    {
        DeleteFromEpoll();
        delete this;
        cout << "client close" << endl;
        return;
    }
    // 解析 JSON，拿到操作类型 type
    Get_OpType(buff);

    // 根据操作类型调用对应业务函数
    switch (m_OpType)
    {
    case DL: // 登录
        User_Login();
        break;
    case ZC: // 注册
        User_Register();
        break;
    case CKYY: // 查看可预约
        Show_Ticket();
        break;
    case YD: // 预定
        Yd_Ticket();
        break;
    case WDYY: // 我的预约
        My_Orders();
        break;
    case QXYY: // 取消预约
        Cancel_Order();
        break;
    default:
        break;
    }
    // 处理完了，重新注册 EPOLLIN | EPOLLONESHOT，继续监听这个客户端
    RestEvent();
}

// 6.MysqlClient 连接数据库 + 注册 + 登录
// 连接MySQL服务器
bool MysqlClient::Connect_MysqlServer()
{
    // 初始化连接句柄
    if (mysql_init(&mysql_con) == NULL)
    {
        return false;
    }
    // 连接MySQL
    if (mysql_real_connect(&mysql_con,
                           db_ip.c_str(),
                           db_username.c_str(),
                           db_passwd.c_str(),
                           db_name.c_str(),
                           db_port,
                           NULL, 0) == NULL)
    {
        cout << "connect mysql err" << endl;
        return false;
    }

    return true;
}
// 字符串转义：把 ' \ 等字符转成 MySQL 认得的 \' \\，防止拼进 SQL 后改变语句含义
string MysqlClient::Escape(const string &s)
{
    string out(s.size() * 2 + 1, '\0');
    unsigned long n = mysql_real_escape_string(&mysql_con, &out[0], s.c_str(), (unsigned long)s.size());
    out.resize(n);
    return out;
}
// 注册：往 user_info 插一条记录
bool MysqlClient::Db_User_Register(const string &tel, const string &name, const string &passwd)
{
    // user_info 字段顺序：id, tel, name, passwd, status, reg_date
    string sql = string("insert into user_info values(0,'") + Escape(tel) + string("','") + Escape(name) + string("','") + Escape(passwd) + string("',1,curdate())");

    if (mysql_query(&mysql_con, sql.c_str()) != 0)
    {
        return false;
    }

    return true;
}
// 登录：按手机号和密码查用户名
// 注入：用户输入的东西，被拼进了 SQL 字符串里，MySQL 分不清哪部分是“你写的命令”、哪部分是“用户填的数据”。
bool MysqlClient::Db_User_Login(const string &tel, string &name, const string &passwd)
{
    {
        // 1. SQL 用 ? 占位，不拼用户输入
        const char *sql = "select name from user_info where tel=? and passwd=?";

        // 2. 初始化预处理语句
        MYSQL_STMT *stmt = mysql_stmt_init(&mysql_con);
        if (!stmt)
            return false;

        // 3. 让 MySQL 先解析 SQL 结构，? 是占位符
        // 此时参数还没进来，MySQL 只看到 ?，它把 SQL 结构解析好、记住。后面参数进来，MySQL 只当它是值，不重新解析结构。
        if (mysql_stmt_prepare(stmt, sql, strlen(sql)) != 0)
        {
            mysql_stmt_close(stmt);
            return false;
        }

        // 4. 绑定两个参数：tel 填第一个 ?，passwd 填第二个 ?
        MYSQL_BIND param[2];
        memset(param, 0, sizeof(param));

        param[0].buffer_type = MYSQL_TYPE_STRING;
        param[0].buffer = (void *)tel.c_str();
        param[0].buffer_length = tel.size();

        param[1].buffer_type = MYSQL_TYPE_STRING;
        param[1].buffer = (void *)passwd.c_str();
        param[1].buffer_length = passwd.size();

        mysql_stmt_bind_param(stmt, param); // 参数作为值填进去，不重新解析

        // 5. 执行
        if (mysql_stmt_execute(stmt) != 0)
        {
            mysql_stmt_close(stmt);
            return false;
        }

        // 6. 绑定结果列
        MYSQL_BIND result[1];
        memset(result, 0, sizeof(result));
        char nameBuf[256] = {0};
        unsigned long nameLen = 0;

        result[0].buffer_type = MYSQL_TYPE_STRING;
        result[0].buffer = nameBuf;
        result[0].buffer_length = sizeof(nameBuf);
        result[0].length = &nameLen;

        mysql_stmt_bind_result(stmt, result);

        // 7. 取一行
        int fetch = mysql_stmt_fetch(stmt);
        mysql_stmt_close(stmt);

        if (fetch != 0)
            return false;

        name.assign(nameBuf, nameLen);
        return true;
    }
}

// 7.MysqlClient 查票、预定 + 事务
// 查看可预约票信息：查 ticket_table，把结果装进 JSON
bool MysqlClient::Db_Show_Ticket(Json::Value &res)
{
    string sql = "select * from ticket_table";
    if (mysql_query(&mysql_con, sql.c_str()) != 0)
    {
        return false;
    }

    MYSQL_RES *r = mysql_store_result(&mysql_con);
    if (r == NULL)
    {
        return false;
    }

    int num = mysql_num_rows(r);
    res["status"] = "OK";
    res["num"] = num;

    if (num == 0)
    {
        mysql_free_result(r);
        return true;
    }

    for (int i = 0; i < num; i++)
    {
        Json::Value tmp;
        MYSQL_ROW row = mysql_fetch_row(r);

        tmp["ticket_id"] = row[0];    // tk_id
        tmp["ticket_name"] = row[1];  // tk_name
        tmp["ticket_max"] = row[2];   // tk_max
        tmp["ticket_count"] = row[3]; // count
        tmp["ticket_date"] = row[4];  // tk_date

        res["ticket_arr"].append(tmp);
    }

    mysql_free_result(r);
    return true;
}
// 预定
bool MysqlClient::Db_Yd_Ticket(const string &tel, const string &tk_id)
{
    if (!Is_Number(tk_id)) // tk_id 要拼进 SQL，先保证是纯数字
    {
        return false;
    }
    // 1.开启事务
    if (mysql_query(&mysql_con, "begin") != 0)
    {
        return false;
    }
    // 2.判断和更新合成一句：只要还有余票的行才会被+1
    string sql_setcount = "update ticket_table set count=count+1 where tk_id=" + tk_id + " and count<tk_max";
    if (mysql_query(&mysql_con, sql_setcount.c_str()) != 0)
    {
        Mysql_RollBack();
        return false;
    }
    // 3. 受影响行数 != 1 说明没抢到（售罄或票号不存在），回滚
    if (mysql_affected_rows(&mysql_con) != 1)
    {
        Mysql_RollBack();
        return false;
    }
    // 4. 写预约记录
    string sql_yd = string("insert into yd_table values(0,'") + Escape(tel) + string("',") + tk_id + string(",now(),1)");
    if (mysql_query(&mysql_con, sql_yd.c_str()) != 0)
    {
        Mysql_RollBack();
        return false;
    }
    // 5. 提交事务
    if (mysql_query(&mysql_con, "commit") != 0)
    {
        Mysql_RollBack();
        return false;
    }
    return true;
}
// 查询我的预约：按手机号查 yd_table
bool MysqlClient::Db_My_Orders(const string &tel, Json::Value &res)
{
    string sql = string("select yd_id, tk_id, ctime, status from yd_table where tel='") + Escape(tel) + string("'");

    if (mysql_query(&mysql_con, sql.c_str()) != 0)
    {
        return false;
    }

    MYSQL_RES *r = mysql_store_result(&mysql_con);
    if (r == NULL)
    {
        return false;
    }

    int num = mysql_num_rows(r);
    res["status"] = "OK";
    res["num"] = num;

    if (num == 0)
    {
        mysql_free_result(r);
        return true;
    }

    for (int i = 0; i < num; i++)
    {
        Json::Value tmp;
        MYSQL_ROW row = mysql_fetch_row(r);

        tmp["yd_id"] = row[0];  // 预约记录 id
        tmp["tk_id"] = row[1];  // 票 id
        tmp["ctime"] = row[2];  // 预约时间
        tmp["status"] = row[3]; // 1=有效，0=已取消

        res["order_arr"].append(tmp);
    }

    mysql_free_result(r);
    return true;
}

// 取消预约：确认记录有效 -> 事务：预约状态改 0 + 票数减 1
bool MysqlClient::Db_Cancel_Order(const string &tel, const string &yd_id)
{
    if (!Is_Number(yd_id)) // yd_id 要拼进 SQL，先保证是纯数字
    {
        return false;
    }
    // 1. 查这条预约是否存在、是否属于该手机号、是否有效
    string sql_check = string("select tk_id, status from yd_table where yd_id=") + yd_id + string(" and tel='") + Escape(tel) + string("' and status=1");
    if (mysql_query(&mysql_con, sql_check.c_str()) != 0)
        return false;

    MYSQL_RES *r = mysql_store_result(&mysql_con);
    if (r == NULL)
        return false;

    MYSQL_ROW row = mysql_fetch_row(r);
    if (!row)
    {
        mysql_free_result(r);
        return false;
    }

    int tk_id = atoi(row[0]);
    mysql_free_result(r);

    // 2. 开启事务，检查返回值
    if (mysql_query(&mysql_con, "begin") != 0)
        return false;

    // 3. 条件更新预约状态
    string sql_cancel = string("update yd_table set status=0 where yd_id=") + yd_id + string(" and status=1");
    if (mysql_query(&mysql_con, sql_cancel.c_str()) != 0)
    {
        Mysql_RollBack();
        return false;
    }
    if (mysql_affected_rows(&mysql_con) != 1)
    {
        Mysql_RollBack();
        return false;
    }

    // 4. 票数减 1，且不能减成负数
    string sql_count = string("update ticket_table set count=count-1 where tk_id=") + to_string(tk_id) + string(" and count>0");
    if (mysql_query(&mysql_con, sql_count.c_str()) != 0)
    {
        Mysql_RollBack();
        return false;
    }
    if (mysql_affected_rows(&mysql_con) != 1)
    {
        Mysql_RollBack();
        return false;
    }

    // 5. 提交事务，检查返回值
    if (mysql_query(&mysql_con, "commit") != 0)
    {
        Mysql_RollBack();
        return false;
    }
    return true;
}
// 开启事务
void MysqlClient::Mysql_Begin()
{
    if (mysql_query(&mysql_con, "begin") != 0)
    {
        cout << "开启事务失败" << endl;
    }
}

// 回滚事务
void MysqlClient::Mysql_RollBack()
{
    if (mysql_query(&mysql_con, "rollback") != 0)
    {
        cout << "回滚事务失败" << endl;
    }
}

// 提交事务
void MysqlClient::Mysql_Commit()
{
    if (mysql_query(&mysql_con, "commit") != 0)
    {
        cout << "提交事务失败" << endl;
    }
}

// 8.线程池
// 初始化线程池：分配任务队列，初始化锁和条件变量

bool ThreadPool::Thread_Pool_Init() // 初始化线程池
{
    queue = (task_t *)malloc(sizeof(task_t) * max_queue);
    if (queue == nullptr)
    {
        return false;
    }
    front = 0;                        // 队头
    rear = 0;                         // 队尾
    count = 0;                        // 当前任务数量
    pthread_mutex_init(&mutex, NULL); // 初始化互斥锁
    pthread_cond_init(&cond, NULL);   // 初始化条件变量
    stop = 0;                         // 停止标志
    return true;
}
// 添加任务：把就绪的Socket*放进环形队列//主线程把任务放进队列
void ThreadPool::Add_Task(Socket *csocket)
{
    pthread_mutex_lock(&mutex); // 加锁：接下来要改 queue、rear、count，这些是共享数据，必须互斥
    // 队列满了就直接丢弃，防止内存泄漏
    if (count >= max_queue)
    {
        delete csocket;
        pthread_mutex_unlock(&mutex); // 解锁
        return;
    }
    queue[rear].con = csocket;     // 把 csocket 放到队尾 rear 那个格子//任务入队
    rear = (rear + 1) % max_queue; // 队尾后移一格//队列空间循环使用，不用频繁分配内存
    count++;                       // 当前任务数+1
    // 唤醒一个正在等待的工作线程
    pthread_cond_signal(&cond);
    pthread_mutex_unlock(&mutex);
}
// 全局线程入口函数
void *worker_thread(void *arg)
{
    ThreadPool *pool = (ThreadPool *)arg;
    pool->Work(); // 调用线程池work（）
    return NULL;
}
// 启动工作线程
void ThreadPool::Start_Thread() // 创建多个工作线程
{
    pthread_t ids[thread_num];
    for (int i = 0; i < thread_num; i++)
    {
        pthread_create(&ids[i], NULL, worker_thread, this);
    }
}
// 工作线程循环：取任务->解锁->处理
void ThreadPool::Work()
{
    while (true)
    {
        pthread_mutex_lock(&mutex);
        // 没有任务且不停止时，等待
        while (count == 0 && !stop)
        {
            pthread_cond_wait(&cond, &mutex);
        }
        // 线程池要停止
        if (stop)
        {
            pthread_mutex_unlock(&mutex);
            break;
        }
        // 取队头任务
        Socket *con = queue[front].con;  // 从对头front取一个Socket*
        front = (front + 1) % max_queue; // 队头后移一个，到末尾绕回0
        count--;                         // 任务数-1

        // 先解锁，再处理任务
        pthread_mutex_unlock(&mutex);
        if (con != nullptr)
        {
            con->Handle_data();
            // con 是 LisSocket* → 调 LisSocket::Handle_data() → accept
            // con 是 ConSocket* → 调 ConSocket::Handle_data() → recv + 业务处理
        }
    }
}
// 9.TcpSer服务端总控类的实现+main函数

// 创建监听 socket：socket -> bind -> listen
bool TcpSer::create_socket() // 创建监听socket
{
    m_sockfd = socket(AF_INET, SOCK_STREAM, 0); // IPv4 TCP类型的socket
    if (m_sockfd == -1)
    {
        return false;
    }
    struct sockaddr_in saddr;
    memset(&saddr, 0, sizeof(saddr));
    saddr.sin_family = AF_INET;
    saddr.sin_port = htons(m_conf.port); // 主机字节序转为网络字节序
    saddr.sin_addr.s_addr = inet_addr(m_conf.ips.c_str());
    // 绑定网络地址信息
    int res = bind(m_sockfd, (struct sockaddr *)&saddr, sizeof(saddr));
    if (res == -1)
    {
        cout << "bind err" << endl;
        return false;
    }
    // 开始监听
    res = listen(m_sockfd, m_conf.lismax);
    if (res == -1)
    {
        return false;
    }

    return true;
}
// 服务端初始化：监听socket，建epoll，注册监听socket，启动线程池
bool TcpSer::Ser_Init()
{
    if (!create_socket()) // 先调用create_socket() 建监听 socket
    {
        return false;
    }

    m_epfd = epoll_create1(0); // 创建epoll实例，返回epoll文件描述符存到m_epfd
    if (m_epfd == -1)
    {
        return false;
    }

    // 创建socket对象，包装监听socket的fd和m_epfd
    LisSocket *sock = new LisSocket(m_sockfd, m_epfd);
    if (sock == nullptr)
    {
        cout << "create LisSocket err" << endl;
        return false;
    }

    struct epoll_event ev;
    ev.data.ptr = sock;
    ev.events = EPOLLIN | EPOLLONESHOT; // 只触发一次，防止同一个监听 socket 被多个线程同时 accept
    // 把监听socket注册进epoll
    if (epoll_ctl(m_epfd, EPOLL_CTL_ADD, m_sockfd, &ev) == -1)
    {
        cout << "epoll add sockfd err" << endl;
        return false;
    }

    // 初始化并启动线程池
    m_pool.Thread_Pool_Init();
    m_pool.Start_Thread();

    return true;
}
// 处理epoll_wait 返回的就绪事件：把就绪的 Socket* 丢进线程池
void TcpSer::do_events()
{
    for (int i = 0; i < m_num; i++)
    {
        if (m_evs[i].events & EPOLLIN) // 判断这个事件是不是可读事件
        {
            Socket *s = (Socket *)m_evs[i].data.ptr;
            if (s != nullptr)
            {
                m_pool.Add_Task(s);
            }
        }
    }
}
// 服务端主循环：epoll_wait 等事件
void TcpSer::Run()
{
    while (true)
    {
        m_num = epoll_wait(m_epfd, m_evs, EV_MAX, 5000); // 等待epoll事件

        if (m_num == -1)
        {
            cout << "epoll wait err" << endl;
        }
        else if (m_num == 0)
        {
            cout << "time out" << endl;
        }
        else
        {
            do_events();
        }
    }
}
// 服务端入口
int main()
{
    SerConf sconf; // 创建配置对象

    if (!sconf.ReadConf("my.cnf")) // 读my.cnf
    {
        return 1;
    }

    sconf.PrintInfo(); // 打印配置

    TcpSer ser(sconf); // 创建服务端总控对象，并把配置传进去

    if (!ser.Ser_Init()) // 初始化服务端
    {
        return 1;
    }

    ser.Run(); // 进入主循环

    return 0;
}
// 注入：
