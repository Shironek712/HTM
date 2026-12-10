#ifndef FTPSESSION_H_
#define FTPSESSION_H_

#include <string>
#include <mutex>
#include "tcpserversocket.h"
#include "session.h"
#include "ftpserverconfig.h"

using namespace std;

// Tên các lệnh giao thức FTP (RFC 959)
#define FTP_CMD_USER  "USER"
#define FTP_CMD_PASS  "PASS"
#define FTP_CMD_PASV  "PASV"
#define FTP_CMD_LIST  "LIST"
#define FTP_CMD_NLST  "NLST"
#define FTP_CMD_CWD   "CWD"
#define FTP_CMD_XCWD  "XCWD"
#define FTP_CMD_CDUP  "CDUP"
#define FTP_CMD_PWD   "PWD"
#define FTP_CMD_XPWD  "XPWD"
#define FTP_CMD_MKD   "MKD"
#define FTP_CMD_XMKD  "XMKD"
#define FTP_CMD_RMD   "RMD"
#define FTP_CMD_XRMD  "XRMD"
#define FTP_CMD_TYPE  "TYPE"
#define FTP_CMD_STOR  "STOR"
#define FTP_CMD_RETR  "RETR"
#define FTP_CMD_SIZE  "SIZE"
#define FTP_CMD_DELE  "DELE"
#define FTP_CMD_QUIT  "QUIT"
#define FTP_CMD_NOOP  "NOOP"
#define FTP_CMD_SYST  "SYST"
#define FTP_CMD_FEAT  "FEAT"

/**
 *  FTPSessionInfo - Lưu toàn bộ trạng thái riêng biệt của một phiên Client
 *  theo thiết kế Bảng 4.2 và Hình 4.9.
 */
struct FTPSessionInfo
{
    string username;
    bool   isLoggedIn;
    string currentDir;
    bool   binaryMode;
    bool   isPasvOpen;

    FTPSessionInfo()
        : username(""),
          isLoggedIn(false),
          currentDir("/"),
          binaryMode(true),
          isPasvOpen(false)
    {
    }
};

/**
 *  FTPSession - Xử lý từng lệnh FTP của một phiên làm việc Client độc lập
 *  (Kế thừa lớp Session của thư viện ServerSocketLib).
 */
class FTPSession : public Session
{
private:
    TcpServerSocket  pasvMaster;
    FTPSessionInfo   info;
    FTPServerConfig& ftpConf;
    string           response;
    std::mutex       sockMutex;

public:
    FTPSession(const TcpSocket& slave, FTPServerConfig* conf);
    virtual ~FTPSession();

    virtual void reset() override;

    // Các hàm xử lý lệnh theo Use Case 6.1 – 6.9 (Bảng 4.1, Bảng 4.2 & Hình 4.9)
    void doUser(string cmd_argv[], int cmd_argc);    // UC 6.1
    void doPass(string cmd_argv[], int cmd_argc);    // UC 6.2
    void doPasv(string cmd_argv[], int cmd_argc);    // UC 6.3
    void doList(string cmd_argv[], int cmd_argc);    // UC 6.4
    void doNlst(string cmd_argv[], int cmd_argc);    // Hỗ trợ thêm NLST
    void doCwd(string cmd_argv[], int cmd_argc);     // UC 6.5
    void doCdup(string cmd_argv[], int cmd_argc);    // Hỗ trợ thêm CDUP
    void doPwd(string cmd_argv[], int cmd_argc);     // UC 6.5
    void doMkd(string cmd_argv[], int cmd_argc);     // UC 6.6
    void doRmd(string cmd_argv[], int cmd_argc);     // Hỗ trợ thêm RMD
    void doType(string cmd_argv[], int cmd_argc);    // UC 6.7
    void doStor(string cmd_argv[], int cmd_argc);    // UC 6.7
    void doRetr(string cmd_argv[], int cmd_argc);    // Hỗ trợ thêm RETR
    void doSize(string cmd_argv[], int cmd_argc);    // Hỗ trợ thêm SIZE
    void doDele(string cmd_argv[], int cmd_argc);    // UC 6.8
    void doQuit(string cmd_argv[], int cmd_argc);    // UC 6.9

    // Các lệnh bổ trợ chuẩn RFC 959 / RFC 2389
    void doNoop(string cmd_argv[], int cmd_argc);
    void doSyst(string cmd_argv[], int cmd_argc);
    void doFeat(string cmd_argv[], int cmd_argc);
    virtual void doUnknown(string cmd_argv[], int cmd_argc) override;

    void updateSessionInfo(const string& newDir);
    void closeSessionSockets();

    const string&         getResponse() const { return response; }
    const FTPSessionInfo& getInfo() const     { return info; }

private:
    bool requireLogin();
    void closePasv();
    bool sendReply(const string& msg);
    bool sendAllData(TcpSocket& sock, const char* data, int len);
    static string escapeFtpQuotes(const string& s);
    static string buildDirectoryListing(const string& physDir, bool namesOnly = false);
};

#endif // FTPSESSION_H_
