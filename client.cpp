// 显示菜单给用户看 → 把用户输入打包成 JSON 发给服务端 → 把服务端返回的 JSON 解析出来打印给用户看。
//  1.连接服务端+打印菜单
#include "client.h"
// 创建客户端socket并连接服务器
bool TcpClient::Socket_Init()
{
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd == -1)
    {
        cout << "create socket err" << endl;
        return false;
    }

    struct sockaddr_in saddr;
    memset(&saddr, 0, sizeof(saddr));
    saddr.sin_family = AF_INET;
    saddr.sin_port = htons(port);
    saddr.sin_addr.s_addr = inet_addr(ips.c_str());
    // 主动连接服务端
    int res = connect(sockfd, (struct sockaddr *)&saddr, sizeof(saddr));
    if (res == -1)
    {
        cout << "connect ser err" << endl;
        return false;
    }

    return true;
}
// 打印菜单，根据是否登录显示不同选项
void TcpClient::Print_info()
{
    if (!login_status)
    {
        cout << "------------用户名：游客------ 状态: 未登录--------" << endl;
        cout << " 1 登陆  2  注册   3 退出" << endl;
        cout << "------------------------------------------------" << endl;
        cout << "请输入要执行的操作:" << endl;
        cin >> op_type;

        if (op_type == 3)
        {
            op_type = TC;
        }
    }
    else
    {
        cout << "------------用户名：" << username << " ------ 状态: 已登录--------" << endl;
        cout << " 1 查看可预约的信息    2  预定" << endl;
        cout << " 3 查看我的预约       4  取消预约" << endl;
        cout << " 5 退出" << endl;
        cout << "请输入要执行的操作:" << endl;
        cin >> op_type;

        if (op_type == 5)
        {
            op_type = TC;
        }
        else
        {
            op_type += 2;
        }
    }
}
// 2.注册和登录
// 注册
void TcpClient::User_Register()
{
    cout << "请输入手机号码:" << endl;
    cin >> usertel;

    cout << "请输入用户名:" << endl;
    cin >> username;

    string passwd1, passwd2;
    cout << "请输入密码:" << endl;
    cin >> passwd1;

    cout << "请再次输入密码:" << endl;
    cin >> passwd2;

    if (passwd1 != passwd2)
    {
        cout << "密码不一致" << endl;
        return;
    }
    // 组装注册请求 JSON
    Json::Value val;
    val["type"] = ZC; // 告诉服务端“这次请求是注册”。
    val["user_tel"] = usertel;
    val["user_name"] = username;
    val["user_passwd"] = passwd1;

    string req = val.toStyledString(); // val.toStyledString() 把 Json::Value 对象转成 JSON 字符串
    send(sockfd, req.c_str(), req.size(), 0);

    // 接收服务端响应
    char buff[128] = {0};
    int res = recv(sockfd, buff, 127, 0);
    if (res <= 0)
    {
        cout << "ser close" << endl;
        cout << "注册失败" << endl;
        return;
    }

    Json::Value ra;
    Json::Reader Read;
    if (!Read.parse(buff, ra))
    {
        cout << "解析json失败" << endl;
        return;
    }

    string s = ra["status"].asString();
    if (s != "OK")
    {
        cout << "注册失败" << endl;
        return; // 修复原代码：失败必须 return，否则会继续打印成功
    }

    cout << "注册成功！" << endl;
    login_status = true; // 注册成功后直接标记为已登录
}

// 登录
void TcpClient::User_Login()
{
    cout << "请输入手机号码:" << endl;
    cin >> usertel;

    string passwd;
    cout << "请输入密码" << endl;
    cin >> passwd;

    // 组装登录请求 JSON
    // 往 JSON 变量 `val` 里按字段塞三个值
    Json::Value val;  // 声明一个 JSON 变量 `val`
    val["type"] = DL; // 存一个字段 `type`，值是 `DL`
    val["user_tel"] = usertel;
    val["user_passwd"] = passwd;

    string req = val.toStyledString();
    send(sockfd, req.c_str(), req.size(), 0);

    // 接收服务端响应
    char buff[256] = {0};
    int n = recv(sockfd, buff, 255, 0);
    if (n <= 0)
    {
        cout << "ser close" << endl;
        return;
    }

    Json::Value ra;    // 声明一个叫 `ra` 的 JSON 变量，用来装一份 JSON 数据
    Json::Reader Read; // 声明一个叫 `Read` 的解析器，用来把一段 JSON 文本读进上面的 `ra` 里
    if (!Read.parse(buff, ra))
    {
        cout << "json 解析失败" << endl;
        return;
    }

    string s = ra["status"].asString();
    if (s != "OK")
    {
        cout << "登陆失败" << endl;
        return;
    }

    username = ra["user_name"].asString(); // 服务端返回的用户名
    login_status = true;                   // 标记已登录
    cout << "登陆成功" << endl;
}

// 3.查看可预约票+预定
// 查看可预约票信息
void TcpClient::Show_Ticket()
{
    // 组装“查看”请求 JSON
    Json::Value val;
    val["type"] = CKYY;

    string req = val.toStyledString();
    send(sockfd, req.c_str(), req.size(), 0); // 把JSON文字通过网线发给服务端

    // 接收服务端返回的票列表
    char buff[1024] = {0};
    if (recv(sockfd, buff, 1023, 0) <= 0)
    {
        cout << "ser close" << endl;
        return;
    }

    Json::Value res_val;
    Json::Reader Read;
    if (!Read.parse(buff, res_val))
    {
        cout << "json解析失败" << endl;
        return;
    }

    string s = res_val["status"].asString();
    if (s != "OK")
    {
        cout << "查看预约失败" << endl;
        return;
    }

    int num = res_val["num"].asInt();
    if (num == 0)
    {
        cout << "暂时没有可预约的信息" << endl;
        return;
    }

    // 打印表头
    cout << "|序号 |  地点名称  |  总票数  |  已预定  |  日期  |" << endl;

    // 逐条打印票信息
    for (int i = 0; i < num; i++)
    {
        cout << " " << res_val["ticket_arr"][i]["ticket_id"].asString();
        cout << "   " << res_val["ticket_arr"][i]["ticket_name"].asString();
        cout << "   " << res_val["ticket_arr"][i]["ticket_max"].asString();
        cout << "   " << res_val["ticket_arr"][i]["ticket_count"].asString();
        cout << "   " << res_val["ticket_arr"][i]["ticket_date"].asString();
        cout << endl;
    }
}

// 预定
void TcpClient::Yd_Ticket()
{
    // 先查看票列表，方便用户选择序号
    Show_Ticket();

    cout << "请输入要预定的序号:" << endl;
    int index = -1;
    cin >> index;

    // 组装预定请求 JSON
    Json::Value val;
    val["type"] = YD;
    val["user_tel"] = usertel;
    val["ticket_id"] = to_string(index);

    string req = val.toStyledString();
    send(sockfd, req.c_str(), req.size(), 0);

    // 接收服务端响应
    char buff[128] = {0};
    int n = recv(sockfd, buff, 127, 0);
    if (n <= 0)
    {
        cout << "ser close" << endl;
        return;
    }

    Json::Value res_val;
    Json::Reader Read;
    if (!Read.parse(buff, res_val))
    {
        cout << "json无法解析" << endl;
        return;
    }

    string s = res_val["status"].asString();
    if (s != "OK")
    {
        cout << "预订失败" << endl;
        return;
    }

    cout << "预订成功" << endl;
}
// 查看我的预约
void TcpClient::My_Orders()
{
    Json::Value val;
    val["type"] = WDYY;
    val["user_tel"] = usertel;

    string req = val.toStyledString();
    send(sockfd, req.c_str(), req.size(), 0);

    char buff[2048] = {0};
    if (recv(sockfd, buff, 2047, 0) <= 0)
    {
        cout << "ser close" << endl;
        return;
    }

    Json::Value res_val;
    Json::Reader Read;
    if (!Read.parse(buff, res_val))
    {
        cout << "json解析失败" << endl;
        return;
    }

    string s = res_val["status"].asString();
    if (s != "OK")
    {
        cout << "查看我的预约失败" << endl;
        return;
    }

    int num = res_val["num"].asInt();
    if (num == 0)
    {
        cout << "暂时没有预约记录" << endl;
        return;
    }

    cout << "|预约号 | 票号 | 预约时间 | 状态 |" << endl;
    for (int i = 0; i < num; i++)
    {
        cout << " " << res_val["order_arr"][i]["yd_id"].asString();
        cout << "   " << res_val["order_arr"][i]["tk_id"].asString();
        cout << "   " << res_val["order_arr"][i]["ctime"].asString();
        cout << "   " << res_val["order_arr"][i]["status"].asString();
        cout << endl;
    }
}
// 取消预约
void TcpClient::Cancel_Order()
{
    // 先显示我的预约，方便用户看要取消哪个
    My_Orders();

    cout << "请输入要取消的预约号:" << endl;
    int yd_id = -1;
    cin >> yd_id;

    Json::Value val;
    val["type"] = QXYY;
    val["user_tel"] = usertel;
    val["yd_id"] = to_string(yd_id);

    string req = val.toStyledString();
    send(sockfd, req.c_str(), req.size(), 0);

    char buff[128] = {0};
    int n = recv(sockfd, buff, 127, 0);
    if (n <= 0)
    {
        cout << "ser close" << endl;
        return;
    }

    Json::Value res_val;
    Json::Reader Read;
    if (!Read.parse(buff, res_val))
    {
        cout << "json无法解析" << endl;
        return;
    }

    string s = res_val["status"].asString();
    if (s != "OK")
    {
        cout << "取消预约失败" << endl;
        return;
    }

    cout << "取消预约成功" << endl;
}
// 4.Run()主循环+main()
// 客户端主循环：显示菜单->根据用户选择调用对应功能
void TcpClient::Run()
{
    while (runing)
    {
        Print_info(); // 显示菜单，读入op_type
        switch (op_type)
        {
        case DL:
            User_Login();
            break;

        case ZC:
            User_Register();
            break;

        case CKYY:
            Show_Ticket();
            break;

        case YD:
            Yd_Ticket();
            break;

        case WDYY:
            My_Orders();
            break; // 我的预约

        case QXYY:
            Cancel_Order();
            break; // 取消预约

        case TC:
            runing = false; // 退出循环
            break;
        default:
            cout << "无效操作" << endl;
            break;
        }
    }
}
// 客户端入口
int main()
{
    TcpClient cli;
    if (!cli.Socket_Init())
    {
        return 1;
    }

    cli.Run();

    return 0;
}
// 主要是实现client.h的函数
// 先创建客户端socket然后主动连接服务端，实现,h里面的成员函数
