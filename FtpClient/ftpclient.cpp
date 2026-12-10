#include "ftpclient.h"

#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <signal.h>
#endif

#include <iostream>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <cctype>

// ======================================================================
//  FtpSocket
// ======================================================================
void FtpSocket::setTimeout(int seconds)
{
#ifdef _WIN32
    DWORD ms = (DWORD)seconds * 1000;
    setsockopt(sockDesc, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ms, sizeof(ms));
    setsockopt(sockDesc, SOL_SOCKET, SO_SNDTIMEO, (const char*)&ms, sizeof(ms));
#else
    struct timeval tv;
    tv.tv_sec  = seconds;
    tv.tv_usec = 0;
    setsockopt(sockDesc, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(sockDesc, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
}

// ======================================================================
//  FTPClient - khởi tạo / hủy
// ======================================================================
FTPClient::FTPClient()
{
    port       = 21;
    isLoggedIn = false;
    connected  = false;
    verbose    = true;
    timeoutSec = 15;
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);   // gửi vào socket đã đóng thì send() báo lỗi, không giết chương trình
#endif
}

FTPClient::~FTPClient()
{
    disconnect();
}

// ======================================================================
//  Hàm nội bộ dùng chung
// ======================================================================

// Gửi toàn bộ buffer. Thư viện send() chạy ở chế độ blocking nên gửi hết cả buffer
bool FTPClient::sendAll(TcpSocket& s, const char* data, int len)
{
    try
    {
        s.send(data, len);
        return true;
    }
    catch (SocketException& e)
    {
        lastError = string("Loi gui du lieu: ") + e.what();
        return false;
    }
}

// Đọc 1 dòng từ kênh điều khiển (bỏ CRLF). TCP là luồng byte nên phải đọc đến '\n'
bool FTPClient::readLine(string& line)
{
    line.clear();
    char c;
    try
    {
        while (true)
        {
            int n = controlSocket.recv(&c, 1);
            if (n <= 0)                 // server đóng kết nối
            {
                lastError = "Server dong ket noi";
                return false;
            }
            if (c == '\n') break;
            if (c != '\r') line += c;
            if (line.size() > 4096) break;   // dòng quá dài bất thường
        }
    }
    catch (SocketException& e)
    {
        lastError = string("Loi nhan du lieu (co the het thoi gian cho): ") + e.what();
        return false;
    }
    return true;
}

// Mất phiên: đóng kênh điều khiển, về trạng thái chưa kết nối
void FTPClient::sessionLost()
{
    connected  = false;
    isLoggedIn = false;
    controlSocket.close();
}

// Gửi 1 lệnh FTP: thêm CRLF
bool FTPClient::sendCommand(const string& cmd)
{
    if (!connected)
    {
        lastError = "Chua ket noi toi server";
        return false;
    }
    if (verbose)
    {
        // che mật khẩu khi in ra
        if (cmd.compare(0, 5, "PASS ") == 0) cout << "C: PASS ********" << endl;
        else                                 cout << "C: " << cmd << endl;
    }
    string line = cmd + "\r\n";
    if (!sendAll(controlSocket, line.c_str(), (int)line.size()))
    {
        sessionLost();
        return false;
    }
    return true;
}

// Đọc 1 phản hồi (kể cả nhiều dòng "xyz-" ... "xyz "), trả về mã 3 chữ số, -1 nếu lỗi
int FTPClient::readResponse()
{
    lastReply.clear();
    string line;

    if (!readLine(line))
    {
        sessionLost();
        return -1;
    }
    if (verbose) cout << "S: " << line << endl;
    lastReply = line;

    if (line.size() < 3 || !isdigit((unsigned char)line[0]) ||
        !isdigit((unsigned char)line[1]) || !isdigit((unsigned char)line[2]))
    {
        lastError = "Phan hoi khong hop le: " + line;
        return -1;
    }
    int code = atoi(line.substr(0, 3).c_str());

    // Phản hồi nhiều dòng: "xyz-..." đến dòng "xyz ..." cùng mã
    if (line.size() > 3 && line[3] == '-')
    {
        string endPrefix = line.substr(0, 3) + " ";
        while (true)
        {
            if (!readLine(line))
            {
                sessionLost();
                return -1;
            }
            if (verbose) cout << "S: " << line << endl;
            lastReply += "\n" + line;
            if (line.compare(0, 4, endPrefix) == 0) break;
        }
    }

    // 421: server sắp đóng kết nối điều khiển -> coi như mất phiên (mục 3.4.2)
    if (code == 421)
    {
        lastError = "Server dong phien lam viec: " + lastReply;
        sessionLost();
    }
    return code;
}

// Tách "h1,h2,h3,h4,p1,p2" trong phản hồi 227: IP = h1.h2.h3.h4, cổng = p1*256 + p2  (công thức 2.1)
bool FTPClient::parsePasvReply(const string& reply, string& ip, int& port)
{
    string inside;
    size_t l = reply.find('(');
    size_t r = (l == string::npos) ? string::npos : reply.find(')', l);
    if (l != string::npos && r != string::npos && r > l)
    {
        inside = reply.substr(l + 1, r - l - 1);
    }
    else
    {
        // một số server không dùng ngoặc: lấy từ chữ số đầu tiên sau mã 227
        size_t i = 3;
        while (i < reply.size() && !isdigit((unsigned char)reply[i])) i++;
        inside = reply.substr(i);
    }

    int h[6];
    if (sscanf(inside.c_str(), "%d,%d,%d,%d,%d,%d",
               &h[0], &h[1], &h[2], &h[3], &h[4], &h[5]) != 6)
        return false;
    for (int i = 0; i < 6; i++)
        if (h[i] < 0 || h[i] > 255) return false;

    ostringstream os;
    os << h[0] << "." << h[1] << "." << h[2] << "." << h[3];
    ip   = os.str();
    port = h[4] * 256 + h[5];
    return port > 0;
}

// PASV -> 227 -> parse -> kết nối kênh dữ liệu
bool FTPClient::openDataChannel(FtpSocket& dataSock)
{
    if (!sendCommand("PASV")) return false;
    int code = readResponse();
    if (code != 227)
    {
        if (code != -1) lastError = "Lenh PASV that bai: " + lastReply;
        return false;
    }

    string ip;
    int dataPort;
    if (!parsePasvReply(lastReply, ip, dataPort))
    {
        lastError = "Khong doc duoc dia chi/cong trong phan hoi 227: " + lastReply;
        return false;
    }

    try
    {
        // Server sau NAT hay trả IP nội bộ -> dùng luôn địa chỉ của kênh điều khiển
        string ctrlIp = controlSocket.getRemoteAddress();
        if (ip != ctrlIp)
        {
            if (verbose) cout << "(IP trong 227 la " << ip << ", dung dia chi kenh dieu khien " << ctrlIp << ")" << endl;
            ip = ctrlIp;
        }
        dataSock.connect(ip, (unsigned short)dataPort);
    }
    catch (SocketException& e)
    {
        lastError = string("Khong mo duoc kenh du lieu: ") + e.what();
        dataSock.close();
        return false;
    }
    dataSock.setTimeout(timeoutSec);
    return true;
}

bool FTPClient::requireLogin()
{
    if (!connected)
    {
        lastError = "Chua ket noi toi server";
        return false;
    }
    if (!isLoggedIn)
    {
        lastError = "Chua dang nhap";
        return false;
    }
    return true;
}

// Gửi PWD, lấy đường dẫn giữa cặp dấu nháy kép của phản hồi 257 gán cho currentDir
bool FTPClient::updateCurrentDir()
{
    if (!sendCommand("PWD")) return false;
    int code = readResponse();
    if (code != 257)
    {
        if (code != -1) lastError = "Lenh PWD that bai: " + lastReply;
        return false;
    }
    size_t a = lastReply.find('"');
    if (a == string::npos)
    {
        lastError = "Khong doc duoc duong dan trong phan hoi 257";
        return false;
    }
    string dir;
    for (size_t i = a + 1; i < lastReply.size(); i++)
    {
        if (lastReply[i] == '"')
        {
            if (i + 1 < lastReply.size() && lastReply[i + 1] == '"')   // "" = một dấu nháy trong tên
            {
                dir += '"';
                i++;
            }
            else break;
        }
        else dir += lastReply[i];
    }
    currentDir = dir;
    return true;
}

// ======================================================================
//  Các chức năng
// ======================================================================

// Mở kênh điều khiển và đọc lời chào 220
bool FTPClient::connect(const string& h, int p)
{
    if (connected)
    {
        lastError = "Da ket noi roi, hay dong ket noi truoc";
        return false;
    }
    host = h;
    port = p;
    try
    {
        controlSocket.connect(host, (unsigned short)port);
    }
    catch (SocketException& e)
    {
        lastError = string("Khong ket noi duoc: ") + e.what();
        controlSocket.close();      // socket hỏng sau khi connect lỗi -> lần sau tạo socket mới
        return false;
    }
    connected  = true;
    isLoggedIn = false;
    currentDir.clear();
    controlSocket.setTimeout(timeoutSec);

    int code = readResponse();
    if (code != 220)
    {
        if (connected) lastError = "Khong nhan duoc loi chao 220: " + lastReply;
        sessionLost();
        return false;
    }
    return true;
}

// UC1: USER -> 331, PASS -> 230
bool FTPClient::login(const string& user, const string& pass)
{
    if (!connected)
    {
        lastError = "Chua ket noi toi server";
        return false;
    }
    isLoggedIn = false;

    if (!sendCommand("USER " + user)) return false;
    int code = readResponse();
    if (code == -1) return false;
    if (code == 230)                       // server không đòi mật khẩu
    {
        isLoggedIn = true;
        updateCurrentDir();
        return true;
    }
    if (code != 331)
    {
        lastError = "Server tu choi USER: " + lastReply;
        return false;
    }

    if (!sendCommand("PASS " + pass)) return false;
    code = readResponse();
    if (code == 230)
    {
        isLoggedIn = true;
        updateCurrentDir();
        return true;
    }
    if (code == 530) lastError = "Sai ten tai khoan hoac mat khau";
    else if (code != -1) lastError = "Lenh PASS that bai: " + lastReply;
    return false;
}

// UC2: PASV -> LIST -> nhận đến hết dữ liệu -> 226
bool FTPClient::listDir(vector<string>& entries)
{
    entries.clear();
    if (!requireLogin()) return false;

    FtpSocket dataSock;
    if (!openDataChannel(dataSock)) return false;

    if (!sendCommand("LIST")) return false;
    int code = readResponse();
    if (code != 150 && code != 125)
    {
        if (code != -1) lastError = "Lenh LIST that bai: " + lastReply;
        dataSock.close();
        return false;
    }

    string data;
    char buf[4096];
    bool ok = true;
    try
    {
        while (true)
        {
            int n = dataSock.recv(buf, sizeof(buf));
            if (n <= 0) break;                 // server đóng kênh dữ liệu = hết danh sách
            data.append(buf, n);
        }
    }
    catch (SocketException& e)
    {
        lastError = string("Loi nhan danh sach: ") + e.what();
        ok = false;
    }
    dataSock.close();                          // đóng kênh dữ liệu trước khi đọc 226

    code = readResponse();
    if (!ok) return false;
    if (code != 226 && code != 250)
    {
        if (code != -1) lastError = "Truyen danh sach khong hoan tat: " + lastReply;
        return false;
    }

    // tách theo dòng
    string line;
    for (size_t i = 0; i < data.size(); i++)
    {
        if (data[i] == '\n')
        {
            entries.push_back(line);
            line.clear();
        }
        else if (data[i] != '\r') line += data[i];
    }
    if (!line.empty()) entries.push_back(line);
    return true;
}

// UC3: CWD -> 250, rồi PWD -> 257 để cập nhật currentDir
bool FTPClient::changeDir(const string& path)
{
    if (!requireLogin()) return false;
    if (!sendCommand("CWD " + path)) return false;
    int code = readResponse();
    if (code != 250)
    {
        if (code != -1) lastError = "Khong chuyen duoc thu muc: " + lastReply;
        return false;               // currentDir giữ nguyên
    }
    return updateCurrentDir();
}

// UC4: MKD -> 257
bool FTPClient::makeDir(const string& dirName)
{
    if (!requireLogin()) return false;
    if (!sendCommand("MKD " + dirName)) return false;
    int code = readResponse();
    if (code != 257)
    {
        if (code != -1) lastError = "Khong tao duoc thu muc: " + lastReply;
        return false;
    }
    return true;
}

// UC5: mở tệp -> TYPE I -> PASV -> STOR -> gửi nội dung -> đóng kênh dữ liệu -> 226
bool FTPClient::uploadFile(const string& localPath, const string& remoteName)
{
    if (!requireLogin()) return false;

    // mở tệp cục bộ TRƯỚC khi gửi bất kỳ lệnh nào
    ifstream f(localPath.c_str(), ios::binary);
    if (!f.is_open())
    {
        lastError = "Khong mo duoc tep cuc bo: " + localPath;
        return false;
    }

    if (!sendCommand("TYPE I")) return false;
    int code = readResponse();
    if (code != 200)
    {
        if (code != -1) lastError = "Lenh TYPE I that bai: " + lastReply;
        return false;
    }

    FtpSocket dataSock;
    if (!openDataChannel(dataSock)) return false;

    if (!sendCommand("STOR " + remoteName)) return false;
    code = readResponse();
    if (code != 150 && code != 125)
    {
        if (code != -1) lastError = "Lenh STOR that bai: " + lastReply;
        dataSock.close();
        return false;
    }

    char buf[4096];
    bool ok = true;
    long long total = 0;
    while (f)
    {
        f.read(buf, sizeof(buf));
        streamsize n = f.gcount();
        if (n > 0)
        {
            if (!sendAll(dataSock, buf, (int)n))
            {
                ok = false;
                break;
            }
            total += n;
        }
    }
    if (ok && f.bad())
    {
        lastError = "Loi doc tep cuc bo";
        ok = false;
    }
    dataSock.close();               // server chỉ biết hết tệp khi thấy kênh dữ liệu đóng

    code = readResponse();          // 226 (hoặc 426/451 nếu lỗi)
    if (!ok) return false;
    if (code != 226 && code != 250)
    {
        if (code != -1) lastError = "Upload khong hoan tat: " + lastReply;
        return false;
    }
    if (verbose) cout << "(Da gui " << total << " byte)" << endl;
    return true;
}

// UC6: DELE -> 250
bool FTPClient::deleteFile(const string& fileName)
{
    if (!requireLogin()) return false;
    if (!sendCommand("DELE " + fileName)) return false;
    int code = readResponse();
    if (code != 250)
    {
        if (code != -1) lastError = "Khong xoa duoc tep: " + lastReply;
        return false;
    }
    return true;
}

// QUIT -> 221, đóng kênh điều khiển
void FTPClient::disconnect()
{
    if (connected)
    {
        if (sendCommand("QUIT")) readResponse();
        controlSocket.close();
    }
    connected  = false;
    isLoggedIn = false;
    currentDir.clear();
}
