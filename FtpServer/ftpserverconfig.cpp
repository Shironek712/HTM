#include "ftpserverconfig.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <algorithm>
#include <cctype>
#include <cstdlib>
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
#include <direct.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#include <limits.h>
#include <cstdio>
#endif

using namespace std;

// ======================================================================
//  Hàm phụ xử lý chuỗi
// ======================================================================
static string trimStr(const string& s)
{
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
        start++;
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
        end--;
    return s.substr(start, end - start);
}

static string trimCrLf(const string& s)
{
    size_t end = s.size();
    while (end > 0 && (s[end - 1] == '\r' || s[end - 1] == '\n'))
        end--;
    return s.substr(0, end);
}

static string toLowerStr(string s)
{
    for (size_t i = 0; i < s.size(); i++)
        s[i] = (char)tolower((unsigned char)s[i]);
    return s;
}

// ======================================================================
//  FtpFs - Tiện ích hệ thống tệp (dùng std::filesystem ở C++17, có fallback C++11)
// ======================================================================
namespace FtpFs
{
    bool pathExists(const string& path)
    {
#if __cplusplus >= 201703L
        std::error_code ec;
        return fs::exists(fs::u8path(path), ec);
#elif defined(_WIN32)
        DWORD attr = GetFileAttributesA(path.c_str());
        return (attr != INVALID_FILE_ATTRIBUTES);
#else
        struct stat st;
        return (stat(path.c_str(), &st) == 0);
#endif
    }

    bool isDirectory(const string& path)
    {
#if __cplusplus >= 201703L
        std::error_code ec;
        return fs::is_directory(fs::u8path(path), ec);
#elif defined(_WIN32)
        DWORD attr = GetFileAttributesA(path.c_str());
        return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));
#else
        struct stat st;
        return (stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode));
#endif
    }

    bool isRegularFile(const string& path)
    {
#if __cplusplus >= 201703L
        std::error_code ec;
        return fs::is_regular_file(fs::u8path(path), ec);
#elif defined(_WIN32)
        DWORD attr = GetFileAttributesA(path.c_str());
        return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
#else
        struct stat st;
        return (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode));
#endif
    }

    bool createSingleDirectory(const string& path)
    {
#if __cplusplus >= 201703L
        std::error_code ec;
        return fs::create_directory(fs::u8path(path), ec);
#elif defined(_WIN32)
        return CreateDirectoryA(path.c_str(), NULL) != 0;
#else
        return mkdir(path.c_str(), 0755) == 0;
#endif
    }

    bool ensureDirectoryExists(const string& path)
    {
        if (isDirectory(path)) return true;
#if __cplusplus >= 201703L
        std::error_code ec;
        return fs::create_directories(fs::u8path(path), ec) || isDirectory(path);
#else
        // Tạo lần lượt từng cấp thư mục
        string norm = path;
        for (size_t i = 0; i < norm.size(); i++)
        {
#ifdef _WIN32
            if (norm[i] == '/') norm[i] = '\\';
#else
            if (norm[i] == '\\') norm[i] = '/';
#endif
        }
        for (size_t i = 1; i < norm.size(); i++)
        {
            if (norm[i] == '/' || norm[i] == '\\')
            {
                string sub = norm.substr(0, i);
                if (!sub.empty() && sub.back() != ':' && !isDirectory(sub))
                    createSingleDirectory(sub);
            }
        }
        if (!isDirectory(norm))
            createSingleDirectory(norm);
        return isDirectory(norm);
#endif
    }

    bool removeSingleDirectory(const string& path)
    {
#if __cplusplus >= 201703L
        std::error_code ec;
        if (!isDirectory(path)) return false;
        return fs::remove(fs::u8path(path), ec);
#elif defined(_WIN32)
        return RemoveDirectoryA(path.c_str()) != 0;
#else
        return rmdir(path.c_str()) == 0;
#endif
    }

    bool removeSingleFile(const string& path)
    {
        if (!isRegularFile(path)) return false;
#if __cplusplus >= 201703L
        std::error_code ec;
        return fs::remove(fs::u8path(path), ec);
#elif defined(_WIN32)
        return DeleteFileA(path.c_str()) != 0;
#else
        return std::remove(path.c_str()) == 0;
#endif
    }

    long long getFileSize(const string& path)
    {
#if __cplusplus >= 201703L
        std::error_code ec;
        auto sz = fs::file_size(fs::u8path(path), ec);
        if (ec) return 0;
        return (long long)sz;
#elif defined(_WIN32)
        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &fad))
            return 0;
        LARGE_INTEGER li;
        li.HighPart = fad.nFileSizeHigh;
        li.LowPart  = fad.nFileSizeLow;
        return (long long)li.QuadPart;
#else
        struct stat st;
        if (stat(path.c_str(), &st) != 0) return 0;
        return (long long)st.st_size;
#endif
    }

    string canonicalizePath(const string& path)
    {
#if __cplusplus >= 201703L
        std::error_code ec;
        fs::path p = fs::weakly_canonical(fs::u8path(path), ec);
        if (!ec)
            return p.u8string();
        p = fs::absolute(fs::u8path(path), ec);
        if (!ec)
            return p.lexically_normal().u8string();
        return path;
#elif defined(_WIN32)
        char fullBuf[MAX_PATH * 4];
        if (_fullpath(fullBuf, path.c_str(), sizeof(fullBuf)) != NULL)
            return string(fullBuf);
        return path;
#else
        char fullBuf[PATH_MAX];
        if (realpath(path.c_str(), fullBuf) != NULL)
            return string(fullBuf);
        return path;
#endif
    }
}

// ======================================================================
//  FTPAccount
// ======================================================================
FTPAccount::FTPAccount() : Account()
{
}

FTPAccount::FTPAccount(const string& user, const string& pass) : Account(user)
{
    setPassword(pass);
}

FTPAccount::~FTPAccount()
{
}

// ======================================================================
//  FTPServerConfig
// ======================================================================
FTPServerConfig::FTPServerConfig() : ServerConfig()
{
    serverIp    = "127.0.0.1";
    port        = 21;
    accountFile = "ftpaccount.conf";
    logging     = true;
    logFileName = "ftp.log";
    pasvTimeout = 15;
    setTimeOut(300);
    setRootDir("./ftproot");
}

FTPServerConfig::~FTPServerConfig()
{
}

bool FTPServerConfig::setRootDir(const string& dir)
{
    string target = trimStr(dir);
    if (target.empty()) target = "./ftproot";

    if (!FtpFs::ensureDirectoryExists(target))
        return false;

    string canon = FtpFs::canonicalizePath(target);
    // Loại bỏ dấu gạch chéo cuối (trừ trường hợp gốc ổ đĩa như "C:\" hoặc "/")
    while (canon.size() > 1 && (canon.back() == '/' || canon.back() == '\\'))
    {
        if (canon.size() == 3 && canon[1] == ':') break;
        canon.pop_back();
    }
    rootDir = canon;
    return true;
}

bool FTPServerConfig::loadConfig(const string& cfgFile)
{
    ifstream f(cfgFile.c_str(), ios::in);
    if (!f.is_open())
    {
        cerr << "[Config] Khong mo duoc tep cau hinh '" << cfgFile
             << "', su dung gia tri mac dinh." << endl;
        FtpFs::ensureDirectoryExists(rootDir);
        return false;
    }

    string line;
    while (getline(f, line))
    {
        line = trimStr(line);
        if (line.empty() || line[0] == '#' || line[0] == ';')
            continue;

        string name, value;
        if (readAttribute(line, name, value))
        {
            string key = toLowerStr(trimStr(name));
            string val = trimStr(value);

            if (key == "ip" || key == "serverip" || key == "server-ip")
            {
                if (!val.empty()) serverIp = val;
            }
            else if (key == "port")
            {
                int p = atoi(val.c_str());
                if (p > 0 && p <= 65535) port = (unsigned short)p;
            }
            else if (key == "rootdir" || key == "root-dir" || key == "root")
            {
                if (!val.empty()) setRootDir(val);
            }
            else if (key == "accountfile" || key == "account-file" || key == "accounts")
            {
                if (!val.empty()) accountFile = val;
            }
            else if (key == "conn-timeout" || key == "timeout")
            {
                int t = atoi(val.c_str());
                if (t >= 0) setTimeOut(t);
            }
            else if (key == "pasv-timeout")
            {
                int t = atoi(val.c_str());
                if (t > 0) pasvTimeout = t;
            }
            else if (key == "logging")
            {
                string lv = toLowerStr(val);
                logging = (lv == "yes" || lv == "true" || lv == "1" || lv == "on");
            }
            else if (key == "logfile" || key == "log-file")
            {
                if (!val.empty()) logFileName = val;
            }
        }
    }
    f.close();
    FtpFs::ensureDirectoryExists(rootDir);
    return true;
}

bool FTPServerConfig::loadAccounts(const string& usrFile)
{
    return loadAccountsFromFile(usrFile);
}

bool FTPServerConfig::loadAccountsFromFile(const string& filename)
{
    std::lock_guard<std::mutex> lock(authMutex);

    ifstream f(filename.c_str(), ios::in);
    if (!f.is_open())
    {
        cerr << "[Config] Khong mo duoc tep tai khoan: " << filename << endl;
        return false;
    }

    accounts.clear();
    removeAllAccount();

    string rawLine;
    while (getline(f, rawLine))
    {
        string line = trimCrLf(rawLine);
        string trimmed = trimStr(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';')
            continue;

        string user, pass;
        size_t pos = line.find('=');
        if (pos == string::npos) pos = line.find(':');
        if (pos != string::npos)
        {
            user = trimStr(line.substr(0, pos));
            pass = line.substr(pos + 1);
            // Bỏ khoảng trắng hai đầu nếu không cố ý, nhưng giữ nguyên nội dung mật khẩu
            pass = trimStr(pass);
        }
        else
        {
            istringstream iss(trimmed);
            iss >> user >> pass;
        }

        if (!user.empty())
        {
            accounts[user] = pass;
            // Cập nhật đồng bộ vào accMap của lớp cơ sở ServerConfig
            removeAccount(user);
            FTPAccount* acc = new FTPAccount(user, pass);
            addAccount(acc);
        }
    }
    f.close();
    return true;
}

bool FTPServerConfig::authenticate(const string& user, const string& pass)
{
    std::lock_guard<std::mutex> lock(authMutex);
    if (user.empty()) return false;

    map<string, string>::const_iterator it = accounts.find(user);
    if (it != accounts.end())
        return (it->second == pass);

    return ServerConfig::authenticate(user, pass);
}

size_t FTPServerConfig::getAccountCount() const
{
    std::lock_guard<std::mutex> lock(authMutex);
    return accounts.size();
}

static bool splitVirtualComponents(const string& pathStr, vector<string>& stack, bool allowLeadingRoot)
{
    size_t i = 0;
    while (i < pathStr.size())
    {
        while (i < pathStr.size() && (pathStr[i] == '/' || pathStr[i] == '\\'))
            i++;
        if (i >= pathStr.size()) break;

        size_t j = i;
        while (j < pathStr.size() && pathStr[j] != '/' && pathStr[j] != '\\')
            j++;

        string seg = pathStr.substr(i, j - i);
        i = j;

        if (seg.empty() || seg == ".")
            continue;
        if (seg == "..")
        {
            // Chặn vượt ngược lên trên thư mục gốc "/" (Path Traversal)
            if (stack.empty())
                return false;
            stack.pop_back();
        }
        else
        {
            // Kiểm tra ký tự không hợp lệ cho tên tệp/thư mục trên Windows/Unix
            for (size_t k = 0; k < seg.size(); k++)
            {
                unsigned char ch = (unsigned char)seg[k];
                if (ch < 32 || ch == ':' || ch == '*' || ch == '?' || ch == '<' || ch == '>' || ch == '|')
                    return false;
            }
            stack.push_back(seg);
        }
    }
    (void)allowLeadingRoot;
    return true;
}

bool FTPServerConfig::resolveSafePath(const string& currDir, const string& arg, string& outPath) const
{
    string virt;
    return resolveSafePath(currDir, arg, outPath, virt);
}

bool FTPServerConfig::resolveSafePath(const string& currDir, const string& arg,
                                      string& outPhysicalPath, string& outVirtualPath) const
{
    // Không chấp nhận ký tự ổ đĩa Windows (C:\...) hoặc ký tự null
    if (arg.find(':') != string::npos || arg.find('\0') != string::npos)
        return false;

    vector<string> stack;
    bool isAbsolute = (!arg.empty() && (arg[0] == '/' || arg[0] == '\\'));

    if (!isAbsolute)
    {
        string base = currDir.empty() ? "/" : currDir;
        if (!splitVirtualComponents(base, stack, true))
            return false;
    }

    if (!splitVirtualComponents(arg, stack, isAbsolute))
        return false;

    // Dựng đường dẫn ảo chuẩn Unix (bắt đầu từ "/")
    if (stack.empty())
    {
        outVirtualPath = "/";
    }
    else
    {
        ostringstream vos;
        for (size_t i = 0; i < stack.size(); i++)
            vos << "/" << stack[i];
        outVirtualPath = vos.str();
    }

    // Dựng đường dẫn vật lý bên trong rootDir
#ifdef _WIN32
    const char sep = '\\';
#else
    const char sep = '/';
#endif
    string candidate = rootDir;
    for (size_t i = 0; i < stack.size(); i++)
    {
        if (!candidate.empty() && candidate.back() != '/' && candidate.back() != '\\')
            candidate += sep;
        candidate += stack[i];
    }

    string canonRoot = FtpFs::canonicalizePath(rootDir);
    while (canonRoot.size() > 1 && (canonRoot.back() == '/' || canonRoot.back() == '\\'))
    {
        if (canonRoot.size() == 3 && canonRoot[1] == ':') break;
        canonRoot.pop_back();
    }

    string canonTarget = FtpFs::canonicalizePath(candidate);
    while (canonTarget.size() > 1 && (canonTarget.back() == '/' || canonTarget.back() == '\\'))
    {
        if (canonTarget.size() == 3 && canonTarget[1] == ':') break;
        canonTarget.pop_back();
    }

    // Kiểm tra tiền tố đường dẫn vật lý (không phân biệt hoa/thường trên Windows)
#ifdef _WIN32
    string cmpRoot   = toLowerStr(canonRoot);
    string cmpTarget = toLowerStr(canonTarget);
    for (size_t i = 0; i < cmpRoot.size(); i++)   if (cmpRoot[i] == '/')   cmpRoot[i] = '\\';
    for (size_t i = 0; i < cmpTarget.size(); i++) if (cmpTarget[i] == '/') cmpTarget[i] = '\\';
#else
    const string& cmpRoot   = canonRoot;
    const string& cmpTarget = canonTarget;
#endif

    if (cmpTarget.size() < cmpRoot.size() ||
        cmpTarget.compare(0, cmpRoot.size(), cmpRoot) != 0)
    {
        return false;
    }

    // Đảm bảo khớp đúng ranh giới thư mục (ví dụ /ftproot2 không khớp /ftproot)
    if (cmpTarget.size() > cmpRoot.size())
    {
        char nextCh = cmpTarget[cmpRoot.size()];
        if (nextCh != '/' && nextCh != '\\' && cmpRoot.back() != '/' && cmpRoot.back() != '\\')
            return false;
    }

    outPhysicalPath = canonTarget;
    return true;
}
