# FTP Server v1.0 – Hướng dẫn biên dịch và sử dụng (Nhóm 11 - LTHTM)

Chương trình **FTP Server v1.0** được cài đặt bằng C++ dựa trên bộ thư viện hướng đối tượng **`ServerSocketLib`** do giảng viên cung cấp và bám sát toàn bộ bản báo cáo **`Báo cáo Phân tích và Thiết kế _FTP_Server_Nhom11.docx`** (Bảng 4.1, Bảng 4.2, Bảng 4.3 và Hình 4.1 – Hình 4.9).

---

## 1. Cấu trúc dự án

| Tệp | Nguồn | Vai trò |
|---|---|---|
| `socket.h/.cpp`, `tcpsocket.h/.cpp`, `tcpserversocket.h/.cpp` | **Thư viện `ServerSocketLib`** | Lớp bao Socket TCP (`Socket`, `TcpSocket`, `TcpServerSocket`) |
| `cli.h/.cpp` | **Thư viện `ServerSocketLib`** | Khung giao diện dòng lệnh `CmdLineInterface` |
| `serverconfig.h/.cpp`, `session.h/.cpp`, `tcpserver.h/.cpp` | **Thư viện `ServerSocketLib`** | Khung cấu hình `ServerConfig`, phiên `Session`, máy chủ đa luồng `TCPServer` |
| `ftpserverconfig.h/.cpp` | **Tự thiết kế** | Lớp `FTPServerConfig` & `FTPAccount`: đọc `ftp.conf`, `ftpaccount.conf`, xác thực đa luồng, `resolveSafePath()` chống Path Traversal |
| `ftpsession.h/.cpp` | **Tự thiết kế** | Cấu trúc `FTPSessionInfo` & lớp `FTPSession`: xử lý các lệnh `USER`, `PASS`, `PASV`, `LIST`, `CWD`, `PWD`, `MKD`, `TYPE`, `STOR`, `DELE`, `QUIT` (kèm `CDUP`, `RMD`, `RETR`, `SIZE`, `NLST`, `NOOP`, `SYST`, `FEAT`) |
| `ftpserver.h/.cpp` | **Tự thiết kế** | Lớp `FTPServer`: quản lý vòng đời (`start`, `stop`, `restart`, `getStatus`), đa luồng `startNewSession`, `readCmd`, `parseCmd`, `doCmd`, ghi `ftp.log` |
| `ftpservercli.h/.cpp` | **Tự thiết kế** | Lớp `FTPServerCLI`: giao diện quản trị cho Admin (`start`, `stop`, `restart`, `status`, `reload`, `help`, `quit`) |
| `main.cpp` | **Tự thiết kế** | Điểm vào chương trình |
| `ftp.conf` | Cấu hình | Địa chỉ IP, cổng lắng nghe (mặc định `21`), thư mục gốc `./ftproot`, timeout, tệp log |
| `ftpaccount.conf` | Tài khoản | Danh sách tài khoản `username=password` |

---

## 2. Hướng dẫn biên dịch (Build)

### Cách 1: Dòng lệnh (MinGW-w64 / GCC)
```bash
g++ -std=c++17 -Wall -o ftpserver.exe main.cpp ftpservercli.cpp ftpserver.cpp ftpsession.cpp ftpserverconfig.cpp cli.cpp tcpserver.cpp session.cpp serverconfig.cpp tcpserversocket.cpp tcpsocket.cpp socket.cpp -lws2_32
```
*(Mã nguồn tương thích đồng thời với cả `-std=c++17` và `-std=c++11`).*

Hoặc dùng `Makefile`:
```bash
mingw32-make        # Trên Windows
make                # Trên Linux
```

### Cách 2: Code::Blocks IDE
1. Mở trực tiếp tệp dự án `FtpServer.cbp` bằng Code::Blocks, hoặc tạo Project mới và thêm toàn bộ 12 tệp `.cpp`.
2. Vào *Project → Build options → Linker settings → Other linker options*: thêm `-lws2_32`.
3. Bật cờ `-std=c++17` (hoặc `-std=c++11`) rồi nhấn **Build & Run (F9)**.

---

## 3. Cấu hình & Tài khoản mặc định

- **`ftp.conf`**:
  ```ini
  ip=127.0.0.1
  port=21
  rootdir=./ftproot
  accountfile=ftpaccount.conf
  conn-timeout=300
  pasv-timeout=15
  logging=yes
  logfile=ftp.log
  ```
- **`ftpaccount.conf`** (có sẵn để kiểm thử ngay với `FtpClient`):
  - `khue` / `123456`
  - `student` / `123456`
  - `admin` / `admin123`
  - `nhom11` / `123456`

---

## 4. Hướng dẫn chạy và kiểm thử với `FtpClient`

1. **Khởi chạy `ftpserver.exe`**:
   ```text
   ftp-server> start
   server started running on port 21
   ftp-server> status
   ```
   *(Hoặc chạy trên cổng tùy chọn không cần quyền Admin: `start 2121`, hoặc chạy từ dòng lệnh: `ftpserver.exe --port 2121 --autostart`).*

2. **Mở `ftpclient.exe` ở cửa sổ thứ hai**:
   ```text
   ftp> open 127.0.0.1 21
   ftp> login khue
   Mat khau: ******
   ftp [/]> ls
   ftp [/]> mkdir baocao
   ftp [/]> cd baocao
   ftp [/baocao]> pwd
   ftp [/baocao]> put test.bin
   ftp [/baocao]> ls
   ftp [/baocao]> delete test.bin
   ftp [/baocao]> close
   ftp> quit
   ```
