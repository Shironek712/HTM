#include "ftpserver.h"

#include <iostream>
#include <sstream>
#include <chrono>
#include <ctime>
#include <cstdio>
#include <cctype>
#include <cstring>

#ifndef _WIN32
#include <signal.h>
#endif

using namespace std;

const char FTP_GREETING[] = "220 FTP Server v1.0 Service ready\r\n";

// ======================================================================
//  Khởi tạo & Hủy FTPServer
// ======================================================================
FTPServer::FTPServer(unsigned short defaultPort, const string& confFile)
    : TCPServer(defaultPort),
      confFileName(confFile),
      portOverridden(false),
      sessionCount(0)
{
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);
#endif
    conf = new FTPServerConfig();
    getServerConfig()->setPort(defaultPort);
    initCmd();
}

FTPServer::~FTPServer()
{
    if (isRunning())
        stop();

    if (logStream.is_open())
        logStream.close();

    delete conf;
    conf = NULL;
}

// ======================================================================
//  Đăng ký bảng ánh xạ lệnh FTP -> phương thức của FTPSession (UC6.1–6.9)
// ======================================================================
void FTPServer::initCmd()
{
    numCmd = 0;
    addCmd(FTP_CMD_USER, FUNC_CAST(&FTPSession::doUser));
    addCmd(FTP_CMD_PASS, FUNC_CAST(&FTPSession::doPass));
    addCmd(FTP_CMD_PASV, FUNC_CAST(&FTPSession::doPasv));
    addCmd(FTP_CMD_LIST, FUNC_CAST(&FTPSession::doList));
    addCmd(FTP_CMD_NLST, FUNC_CAST(&FTPSession::doNlst));
    addCmd(FTP_CMD_CWD,  FUNC_CAST(&FTPSession::doCwd));
    addCmd(FTP_CMD_XCWD, FUNC_CAST(&FTPSession::doCwd));
    addCmd(FTP_CMD_CDUP, FUNC_CAST(&FTPSession::doCdup));
    addCmd(FTP_CMD_PWD,  FUNC_CAST(&FTPSession::doPwd));
    addCmd(FTP_CMD_XPWD, FUNC_CAST(&FTPSession::doPwd));
    addCmd(FTP_CMD_MKD,  FUNC_CAST(&FTPSession::doMkd));
    addCmd(FTP_CMD_XMKD, FUNC_CAST(&FTPSession::doMkd));
    addCmd(FTP_CMD_RMD,  FUNC_CAST(&FTPSession::doRmd));
    addCmd(FTP_CMD_XRMD, FUNC_CAST(&FTPSession::doRmd));
    addCmd(FTP_CMD_TYPE, FUNC_CAST(&FTPSession::doType));
    addCmd(FTP_CMD_STOR, FUNC_CAST(&FTPSession::doStor));
    addCmd(FTP_CMD_RETR, FUNC_CAST(&FTPSession::doRetr));
    addCmd(FTP_CMD_SIZE, FUNC_CAST(&FTPSession::doSize));
    addCmd(FTP_CMD_DELE, FUNC_CAST(&FTPSession::doDele));
    addCmd(FTP_CMD_QUIT, FUNC_CAST(&FTPSession::doQuit));
    addCmd(FTP_CMD_NOOP, FUNC_CAST(&FTPSession::doNoop));
    addCmd(FTP_CMD_SYST, FUNC_CAST(&FTPSession::doSyst));
    addCmd(FTP_CMD_FEAT, FUNC_CAST(&FTPSession::doFeat));
}

// ======================================================================
//  Nạp tệp cấu hình và danh sách tài khoản
// ======================================================================
bool FTPServer::loadServerConfig(const string& cfgFile)
{
    FTPServerConfig* ftpConf = getServerConfig();
    if (!ftpConf) return false;

    bool cfgOk = ftpConf->loadConfig(cfgFile);
    if (!portOverridden)
        this->port = ftpConf->getPort();
    else
        ftpConf->setPort(this->port);

    this->logging     = ftpConf->getLogging();
    this->logFileName = ftpConf->getLogFileName();

    if (this->logging && !this->logFileName.empty())
    {
        std::lock_guard<std::mutex> lock(logMutex);
        if (logStream.is_open())
            logStream.close();
        logStream.open(this->logFileName.c_str(), ios::out | ios::app);
    }
    return cfgOk;
}

bool FTPServer::configServer()
{
    FTPServerConfig* ftpConf = getServerConfig();
    if (!ftpConf) return false;

    loadServerConfig(confFileName);
    ftpConf->loadAccounts(ftpConf->getAccountFile());
    return true;
}

// ======================================================================
//  UC1 – UC4: Start / Stop / Restart / Status
// ======================================================================
bool FTPServer::start()
{
    if (isRunning())
        return true;

    configServer();
    if (TCPServer::start())
    {
        ostringstream oss;
        oss << "[" << currentTimestamp() << "] FTP Server started listening on port "
            << this->port << " (rootDir=" << getServerConfig()->getRootDir() << ")\n";
        writeLog(oss.str());
        return true;
    }
    return false;
}

bool FTPServer::start(unsigned short customPort)
{
    this->port = customPort;
    this->portOverridden = true;
    getServerConfig()->setPort(customPort);
    return start();
}

void FTPServer::stop()
{
    bool wasRunning = isRunning();
    TCPServer::stop();

    // Đóng tất cả các phiên Client đang kết nối để giải phóng các luồng đang chờ recv/accept
    {
        std::lock_guard<std::mutex> lock(sessionMutex);
        for (std::set<FTPSession*>::iterator it = activeSessions.begin();
             it != activeSessions.end(); ++it)
        {
            if (*it != NULL)
                (*it)->closeSessionSockets();
        }
    }

    // Chờ tối đa 2 giây để các luồng phiên thu hồi hoàn tất
    {
        std::unique_lock<std::mutex> lock(sessionMutex);
        sessionCv.wait_for(lock, std::chrono::milliseconds(2000),
                           [this]() { return activeSessions.empty(); });
    }

    if (wasRunning)
    {
        ostringstream oss;
        oss << "[" << currentTimestamp() << "] FTP Server stopped.\n";
        writeLog(oss.str());
    }
}

bool FTPServer::restart()
{
    if (isRunning())
        stop();
    return start();
}

string FTPServer::getStatus() const
{
    const FTPServerConfig* ftpConf = getServerConfig();
    ostringstream oss;
    oss << "=== Trang thai FTP Server v1.0 ===" << endl;
    oss << "  Trang thai     : " << (running ? "RUNNING (Dang hoat dong)" : "STOPPED (Da dung)") << endl;
    oss << "  Dia chi IP     : " << (ftpConf ? ftpConf->getServerIp() : "127.0.0.1") << endl;
    oss << "  Cong lang nghe : " << port << endl;
    oss << "  Thu muc goc    : " << (ftpConf ? ftpConf->getRootDir() : "./ftproot") << endl;
    oss << "  So tai khoan   : " << (ftpConf ? ftpConf->getAccountCount() : 0) << endl;
    oss << "  Phien hien tai : " << sessionCount.load() << " client" << endl;
    oss << "  Ghi log        : " << (logging ? ("Bat (" + logFileName + ")") : "Tat");
    return oss.str();
}

// ======================================================================
//  UC6: Đọc dòng lệnh, phân tích cú pháp và thực thi phiên đa luồng (UC5)
// ======================================================================
int FTPServer::readCmd(TcpSocket& slave, string& cmdBuf)
{
    cmdBuf.clear();
    char chunk[1024];
    try
    {
        while (true)
        {
            int n = slave.recvLine(chunk, sizeof(chunk));
            if (n == 0)
            {
                // Client đóng kết nối điều khiển
                return 0;
            }
            if (n == -2)
            {
                // Quá thời gian chờ không hoạt động (timeout)
                return -2;
            }
            if (n < 0)
            {
                return -1;
            }

            cmdBuf.append(chunk, n);
            if (!cmdBuf.empty() && cmdBuf.back() == '\n')
                break;
            if (cmdBuf.size() >= 4096)
                break;
        }
    }
    catch (SocketException&)
    {
        return -1;
    }

    // Cắt bỏ cặp ký tự kết thúc dòng \r\n
    while (!cmdBuf.empty() && (cmdBuf.back() == '\r' || cmdBuf.back() == '\n'))
        cmdBuf.pop_back();

    return 1;
}

uint8_t FTPServer::parseCmd(const string& cmdBuf, string cmd_argv[], int& cmd_argc)
{
    cmd_argc = 0;

    // Bỏ khoảng trắng đầu dòng (nếu có)
    size_t start = 0;
    while (start < cmdBuf.size() && (cmdBuf[start] == ' ' || cmdBuf[start] == '\t'))
        start++;

    if (start >= cmdBuf.size())
        return SERVER_CMD_UNKNOWN;

    // Tách tên lệnh đầu tiên và chuẩn hóa sang chữ in hoa
    size_t sp = start;
    while (sp < cmdBuf.size() && cmdBuf[sp] != ' ' && cmdBuf[sp] != '\t')
        sp++;

    string verb = cmdBuf.substr(start, sp - start);
    for (size_t i = 0; i < verb.size(); i++)
        verb[i] = (char)toupper((unsigned char)verb[i]);

    cmd_argv[0] = verb;
    cmd_argc    = 1;

    // Phần còn lại sau khoảng trắng phân cách là tham số của lệnh FTP
    if (sp < cmdBuf.size())
    {
        size_t argPos = sp + 1;
        // Với các lệnh khác PASS, bỏ khoảng trắng thừa trước tham số (hỗ trợ gõ tay qua Telnet)
        if (verb != FTP_CMD_PASS)
        {
            while (argPos < cmdBuf.size() && (cmdBuf[argPos] == ' ' || cmdBuf[argPos] == '\t'))
                argPos++;
        }

        string arg = (argPos <= cmdBuf.size()) ? cmdBuf.substr(argPos) : "";
        if (verb != FTP_CMD_PASS)
        {
            while (!arg.empty() && (arg.back() == ' ' || arg.back() == '\t'))
                arg.pop_back();
        }

        if (!arg.empty() || verb == FTP_CMD_PASS)
        {
            cmd_argv[1] = arg;
            cmd_argc    = 2;
        }
    }

    for (unsigned short i = 0; i < this->numCmd; i++)
    {
        if (verb == cmdNameList[i])
            return (uint8_t)i;
    }
    return SERVER_CMD_UNKNOWN;
}

void FTPServer::startNewSession(TcpSocket slave)
{
    FTPServerConfig* ftpConf = getServerConfig();
    FTPSession session(slave, ftpConf);

    // Đăng ký phiên vào danh sách phiên đang hoạt động (an toàn đa luồng)
    {
        std::lock_guard<std::mutex> lock(sessionMutex);
        activeSessions.insert(&session);
        sessionCount++;
    }

    string remoteIp = "unknown";
    unsigned short remotePort = 0;
    try
    {
        remoteIp   = slave.getRemoteAddress();
        remotePort = slave.getRemotePort();
    }
    catch (SocketException&)
    {
    }

    if (logging)
    {
        ostringstream oss;
        oss << "[" << currentTimestamp() << "] Session opened from "
            << remoteIp << ":" << remotePort
            << " (active=" << sessionCount.load() << ")\n"
            << "  S -> " << FTP_GREETING;
        writeLog(oss.str());
    }

    try
    {
        // Gửi bản tin chào 220 ngay khi mở phiên điều khiển
        slave.send(FTP_GREETING);

        string cmdBuf;
        string cmdArgv[SERVER_CMD_ARG_NUM];
        int    cmdArgc = 0;

        while (running && !session.isQuit())
        {
            int status = readCmd(slave, cmdBuf);
            if (status == 0 || status == -1)
            {
                break;
            }
            if (status == -2)
            {
                // Hết thời gian chờ kết nối điều khiển -> trả mã 421 theo chuẩn RFC 959
                try { slave.send("421 Timeout, closing control connection\r\n"); }
                catch (SocketException&) {}
                break;
            }

            if (cmdBuf.empty())
                continue;

            uint8_t cmdId = parseCmd(cmdBuf, cmdArgv, cmdArgc);

            if (logging)
            {
                ostringstream oss;
                string loggedCmd = cmdBuf;
                if (cmdArgc >= 1 && cmdArgv[0] == FTP_CMD_PASS)
                    loggedCmd = "PASS ********";
                oss << "[" << currentTimestamp() << "] [" << remoteIp << ":" << remotePort
                    << "] C -> " << loggedCmd << "\n";
                writeLog(oss.str());
            }

            doCmd(&session, cmdId, cmdArgv, cmdArgc);

            if (logging && !session.getResponse().empty())
            {
                ostringstream oss;
                oss << "[" << currentTimestamp() << "] [" << remoteIp << ":" << remotePort
                    << "] S -> " << session.getResponse();
                writeLog(oss.str());
            }
        }
    }
    catch (SocketException& e)
    {
        if (running)
            cerr << "[Session] Loi ket noi: " << e.what() << endl;
    }

    session.closeSessionSockets();

    // Hủy đăng ký phiên và thông báo nếu Server đang chờ dừng
    {
        std::lock_guard<std::mutex> lock(sessionMutex);
        activeSessions.erase(&session);
        sessionCount--;
    }
    sessionCv.notify_all();

    if (logging)
    {
        ostringstream oss;
        oss << "[" << currentTimestamp() << "] Session closed from "
            << remoteIp << ":" << remotePort
            << " (active=" << sessionCount.load() << ")\n";
        writeLog(oss.str());
    }
}

// ======================================================================
//  Ghi nhật ký hoạt động đa luồng
// ======================================================================
string FTPServer::currentTimestamp()
{
    time_t now = time(NULL);
    struct tm tmVal;
#ifdef _WIN32
    if (localtime_s(&tmVal, &now) != 0)
        return "0000-00-00 00:00:00";
#else
    if (localtime_r(&now, &tmVal) == NULL)
        return "0000-00-00 00:00:00";
#endif
    char buf[32];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
             tmVal.tm_year + 1900, tmVal.tm_mon + 1, tmVal.tm_mday,
             tmVal.tm_hour, tmVal.tm_min, tmVal.tm_sec);
    return string(buf);
}

void FTPServer::writeLog(const string& msg)
{
    if (!logging) return;
    std::lock_guard<std::mutex> lock(logMutex);
    if (logStream.is_open())
    {
        logStream << msg;
        logStream.flush();
    }
}
