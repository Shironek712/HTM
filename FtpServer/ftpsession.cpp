#include "ftpsession.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <vector>
#include <algorithm>
#include <ctime>
#include <cstdio>
#include <cctype>
#include <cstring>

#if __cplusplus >= 201703L
#include <filesystem>
namespace fs = std::filesystem;
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

using namespace std;

// ======================================================================
//  Khởi tạo & Hủy FTPSession
// ======================================================================
FTPSession::FTPSession(const TcpSocket& slaveSock, FTPServerConfig* cfg)
    : Session(slaveSock, cfg),
      ftpConf(*cfg)
{
    // Đóng descriptor mặc định chưa bind của pasvMaster cho tới khi nhận lệnh PASV
    pasvMaster.close();
    reset();
}

FTPSession::~FTPSession()
{
    closeSessionSockets();
}

void FTPSession::reset()
{
    closePasv();
    info = FTPSessionInfo();
}

void FTPSession::closePasv()
{
    pasvMaster.close();
    info.isPasvOpen = false;
}

void FTPSession::closeSessionSockets()
{
    std::lock_guard<std::mutex> lock(sockMutex);
    quitSession = true;
    closePasv();
    if (slave.isAlive())
        slave.close();
}

void FTPSession::updateSessionInfo(const string& newDir)
{
    info.currentDir = newDir.empty() ? "/" : newDir;
}

// ======================================================================
//  Hàm nội bộ gửi phản hồi & kiểm tra tiền điều kiện (Mục 4.4.2)
// ======================================================================
bool FTPSession::sendAllData(TcpSocket& sock, const char* data, int len)
{
    int totalSent = 0;
    try
    {
        while (totalSent < len)
        {
            int n = sock.send(data + totalSent, len - totalSent);
            if (n <= 0)
                return false;
            totalSent += n;
        }
        return true;
    }
    catch (SocketException&)
    {
        return false;
    }
}

bool FTPSession::sendReply(const string& msg)
{
    response = msg;
    return sendAllData(slave, msg.c_str(), (int)msg.size());
}

bool FTPSession::requireLogin()
{
    if (!info.isLoggedIn)
    {
        sendReply("530 Please login with USER and PASS\r\n");
        return false;
    }
    return true;
}

string FTPSession::escapeFtpQuotes(const string& s)
{
    string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] == '"') out += "\"\"";
        else             out += s[i];
    }
    return out;
}

// ======================================================================
//  UC 6.1 & 6.2: Xác thực tài khoản (USER / PASS)
// ======================================================================
void FTPSession::doUser(string cmd_argv[], int cmd_argc)
{
    closePasv();
    info.isLoggedIn = false;
    info.currentDir = "/";

    if (cmd_argc < 2 || cmd_argv[1].empty())
    {
        info.username.clear();
        sendReply("501 Syntax error in parameters\r\n");
        return;
    }

    info.username = cmd_argv[1];
    sendReply("331 Password required\r\n");
}

void FTPSession::doPass(string cmd_argv[], int cmd_argc)
{
    if (info.username.empty())
    {
        sendReply("503 Login with USER first\r\n");
        return;
    }

    string pass = (cmd_argc >= 2) ? cmd_argv[1] : "";
    if (ftpConf.authenticate(info.username, pass))
    {
        info.isLoggedIn = true;
        info.currentDir = "/";
        sendReply("230 Logged in\r\n");
    }
    else
    {
        info.isLoggedIn = false;
        sendReply("530 Login incorrect\r\n");
    }
}

// ======================================================================
//  UC 6.3: Mở kênh dữ liệu thụ động (PASV)
// ======================================================================
void FTPSession::doPasv(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    if (!requireLogin()) return;

    // Đóng cổng Passive cũ (nếu Client gửi PASV liên tiếp mà chưa dùng)
    closePasv();

    unsigned short pasvPort = 0;
    try
    {
        pasvMaster.setListen(0);
        pasvPort = pasvMaster.getLocalPort();
    }
    catch (SocketException&)
    {
        closePasv();
        sendReply("425 Can't open passive connection\r\n");
        return;
    }

    // Xác định địa chỉ IPv4 để trả về trong bản tin 227
    string ip = ftpConf.getServerIp();
    try
    {
        string localCtrlIp = slave.getLocalAddress();
        if (ip.empty() || ip == "0.0.0.0" || ip == "auto" || ip == "127.0.0.1" || localCtrlIp == "127.0.0.1")
        {
            if (!localCtrlIp.empty() && localCtrlIp != "0.0.0.0")
                ip = localCtrlIp;
        }
    }
    catch (SocketException&)
    {
        if (ip.empty() || ip == "0.0.0.0" || ip == "auto")
            ip = "127.0.0.1";
    }

    int h1 = 127, h2 = 0, h3 = 0, h4 = 1;
    if (sscanf(ip.c_str(), "%d.%d.%d.%d", &h1, &h2, &h3, &h4) != 4)
    {
        h1 = 127; h2 = 0; h3 = 0; h4 = 1;
    }

    int p1 = (int)(pasvPort / 256);
    int p2 = (int)(pasvPort % 256);

    info.isPasvOpen = true;

    ostringstream oss;
    oss << "227 Entering Passive Mode ("
        << h1 << "," << h2 << "," << h3 << "," << h4 << ","
        << p1 << "," << p2 << ")\r\n";
    sendReply(oss.str());
}

// ======================================================================
//  Định dạng danh sách thư mục chuẩn Unix ls -l cho lệnh LIST
// ======================================================================
struct DirEntryItem
{
    string    name;
    bool      isDir;
    long long size;
    time_t    mtime;
};

static bool compareDirEntries(const DirEntryItem& a, const DirEntryItem& b)
{
    if (a.isDir != b.isDir) return a.isDir > b.isDir;
    return a.name < b.name;
}

static string formatTimeForList(time_t t)
{
    static const char* MONTHS[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    if (t <= 0) t = time(NULL);
    struct tm tmVal;
#ifdef _WIN32
    if (localtime_s(&tmVal, &t) != 0)
        return "Jan 01 00:00";
#else
    if (localtime_r(&t, &tmVal) == NULL)
        return "Jan 01 00:00";
#endif
    int mon = (tmVal.tm_mon >= 0 && tmVal.tm_mon < 12) ? tmVal.tm_mon : 0;
    char buf[32];
    snprintf(buf, sizeof(buf), "%s %02d %02d:%02d",
             MONTHS[mon], tmVal.tm_mday, tmVal.tm_hour, tmVal.tm_min);
    return string(buf);
}

string FTPSession::buildDirectoryListing(const string& physDir, bool namesOnly)
{
    vector<DirEntryItem> items;

#ifdef _WIN32
    string pattern = physDir;
    if (!pattern.empty() && pattern.back() != '\\' && pattern.back() != '/')
        pattern += "\\";
    pattern += "*";

    WIN32_FIND_DATAA fd;
    HANDLE hFind = FindFirstFileA(pattern.c_str(), &fd);
    if (hFind != INVALID_HANDLE_VALUE)
    {
        do
        {
            string name = fd.cFileName;
            if (name == "." || name == "..") continue;

            DirEntryItem item;
            item.name  = name;
            item.isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

            ULARGE_INTEGER uli;
            uli.LowPart  = fd.nFileSizeLow;
            uli.HighPart = fd.nFileSizeHigh;
            item.size    = item.isDir ? 0 : (long long)uli.QuadPart;

            ULARGE_INTEGER ft;
            ft.LowPart  = fd.ftLastWriteTime.dwLowDateTime;
            ft.HighPart = fd.ftLastWriteTime.dwHighDateTime;
            if (ft.QuadPart > 116444736000000000ULL)
                item.mtime = (time_t)((ft.QuadPart - 116444736000000000ULL) / 10000000ULL);
            else
                item.mtime = time(NULL);

            items.push_back(item);
        } while (FindNextFileA(hFind, &fd) != 0);
        FindClose(hFind);
    }
#elif __cplusplus >= 201703L
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(physDir), ec))
    {
        DirEntryItem item;
        item.name  = entry.path().filename().u8string();
        if (item.name == "." || item.name == "..") continue;
        item.isDir = entry.is_directory(ec);
        item.size  = item.isDir ? 0 : (long long)entry.file_size(ec);
        item.mtime = time(NULL);
        struct stat st;
        if (stat(entry.path().u8string().c_str(), &st) == 0)
            item.mtime = st.st_mtime;
        items.push_back(item);
    }
#else
    DIR* dp = opendir(physDir.c_str());
    if (dp != NULL)
    {
        struct dirent* ep;
        while ((ep = readdir(dp)) != NULL)
        {
            string name = ep->d_name;
            if (name == "." || name == "..") continue;
            string full = physDir + "/" + name;
            struct stat st;
            DirEntryItem item;
            item.name  = name;
            item.isDir = false;
            item.size  = 0;
            item.mtime = time(NULL);
            if (stat(full.c_str(), &st) == 0)
            {
                item.isDir = S_ISDIR(st.st_mode);
                item.size  = item.isDir ? 0 : (long long)st.st_size;
                item.mtime = st.st_mtime;
            }
            items.push_back(item);
        }
        closedir(dp);
    }
#endif

    sort(items.begin(), items.end(), compareDirEntries);

    ostringstream out;
    for (size_t i = 0; i < items.size(); i++)
    {
        if (namesOnly)
        {
            out << items[i].name << "\r\n";
        }
        else
        {
            out << (items[i].isDir ? "drwxr-xr-x" : "-rw-r--r--")
                << " 1 ftp ftp "
                << setw(12) << items[i].size << " "
                << formatTimeForList(items[i].mtime) << " "
                << items[i].name << "\r\n";
        }
    }
    return out.str();
}

// ======================================================================
//  UC 6.4: Xem danh sách thư mục hiện tại (LIST / NLST)
// ======================================================================
void FTPSession::doList(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (!info.isPasvOpen)
    {
        sendReply("425 Use PASV first\r\n");
        return;
    }

    string targetArg = ".";
    if (cmd_argc >= 2 && !cmd_argv[1].empty() && cmd_argv[1][0] != '-')
        targetArg = cmd_argv[1];

    string physDir, virtDir;
    if (!ftpConf.resolveSafePath(info.currentDir, targetArg, physDir, virtDir) ||
        !FtpFs::isDirectory(physDir))
    {
        closePasv();
        sendReply("550 Directory not found\r\n");
        return;
    }

    TcpSocket dataSlave;
    dataSlave.close();
    try
    {
        dataSlave = pasvMaster.accept(ftpConf.getPasvTimeout());
    }
    catch (SocketException&)
    {
        closePasv();
        sendReply("425 Can't open data connection\r\n");
        return;
    }
    closePasv();

    sendReply("150 Opening data connection\r\n");

    string listing = buildDirectoryListing(physDir, false);
    bool sentOk = true;
    if (!listing.empty())
        sentOk = sendAllData(dataSlave, listing.c_str(), (int)listing.size());

    // Bắt buộc đóng dataSlave trước khi gửi mã 226 để báo EOF cho Client
    dataSlave.close();

    if (sentOk)
        sendReply("226 Transfer complete\r\n");
    else
        sendReply("426 Connection closed; transfer aborted\r\n");
}

void FTPSession::doNlst(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (!info.isPasvOpen)
    {
        sendReply("425 Use PASV first\r\n");
        return;
    }

    string targetArg = (cmd_argc >= 2 && !cmd_argv[1].empty() && cmd_argv[1][0] != '-')
                       ? cmd_argv[1] : ".";
    string physDir, virtDir;
    if (!ftpConf.resolveSafePath(info.currentDir, targetArg, physDir, virtDir) ||
        !FtpFs::isDirectory(physDir))
    {
        closePasv();
        sendReply("550 Directory not found\r\n");
        return;
    }

    TcpSocket dataSlave;
    dataSlave.close();
    try
    {
        dataSlave = pasvMaster.accept(ftpConf.getPasvTimeout());
    }
    catch (SocketException&)
    {
        closePasv();
        sendReply("425 Can't open data connection\r\n");
        return;
    }
    closePasv();

    sendReply("150 Opening data connection\r\n");
    string listing = buildDirectoryListing(physDir, true);
    bool sentOk = listing.empty() || sendAllData(dataSlave, listing.c_str(), (int)listing.size());
    dataSlave.close();

    if (sentOk) sendReply("226 Transfer complete\r\n");
    else        sendReply("426 Connection closed; transfer aborted\r\n");
}

// ======================================================================
//  UC 6.5: Chuyển thư mục & xem thư mục hiện tại (CWD / CDUP / PWD)
// ======================================================================
void FTPSession::doCwd(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (cmd_argc < 2 || cmd_argv[1].empty())
    {
        sendReply("501 Syntax error in parameters\r\n");
        return;
    }

    string physPath, virtPath;
    if (ftpConf.resolveSafePath(info.currentDir, cmd_argv[1], physPath, virtPath) &&
        FtpFs::isDirectory(physPath))
    {
        updateSessionInfo(virtPath);
        sendReply("250 Directory changed\r\n");
    }
    else
    {
        sendReply("550 Directory not found\r\n");
    }
}

void FTPSession::doCdup(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    string args[2] = { "CWD", ".." };
    doCwd(args, 2);
}

void FTPSession::doPwd(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    if (!requireLogin()) return;

    string escaped = escapeFtpQuotes(info.currentDir.empty() ? "/" : info.currentDir);
    sendReply("257 \"" + escaped + "\" is current directory\r\n");
}

// ======================================================================
//  UC 6.6: Tạo thư mục mới (MKD) & xóa thư mục rỗng (RMD)
// ======================================================================
void FTPSession::doMkd(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (cmd_argc < 2 || cmd_argv[1].empty())
    {
        sendReply("501 Syntax error in parameters\r\n");
        return;
    }

    string physPath, virtPath;
    if (!ftpConf.resolveSafePath(info.currentDir, cmd_argv[1], physPath, virtPath) ||
        virtPath == "/" || FtpFs::pathExists(physPath))
    {
        sendReply("550 Cannot create directory\r\n");
        return;
    }

    if (FtpFs::createSingleDirectory(physPath))
    {
        string escaped = escapeFtpQuotes(virtPath);
        sendReply("257 \"" + escaped + "\" created\r\n");
    }
    else
    {
        sendReply("550 Cannot create directory\r\n");
    }
}

void FTPSession::doRmd(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (cmd_argc < 2 || cmd_argv[1].empty())
    {
        sendReply("501 Syntax error in parameters\r\n");
        return;
    }

    string physPath, virtPath;
    if (!ftpConf.resolveSafePath(info.currentDir, cmd_argv[1], physPath, virtPath) ||
        virtPath == "/" || virtPath == info.currentDir)
    {
        sendReply("550 Cannot remove directory\r\n");
        return;
    }

    if (FtpFs::removeSingleDirectory(physPath))
        sendReply("250 Directory removed\r\n");
    else
        sendReply("550 Cannot remove directory\r\n");
}

// ======================================================================
//  UC 6.7: Chuyển kiểu truyền & nhận tệp upload ở chế độ Passive (TYPE / STOR)
// ======================================================================
void FTPSession::doType(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (cmd_argc < 2 || cmd_argv[1].empty())
    {
        sendReply("501 Syntax error in parameters\r\n");
        return;
    }

    char mode = (char)toupper((unsigned char)cmd_argv[1][0]);
    if (mode == 'I')
    {
        info.binaryMode = true;
        sendReply("200 Type set to I\r\n");
    }
    else if (mode == 'A')
    {
        info.binaryMode = false;
        sendReply("200 Type set to A\r\n");
    }
    else
    {
        sendReply("504 Command not implemented for that parameter\r\n");
    }
}

void FTPSession::doStor(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (!info.isPasvOpen)
    {
        sendReply("425 Use PASV first\r\n");
        return;
    }

    if (cmd_argc < 2 || cmd_argv[1].empty())
    {
        closePasv();
        sendReply("501 Syntax error in parameters\r\n");
        return;
    }

    string physPath, virtPath;
    if (!ftpConf.resolveSafePath(info.currentDir, cmd_argv[1], physPath, virtPath) ||
        virtPath == "/" || FtpFs::isDirectory(physPath))
    {
        closePasv();
        sendReply("550 Cannot create file\r\n");
        return;
    }

    bool existedBefore = FtpFs::isRegularFile(physPath);
    ofstream outFile(physPath.c_str(), ios::out | ios::binary | ios::trunc);
    if (!outFile.is_open())
    {
        closePasv();
        sendReply("550 Cannot create file\r\n");
        return;
    }

    TcpSocket dataSlave;
    dataSlave.close();
    try
    {
        dataSlave = pasvMaster.accept(ftpConf.getPasvTimeout());
    }
    catch (SocketException&)
    {
        outFile.close();
        if (!existedBefore) FtpFs::removeSingleFile(physPath);
        closePasv();
        sendReply("425 Can't open data connection\r\n");
        return;
    }
    closePasv();
    dataSlave.setTimeOut(30);

    sendReply("150 Ok to send data\r\n");

    // Chú ý: TcpSocket::recv(buf, len) của ServerSocketLib đọc tối đa (len - 1) byte,
    // nên khai báo 4097 byte để nhận đúng mỗi khối 4096 byte nhị phân nguyên vẹn.
    char buf[4097];
    bool transferOk = true;
    try
    {
        while (true)
        {
            int n = dataSlave.recv(buf, sizeof(buf));
            if (n == 0)
            {
                // Client đóng kênh dữ liệu báo hết tệp (EOF)
                break;
            }
            if (n < 0)
            {
                // Hết thời gian chờ (-2) hoặc lỗi nhận dữ liệu
                transferOk = false;
                break;
            }
            outFile.write(buf, n);
            if (!outFile.good())
            {
                transferOk = false;
                break;
            }
        }
    }
    catch (SocketException&)
    {
        transferOk = false;
    }

    outFile.flush();
    if (!outFile.good()) transferOk = false;
    outFile.close();
    dataSlave.close();

    if (transferOk)
        sendReply("226 Transfer complete\r\n");
    else
        sendReply("426 Connection closed; transfer aborted\r\n");
}

// ======================================================================
//  Hỗ trợ bổ sung RETR (download) & SIZE để tương thích thêm với các FTP Client khác
// ======================================================================
void FTPSession::doRetr(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (!info.isPasvOpen)
    {
        sendReply("425 Use PASV first\r\n");
        return;
    }

    if (cmd_argc < 2 || cmd_argv[1].empty())
    {
        closePasv();
        sendReply("501 Syntax error in parameters\r\n");
        return;
    }

    string physPath, virtPath;
    if (!ftpConf.resolveSafePath(info.currentDir, cmd_argv[1], physPath, virtPath) ||
        !FtpFs::isRegularFile(physPath))
    {
        closePasv();
        sendReply("550 File not found\r\n");
        return;
    }

    ifstream inFile(physPath.c_str(), ios::in | ios::binary);
    if (!inFile.is_open())
    {
        closePasv();
        sendReply("550 Cannot open file\r\n");
        return;
    }

    TcpSocket dataSlave;
    dataSlave.close();
    try
    {
        dataSlave = pasvMaster.accept(ftpConf.getPasvTimeout());
    }
    catch (SocketException&)
    {
        inFile.close();
        closePasv();
        sendReply("425 Can't open data connection\r\n");
        return;
    }
    closePasv();

    sendReply("150 Opening binary mode data connection\r\n");

    char buf[4096];
    bool ok = true;
    while (inFile)
    {
        inFile.read(buf, sizeof(buf));
        streamsize n = inFile.gcount();
        if (n > 0)
        {
            if (!sendAllData(dataSlave, buf, (int)n))
            {
                ok = false;
                break;
            }
        }
    }
    inFile.close();
    dataSlave.close();

    if (ok) sendReply("226 Transfer complete\r\n");
    else    sendReply("426 Connection closed; transfer aborted\r\n");
}

void FTPSession::doSize(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (cmd_argc < 2 || cmd_argv[1].empty())
    {
        sendReply("501 Syntax error in parameters\r\n");
        return;
    }

    string physPath, virtPath;
    if (!ftpConf.resolveSafePath(info.currentDir, cmd_argv[1], physPath, virtPath) ||
        !FtpFs::isRegularFile(physPath))
    {
        sendReply("550 Could not get file size\r\n");
        return;
    }

    ostringstream oss;
    oss << "213 " << FtpFs::getFileSize(physPath) << "\r\n";
    sendReply(oss.str());
}

// ======================================================================
//  UC 6.8: Xóa một tệp trong thư mục hiện tại (DELE)
// ======================================================================
void FTPSession::doDele(string cmd_argv[], int cmd_argc)
{
    if (!requireLogin()) return;

    if (cmd_argc < 2 || cmd_argv[1].empty())
    {
        sendReply("501 Syntax error in parameters\r\n");
        return;
    }

    string physPath, virtPath;
    if (ftpConf.resolveSafePath(info.currentDir, cmd_argv[1], physPath, virtPath) &&
        FtpFs::removeSingleFile(physPath))
    {
        sendReply("250 File deleted\r\n");
    }
    else
    {
        sendReply("550 Could not delete file\r\n");
    }
}

// ======================================================================
//  UC 6.9: Kết thúc phiên làm việc (QUIT) & các lệnh thông tin khác
// ======================================================================
void FTPSession::doQuit(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    sendReply("221 Goodbye\r\n");
    closeSessionSockets();
}

void FTPSession::doNoop(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    sendReply("200 NOOP ok\r\n");
}

void FTPSession::doSyst(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    sendReply("215 UNIX Type: L8\r\n");
}

void FTPSession::doFeat(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    sendReply("211-Features:\r\n PASV\r\n SIZE\r\n UTF8\r\n211 End\r\n");
}

void FTPSession::doUnknown(string cmd_argv[], int cmd_argc)
{
    (void)cmd_argv;
    (void)cmd_argc;
    sendReply("500 Unknown command\r\n");
}
