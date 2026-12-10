#include "ftpservercli.h"

#include <iostream>
#include <sstream>
#include <cstdlib>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

using namespace std;

FTPServerCLI::FTPServerCLI(unsigned short port, const string& confFile, bool autoStart)
    : CmdLineInterface("ftp-server> ")
{
    server = new FTPServer(port, confFile);
    server->configServer();
    initConsole();
    initCmd();

    cout << "==============================================" << endl;
    cout << "   FTP Server v1.0 - Nhom 11 (LTHTM)          " << endl;
    cout << "==============================================" << endl;
    cout << "Cau hinh mac dinh: cong " << server->getPort()
         << " | thu muc goc: " << server->getServerConfig()->getRootDir() << endl;
    cout << "Go 'start [port]' de khoi chay server hoac 'help' de xem tro giup." << endl;

    if (autoStart)
    {
        string args[1] = { "start" };
        doStart(args, 1);
    }
}

FTPServerCLI::~FTPServerCLI()
{
    if (server != NULL)
    {
        if (server->isRunning())
            server->stop();
        delete server;
        server = NULL;
    }
}

void FTPServerCLI::initConsole()
{
#ifdef _WIN32
    SetConsoleTitleA("FTP Server v1.0 - Nhom 11");
#endif
}

void FTPServerCLI::initCmd()
{
    addCmd("start",   CLI_CAST(&FTPServerCLI::doStart));
    addCmd("stop",    CLI_CAST(&FTPServerCLI::doStop));
    addCmd("restart", CLI_CAST(&FTPServerCLI::doRestart));
    addCmd("status",  CLI_CAST(&FTPServerCLI::doStatus));
    addCmd("reload",  CLI_CAST(&FTPServerCLI::doReload));
    addCmd("help",    CLI_CAST(&FTPServerCLI::doHelp));
}

void FTPServerCLI::runCLI()
{
    run();
}

void FTPServerCLI::execCmd(const string& line)
{
    istringstream iss(line);
    string argv[CMD_MAX_ARG_NUM];
    int argc = 0;
    while (argc < (int)CMD_MAX_ARG_NUM && (iss >> argv[argc]))
        argc++;

    if (argc == 0) return;
    if (argv[0] == "start")        doStart(argv, argc);
    else if (argv[0] == "stop")    doStop(argv, argc);
    else if (argv[0] == "restart") doRestart(argv, argc);
    else if (argv[0] == "status")  doStatus(argv, argc);
    else if (argv[0] == "reload")  doReload(argv, argc);
    else if (argv[0] == "help")    doHelp(argv, argc);
    else cout << "Lenh khong duoc ho tro. Go 'help' de xem danh sach lenh." << endl;
}

// UC1: Start Server
void FTPServerCLI::doStart(string cmd_argv[], int cmd_argc)
{
    if (server->isRunning())
    {
        cout << "server is running (port " << server->getPort() << ")" << endl;
        return;
    }

    bool ok = false;
    if (cmd_argc >= 2)
    {
        int customPort = atoi(cmd_argv[1].c_str());
        if (customPort <= 0 || customPort > 65535)
        {
            cout << "Cong khong hop le: " << cmd_argv[1] << endl;
            return;
        }
        ok = server->start((unsigned short)customPort);
    }
    else
    {
        ok = server->start();
    }

    if (ok)
        cout << "server started running on port " << server->getPort() << endl;
    else
        cout << "FTP Server failed to start on port " << server->getPort() << endl;
}

// UC2: Stop Server
void FTPServerCLI::doStop(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    if (!server->isRunning())
    {
        cout << "server is not running" << endl;
        return;
    }
    server->stop();
    cout << "server stopped" << endl;
}

// UC3: Restart Server
void FTPServerCLI::doRestart(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    if (server->restart())
        cout << "FTP Server restarted on port " << server->getPort() << endl;
    else
        cout << "FTP Server failed to restart" << endl;
}

// UC4: Get Server's Status
void FTPServerCLI::doStatus(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    cout << server->getStatus() << endl;
}

void FTPServerCLI::doReload(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    server->configServer();
    cout << "Da nap lai cau hinh va danh sach tai khoan ("
         << server->getServerConfig()->getAccountCount() << " tai khoan)." << endl;
}

void FTPServerCLI::doHelp(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    cout << "Cac lenh quan tri FTP Server:" << endl;
    cout << "- start [port]        Khoi chay FTP Server (mac dinh theo ftp.conf)" << endl;
    cout << "- stop                Dung FTP Server va dong cac phien" << endl;
    cout << "- restart             Nap lai cau hinh/tai khoan va khoi chay lai Server" << endl;
    cout << "- status              Xem trang thai, cong, thu muc goc va so phien" << endl;
    cout << "- reload              Nap lai tep cau hinh va danh sach tai khoan" << endl;
    cout << "- help                Hien thi tro giup" << endl;
    cout << "- quit                Dung Server va thoat chuong trinh" << endl;
}
