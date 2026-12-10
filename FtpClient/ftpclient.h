#ifndef FTPCLIENT_H_INCLUDED
#define FTPCLIENT_H_INCLUDED

#include <string>
#include <vector>
#include "tcpsocket.h"

using namespace std;

/**
 *  TcpSocket của thư viện + hàm đặt thời gian chờ.
 *  (sockDesc là thuộc tính protected nên phải kế thừa mới gọi setsockopt được)
 */
class FtpSocket : public TcpSocket
{
public:
    void setTimeout(int seconds);
};

/**
 *  FTP Client v1 - theo thiết kế Bảng 3.10
 *  Chức năng: UC1 login, UC2 listDir, UC3 changeDir, UC4 makeDir,
 *             UC5 uploadFile, UC6 deleteFile
 */
class FTPClient
{
private:
    string    host;
    int       port;
    FtpSocket controlSocket;   // kênh điều khiển, tồn tại suốt phiên
    string    currentDir;      // lấy từ phản hồi 257 của PWD
    bool      isLoggedIn;
    bool      connected;       // thay cho TcpSocket::isOpen() (thư viện không có)
    string    lastReply;       // toàn bộ văn bản phản hồi gần nhất
    string    lastError;       // thông báo lỗi để giao diện hiển thị
    bool      verbose;         // in lệnh/phản hồi ra màn hình (C: / S:)
    int       timeoutSec;

public:
    FTPClient();
    ~FTPClient();

    bool connect(const string& host, int port = 21);
    bool login(const string& user, const string& pass);          // UC1
    bool listDir(vector<string>& entries);                       // UC2
    bool changeDir(const string& path);                          // UC3
    bool makeDir(const string& dirName);                         // UC4
    bool uploadFile(const string& localPath, const string& remoteName); // UC5
    bool deleteFile(const string& fileName);                     // UC6
    void disconnect();

    // Hàm hỗ trợ cho giao diện
    bool isConnected() const          { return connected; }
    bool loggedIn() const             { return isLoggedIn; }
    const string& getCurrentDir() const { return currentDir; }
    const string& getLastReply() const  { return lastReply; }
    const string& getLastError() const  { return lastError; }
    void setVerbose(bool v)           { verbose = v; }
    bool getVerbose() const           { return verbose; }

private:
    // Phương thức nội bộ (Bảng 3.10)
    bool sendCommand(const string& cmd);
    int  readResponse();
    bool parsePasvReply(const string& reply, string& ip, int& port);
    bool openDataChannel(FtpSocket& dataSock);

    // Hàm phụ
    bool readLine(string& line);
    bool sendAll(TcpSocket& s, const char* data, int len);
    bool requireLogin();
    bool updateCurrentDir();
    void sessionLost();
};

#endif // FTPCLIENT_H_INCLUDED
