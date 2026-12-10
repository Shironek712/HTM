#ifndef FTPSERVERCLI_H_
#define FTPSERVERCLI_H_

#include <string>
#include "cli.h"
#include "ftpserver.h"

using namespace std;

/**
 *  FTPServerCLI - Giao diện dòng lệnh dành cho Quản trị viên (Admin)
 *  Kế thừa CmdLineInterface của ServerSocketLib (theo thiết kế Bảng 4.2 & Hình 4.9).
 */
class FTPServerCLI : public CmdLineInterface
{
private:
    FTPServer* server;

public:
    FTPServerCLI(unsigned short port = 21, const string& confFile = "ftp.conf", bool autoStart = false);
    virtual ~FTPServerCLI();

    void runCLI();
    void execCmd(const string& line);

protected:
    virtual void initCmd() override;
    virtual void initConsole() override;

private:
    void doStart(string cmd_argv[], int cmd_argc);    // UC1
    void doStop(string cmd_argv[], int cmd_argc);     // UC2
    void doRestart(string cmd_argv[], int cmd_argc);  // UC3
    void doStatus(string cmd_argv[], int cmd_argc);   // UC4
    void doReload(string cmd_argv[], int cmd_argc);
    void doHelp(string cmd_argv[], int cmd_argc);
};

#endif // FTPSERVERCLI_H_
