#ifndef FTPSERVERCONFIG_H_
#define FTPSERVERCONFIG_H_

#include <string>
#include <map>
#include <mutex>
#include "serverconfig.h"

using namespace std;

class FTPAccount : public Account
{
public:
    FTPAccount();
    FTPAccount(const string& username, const string& password);
    virtual ~FTPAccount();
};

/**
 *  FTPServerConfig - Quản lý cấu hình máy chủ, danh sách tài khoản và
 *  chuẩn hóa đường dẫn an toàn (chống Path Traversal) theo thiết kế Bảng 4.2 & Hình 4.9.
 */
class FTPServerConfig : public ServerConfig
{
private:
    string         serverIp;
    unsigned short port;
    string         rootDir;
    string         accountFile;
    bool           logging;
    string         logFileName;
    int            pasvTimeout;
    map<string, string> accounts;
    mutable std::mutex  authMutex;

public:
    FTPServerConfig();
    virtual ~FTPServerConfig();

    bool loadConfig(const string& cfgFile = "ftp.conf");
    bool loadAccounts(const string& usrFile = "ftpaccount.conf");
    virtual bool loadAccountsFromFile(const string& filename) override;

    bool authenticate(const string& user, const string& pass);

    // Chuẩn hóa đường dẫn ảo & vật lý, đảm bảo không vượt khỏi rootDir
    bool resolveSafePath(const string& currDir, const string& arg, string& outPath) const;
    bool resolveSafePath(const string& currDir, const string& arg,
                         string& outPhysicalPath, string& outVirtualPath) const;

    const string&  getServerIp() const    { return serverIp; }
    void           setServerIp(const string& ip) { serverIp = ip; }

    unsigned short getPort() const        { return port; }
    void           setPort(unsigned short p) { port = p; }

    const string&  getRootDir() const     { return rootDir; }
    bool           setRootDir(const string& dir);

    const string&  getAccountFile() const { return accountFile; }
    void           setAccountFile(const string& f) { accountFile = f; }

    bool           getLogging() const     { return logging; }
    void           setLogging(bool l)     { logging = l; }

    const string&  getLogFileName() const { return logFileName; }
    void           setLogFileName(const string& f) { logFileName = f; }

    int            getPasvTimeout() const { return pasvTimeout; }
    void           setPasvTimeout(int t)  { pasvTimeout = t; }

    size_t         getAccountCount() const;
};

// Các hàm tiện ích hệ thống tệp dùng chung
namespace FtpFs
{
    bool ensureDirectoryExists(const string& path);
    bool isDirectory(const string& path);
    bool isRegularFile(const string& path);
    bool pathExists(const string& path);
    bool createSingleDirectory(const string& path);
    bool removeSingleDirectory(const string& path);
    bool removeSingleFile(const string& path);
    long long getFileSize(const string& path);
    string canonicalizePath(const string& path);
}

#endif // FTPSERVERCONFIG_H_
