#include "ftpcli.h"
#include <iostream>
#include <cstdlib>
#include <cstdio>

#ifdef _WIN32
#include <conio.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

using namespace std;

// Nhập mật khẩu, hiển thị dấu '*' thay cho ký tự
static string readPassword()
{
    string pass;
#ifdef _WIN32
    int c;
    while ((c = _getch()) != '\r' && c != '\n')
    {
        if (c == 8 || c == 127)
        {
            if (!pass.empty())
            {
                pass.erase(pass.size() - 1);
                cout << "\b \b";
            }
        }
        else if (c >= 32)
        {
            pass += (char)c;
            cout << '*';
        }
    }
    cout << endl;
#else
    struct termios oldt, newt;
    if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &oldt) != 0)
    {
        getline(cin, pass);          // stdin không phải terminal (chạy test tự động)
        return pass;
    }
    newt = oldt;
    newt.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    int c;
    while ((c = getchar()) != '\n' && c != EOF)
    {
        if (c == 127 || c == 8)
        {
            if (!pass.empty())
            {
                pass.erase(pass.size() - 1);
                cout << "\b \b" << flush;
            }
        }
        else
        {
            pass += (char)c;
            cout << '*' << flush;
        }
    }
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    cout << endl;
#endif
    return pass;
}

FTPClientCLI::FTPClientCLI() : CmdLineInterface("ftp> ")
{
    initCmd();
}

void FTPClientCLI::initCmd()
{
    addCmd("open",    CLI_CAST(&FTPClientCLI::doOpen));
    addCmd("login",   CLI_CAST(&FTPClientCLI::doLogin));
    addCmd("ls",      CLI_CAST(&FTPClientCLI::doLs));
    addCmd("dir",     CLI_CAST(&FTPClientCLI::doLs));
    addCmd("cd",      CLI_CAST(&FTPClientCLI::doCd));
    addCmd("pwd",     CLI_CAST(&FTPClientCLI::doPwd));
    addCmd("mkdir",   CLI_CAST(&FTPClientCLI::doMkdir));
    addCmd("put",     CLI_CAST(&FTPClientCLI::doPut));
    addCmd("delete",  CLI_CAST(&FTPClientCLI::doDelete));
    addCmd("close",   CLI_CAST(&FTPClientCLI::doClose));
    addCmd("verbose", CLI_CAST(&FTPClientCLI::doVerbose));
    addCmd("help",    CLI_CAST(&FTPClientCLI::doHelp));
}

// Cập nhật dấu nhắc theo trạng thái
void FTPClientCLI::updatePrompt()
{
    if (client.loggedIn() && !client.getCurrentDir().empty())
        setCmdPrompt("ftp [" + client.getCurrentDir() + "]> ");
    else
        setCmdPrompt("ftp> ");
}

void FTPClientCLI::showError()
{
    cerr << "Loi: " << client.getLastError() << endl;
    updatePrompt();     // phòng khi phiên bị mất
}

// Kiểm tra nhanh trước khi gọi UC2..UC6
bool FTPClientCLI::needLogin()
{
    if (!client.isConnected())
    {
        cout << "Chua ket noi. Dung: open <server> [port]" << endl;
        return true;
    }
    if (!client.loggedIn())
    {
        cout << "Chua dang nhap. Dung: login" << endl;
        return true;
    }
    return false;
}

// open <server> [port]
void FTPClientCLI::doOpen(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc != 2 && cmd_argc != 3)
    {
        cout << "Cu phap: open <server> [port]" << endl;
        return;
    }
    if (client.isConnected())
    {
        cout << "Da ket noi roi. Dung lenh close truoc." << endl;
        return;
    }
    int port = (cmd_argc == 3) ? atoi(cmd_argv[2]) : 21;
    if (port <= 0 || port > 65535)
    {
        cout << "Cong khong hop le" << endl;
        return;
    }
    if (client.connect(cmd_argv[1], port))
        cout << "Da ket noi. Dung lenh login de dang nhap." << endl;
    else
        showError();
}

// login [ten_tai_khoan]
void FTPClientCLI::doLogin(char* cmd_argv[], int cmd_argc)
{
    if (!client.isConnected())
    {
        cout << "Chua ket noi. Dung: open <server> [port]" << endl;
        return;
    }
    string user;
    if (cmd_argc >= 2) user = cmd_argv[1];
    else
    {
        cout << "Ten tai khoan: ";
        getline(cin, user);
    }
    cout << "Mat khau: ";
    string pass = readPassword();

    if (client.login(user, pass))
    {
        cout << "Dang nhap thanh cong." << endl;
        updatePrompt();
    }
    else
        showError();
}

// ls
void FTPClientCLI::doLs(char* cmd_argv[], int cmd_argc)
{
    if (needLogin()) return;
    vector<string> entries;
    if (client.listDir(entries))
    {
        cout << "------ " << entries.size() << " muc ------" << endl;
        for (size_t i = 0; i < entries.size(); i++)
            cout << entries[i] << endl;
        cout << "---------------------" << endl;
    }
    else
        showError();
}

// cd <duong_dan>
void FTPClientCLI::doCd(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc != 2)
    {
        cout << "Cu phap: cd <duong dan>" << endl;
        return;
    }
    if (needLogin()) return;
    if (client.changeDir(cmd_argv[1]))
    {
        cout << "Thu muc hien tai: " << client.getCurrentDir() << endl;
        updatePrompt();
    }
    else
        showError();
}

// pwd (hiển thị currentDir đã lưu)
void FTPClientCLI::doPwd(char* cmd_argv[], int cmd_argc)
{
    if (needLogin()) return;
    cout << client.getCurrentDir() << endl;
}

// mkdir <ten>
void FTPClientCLI::doMkdir(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc != 2)
    {
        cout << "Cu phap: mkdir <ten thu muc>" << endl;
        return;
    }
    if (needLogin()) return;
    if (client.makeDir(cmd_argv[1]))
        cout << "Da tao thu muc." << endl;
    else
        showError();
}

// put <tep_cuc_bo> [ten_tren_server]
void FTPClientCLI::doPut(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc != 2 && cmd_argc != 3)
    {
        cout << "Cu phap: put <tep cuc bo> [ten tren server]" << endl;
        return;
    }
    if (needLogin()) return;
    string local = cmd_argv[1];
    string remote;
    if (cmd_argc == 3) remote = cmd_argv[2];
    else
    {
        // mặc định: lấy tên tệp (bỏ đường dẫn)
        size_t p = local.find_last_of("/\\");
        remote = (p == string::npos) ? local : local.substr(p + 1);
    }
    if (client.uploadFile(local, remote))
        cout << "Upload thanh cong: " << remote << endl;
    else
        showError();
}

// delete <ten_tep>
void FTPClientCLI::doDelete(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc != 2)
    {
        cout << "Cu phap: delete <ten tep>" << endl;
        return;
    }
    if (needLogin()) return;
    if (client.deleteFile(cmd_argv[1]))
        cout << "Da xoa tep." << endl;
    else
        showError();
}

// close
void FTPClientCLI::doClose(char* cmd_argv[], int cmd_argc)
{
    if (!client.isConnected())
    {
        cout << "Chua ket noi." << endl;
        return;
    }
    client.disconnect();
    updatePrompt();
    cout << "Da dong ket noi." << endl;
}

// verbose on|off
void FTPClientCLI::doVerbose(char* cmd_argv[], int cmd_argc)
{
    if (cmd_argc == 2)
    {
        string v = cmd_argv[1];
        if (v == "on")  client.setVerbose(true);
        else if (v == "off") client.setVerbose(false);
        else { cout << "Cu phap: verbose on|off" << endl; return; }
    }
    cout << "verbose: " << (client.getVerbose() ? "on" : "off") << endl;
}

void FTPClientCLI::doHelp(char* cmd_argv[], int cmd_argc)
{
    cout << "Cac lenh duoc ho tro:" << endl;
    cout << "- open <server> [port]      Ket noi toi FTP server (mac dinh cong 21)" << endl;
    cout << "- login [tai khoan]         Dang nhap (UC1)" << endl;
    cout << "- ls | dir                  Xem thu muc hien tai (UC2)" << endl;
    cout << "- cd <duong dan>            Chuyen thu muc (UC3)" << endl;
    cout << "- pwd                       Hien thu thu muc hien tai" << endl;
    cout << "- mkdir <ten>               Tao thu muc moi (UC4)" << endl;
    cout << "- put <tep> [ten]           Upload 1 tep len thu muc hien tai (UC5)" << endl;
    cout << "- delete <ten tep>          Xoa 1 tep (UC6)" << endl;
    cout << "- close                     Dong ket noi" << endl;
    cout << "- verbose on|off            Hien/an lenh va phan hoi FTP" << endl;
    cout << "- help                      Tro giup" << endl;
    cout << "- quit                      Ket thuc chuong trinh" << endl;
}
