#ifndef FTPSERVER_H_
#define FTPSERVER_H_

#include <string>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <set>
#include <fstream>
#include "tcpserver.h"
#include "ftpsession.h"
#include "ftpserverconfig.h"

using namespace std;

/**
 *  FTPServer - Lớp điều khiển máy chủ FTP đa luồng
 *  (Kế thừa TCPServer của ServerSocketLib, tuân theo thiết kế Bảng 4.2 & Hình 4.9).
 */
class FTPServer : public TCPServer
{
private:
    string                  confFileName;
    bool                    portOverridden;
    std::atomic<int>        sessionCount;
    mutable std::mutex      sessionMutex;
    std::condition_variable sessionCv;
    std::set<FTPSession*>   activeSessions;

    std::mutex              logMutex;
    std::ofstream           logStream;

public:
    FTPServer(unsigned short port = 21, const string& confFile = "ftp.conf");
    virtual ~FTPServer();

    // Quản lý vòng đời Server (UC1 – UC4)
    bool   start();
    bool   start(unsigned short customPort);
    void   stop();
    bool   restart();
    string getStatus() const;

    int              getSessionCount() const { return sessionCount.load(); }
    unsigned short   getPort() const         { return port; }
    FTPServerConfig* getServerConfig() const { return static_cast<FTPServerConfig*>(conf); }

    virtual bool configServer() override;

protected:
    virtual bool loadServerConfig(const string& confFile) override;
    virtual void initCmd() override;
    virtual void startNewSession(TcpSocket slave) override;

private:
    // Các hàm nhận, phân tích và điều phối lệnh của phiên (UC6)
    int     readCmd(TcpSocket& slave, string& cmdBuf);
    uint8_t parseCmd(const string& cmdBuf, string cmd_argv[], int& cmd_argc);

    void writeLog(const string& msg);
    static string currentTimestamp();
};

#endif // FTPSERVER_H_
