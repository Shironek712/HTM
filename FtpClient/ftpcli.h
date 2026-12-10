#ifndef FTPCLI_H_INCLUDED
#define FTPCLI_H_INCLUDED

#include "cli.h"
#include "ftpclient.h"

class FTPClientCLI : public CmdLineInterface
{
private:
    FTPClient client;

public:
    FTPClientCLI();
    virtual void initCmd();

private:
    void doOpen(char* cmd_argv[], int cmd_argc);
    void doLogin(char* cmd_argv[], int cmd_argc);
    void doLs(char* cmd_argv[], int cmd_argc);
    void doCd(char* cmd_argv[], int cmd_argc);
    void doPwd(char* cmd_argv[], int cmd_argc);
    void doMkdir(char* cmd_argv[], int cmd_argc);
    void doPut(char* cmd_argv[], int cmd_argc);
    void doDelete(char* cmd_argv[], int cmd_argc);
    void doClose(char* cmd_argv[], int cmd_argc);
    void doVerbose(char* cmd_argv[], int cmd_argc);
    void doHelp(char* cmd_argv[], int cmd_argc);

    void updatePrompt();
    bool needLogin();
    void showError();
};

#endif // FTPCLI_H_INCLUDED
