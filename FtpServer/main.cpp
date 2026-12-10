#include <iostream>
#include <string>
#include <cstdlib>
#include "ftpservercli.h"

using namespace std;

int main(int argc, char* argv[])
{
    unsigned short port = 21;
    string confFile = "ftp.conf";
    bool autoStart = false;
    bool customPort = false;

    for (int i = 1; i < argc; i++)
    {
        string arg = argv[i];
        if ((arg == "-p" || arg == "--port") && i + 1 < argc)
        {
            int p = atoi(argv[++i]);
            if (p > 0 && p <= 65535)
            {
                port = (unsigned short)p;
                customPort = true;
            }
        }
        else if ((arg == "-c" || arg == "--config") && i + 1 < argc)
        {
            confFile = argv[++i];
        }
        else if (arg == "--autostart" || arg == "-a")
        {
            autoStart = true;
        }
        else
        {
            int p = atoi(arg.c_str());
            if (p > 0 && p <= 65535)
            {
                port = (unsigned short)p;
                customPort = true;
            }
        }
    }

    FTPServerCLI cli(port, confFile, false);
    if (customPort && autoStart)
        cli.execCmd("start " + to_string(port));
    else if (autoStart)
        cli.execCmd("start");

    cli.runCLI();
    return 0;
}
