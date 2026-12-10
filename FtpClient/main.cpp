#include <iostream>
#include "ftpcli.h"
using namespace std;

int main()
{
    cout << "FTP Client v1 - go help de xem cac lenh" << endl;
    FTPClientCLI cli;
    cli.run();
    return 0;
}
