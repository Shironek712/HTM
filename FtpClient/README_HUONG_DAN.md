# FTP Client v1 – Hướng dẫn cài đặt từng bước (Giai đoạn 3)

Thiết kế: Chương 3 báo cáo giai đoạn 2 (Bảng 3.1–3.11). Khung code: bộ thư viện của thầy trong `SmtpClient.rar`
(`socket`, `tcpsocket`, `cli`).

## 0. Cấu trúc project

| File | Nguồn | Vai trò |
|---|---|---|
| socket.h/.cpp, tcpsocket.h/.cpp | **thư viện của thầy** (chỉ thêm `#include <cstring>` vào tcpsocket.cpp) | Socket TCP |
| cli.h/.cpp | **thư viện của thầy** (giữ nguyên) | Vòng lặp nhập lệnh |
| ftpclient.h/.cpp | **tự viết** | Lớp `FTPClient` + `FtpSocket` (logic giao thức) |
| ftpcli.h/.cpp | **tự viết** | Giao diện dòng lệnh `FTPClientCLI` |
| main.cpp | **tự viết** | Điểm vào |

**Build**
- Code::Blocks: Add 9 file `.cpp`; *Project → Build options → Linker settings → Other linker options*: `-lws2_32`; *Compiler flags*: bật C++11 (`-std=c++11`).
- Dòng lệnh: `mingw32-make` (Windows) hoặc `make` (Linux), hoặc
  `g++ -std=c++11 -o ftpclient main.cpp ftpcli.cpp ftpclient.cpp cli.cpp socket.cpp tcpsocket.cpp -lws2_32`

**Server để thử (Giai đoạn 3: "Thử nghiệm Client với Server đã có sẵn")**
- FileZilla Server (Windows): tạo user + thư mục, cho quyền ghi; hoặc
- `pip install pyftpdlib` rồi `python -m pyftpdlib -p 2121 -w -u khue -P 123456` (thư mục hiện tại là gốc FTP).

## 1. Bước 1 – Khung lớp + 4 hàm nội bộ dùng chung (chưa có chức năng nào)

Viết trong `ftpclient.cpp`, theo thứ tự (hàm sau dùng hàm trước):
1. `FtpSocket::setTimeout()` – `setsockopt SO_RCVTIMEO/SO_SNDTIMEO`.
2. `sendAll()` – bọc `TcpSocket::send()` trong try/catch (thư viện ném `SocketException`).
3. `readLine()` – đọc từng byte bằng `recv(&c,1)` đến `'\n'`, bỏ `'\r'`. TCP là luồng byte nên không được giả định 1 lần recv = 1 dòng.
4. `sendCommand(cmd)` – thêm `"\r\n"` rồi gửi.
5. `readResponse()` – đọc dòng đầu, lấy 3 chữ số. Nếu ký tự thứ 4 là `'-'` thì đọc tiếp đến dòng bắt đầu bằng `"xyz "` cùng mã.

## 2. Bước 2 – `connect()` + `login()` (UC1)
- `connect`: `controlSocket.connect()` → đặt timeout → `readResponse()` phải là **220**.
- `login`: `USER` → **331**; `PASS` → **230**; 530 = sai tài khoản/mật khẩu.
- Test: `open 127.0.0.1 2121` rồi `login`. Thử cả mật khẩu sai.

## 3. Bước 3 – PASV + `listDir()` (UC2)
- `parsePasvReply()`: lấy 6 số trong ngoặc, **cổng = p1×256 + p2**, kiểm tra 0–255.
- `openDataChannel()`: `PASV` → **227** → parse → `dataSock.connect()`.
- `listDir()`: mở kênh dữ liệu → `LIST` (**150/125**) → `recv(4096)` lặp đến khi trả 0 → **đóng dataSock** → `readResponse()` lấy **226**.
- Test: `ls`.

## 4. Bước 4 – `changeDir()` (UC3) + `updateCurrentDir()`
- `CWD` → **250**, rồi `PWD` → **257**, lấy chuỗi giữa cặp dấu `"` (hai dấu `""` liền nhau là một dấu nháy trong tên).
- Test: `cd baitap`, `pwd`, `cd /khongco` (phải báo 550 và `currentDir` không đổi).

## 5. Bước 5 – `makeDir()` (UC4) và `deleteFile()` (UC6)
- `MKD` → **257**; `DELE` → **250**. Mỗi hàm chỉ ~8 dòng.
- Test: `mkdir abc`, `mkdir abc` (550), `delete khongco.txt` (550).

## 6. Bước 6 – `uploadFile()` (UC5)
Thứ tự **bắt buộc**: mở tệp cục bộ (`ios::binary`) → `TYPE I` (**200**) → PASV → `STOR` (**150/125**) → đọc khối 4096 byte và gửi → **đóng dataSock** → đọc **226**.
Lý do đóng trước khi đọc 226: server chỉ biết hết tệp khi thấy kênh dữ liệu đóng.
- Test: tệp văn bản nhỏ, tệp nhị phân lớn (ảnh/zip), rồi so MD5 hai bên.

## 7. Bước 7 – `disconnect()`, xử lý lỗi chung (mục 3.4.2)
- `requireLogin()` ở đầu UC2–UC6. `QUIT` → **221**. `~FTPClient()` gọi `disconnect()`.
- Mất phiên (recv trả 0, timeout, mã **421**) → `sessionLost()`: đóng socket, `isLoggedIn=false`.

## 8. Bước 8 – Giao diện `FTPClientCLI`
Kế thừa `CmdLineInterface`, đăng ký lệnh bằng `addCmd(name, CLI_CAST(&FTPClientCLI::doXxx))`:
`open, login, ls|dir, cd, pwd, mkdir, put, delete, close, verbose, help, quit`.
Mật khẩu nhập bằng `_getch()` (Windows) / termios (Linux), hiện `*`.

---

## Kết quả kiểm thử đã chạy (server pyftpdlib 2.2.0, Linux, g++ 13)

| # | Tình huống | Kết quả |
|---|---|---|
| 1 | `ls` khi chưa kết nối / chưa đăng nhập | Báo chưa kết nối / chưa đăng nhập, không gửi lệnh nào |
| 2 | Đăng nhập sai mật khẩu | 530 → "Sai ten tai khoan hoac mat khau", thử lại được |
| 3 | Đăng nhập đúng, `ls` | Hiện danh sách nguyên văn, prompt hiện `ftp [/]>` |
| 4 | `mkdir docs` hai lần | Lần 2: 550 → báo lỗi |
| 5 | `cd docs`, `pwd` | `currentDir` = `/docs` (từ phản hồi 257) |
| 6 | Upload tệp ngẫu nhiên 5 000 000 byte | Thành công; **MD5 hai bên trùng** |
| 7 | Upload tệp cục bộ không tồn tại | Báo lỗi, **chưa gửi lệnh nào** (đúng luồng 2a) |
| 8 | `delete` tệp không tồn tại; `cd` thư mục không tồn tại | 550 → báo lỗi, `currentDir` giữ nguyên |
| 9 | Banner 220 và 230 nhiều dòng; PWD có `""` trong tên | Đọc đúng, `currentDir` = `/a "b"` |
| 10 | Server trả 421 rồi đóng kết nối | Phiên coi như mất ngay, lệnh sau báo "Chua ket noi" |
| 11 | Server nhận kết nối nhưng không gửi 220 | Hết thời gian chờ sau đúng 15 giây, không treo |
| 12 | `open` cổng đóng / host không tồn tại / cổng không hợp lệ | Báo lỗi, chương trình vẫn chạy |

## Điều chỉnh so với thiết kế (dùng cho mục "điều chỉnh/sửa lỗi" của báo cáo Giai đoạn 3)

| Thiết kế (Chương 3) | Cài đặt thực tế | Lý do |
|---|---|---|
| `TcpSocket` có `receive()`, `receiveLine()`, `buffer`, `isOpen()`, `send()` lặp đến hết | Dùng nguyên `TcpSocket` của thư viện (`recv`, `recvLine`, `send`); bỏ `buffer`; đọc dòng bằng `FTPClient::readLine()`; thêm cờ `connected` thay `isOpen()` | Thư viện có sẵn không có các hàm này. `recvLine` của thư viện cắt dòng ở `bufLen` nên tự đọc dòng an toàn hơn |
| `send()` lặp đến khi gửi hết | `sendAll()` gọi `send()` một lần, bọc try/catch | `send()` thư viện không trả số byte đã gửi; socket ở chế độ blocking nên gửi trọn buffer |
| "Nên đặt thời gian chờ" | Lớp `FtpSocket` kế thừa `TcpSocket`, thêm `setTimeout()` (15 s, recv/send) | `sockDesc` là `protected`. Thời gian chờ của `connect()` vẫn theo mặc định hệ điều hành |
| Thuộc tính `lastReply` | Thêm `lastError`, `verbose`, `timeoutSec` | Tách thông báo lỗi khỏi giao diện; in lệnh `C:` / phản hồi `S:` để đối chiếu với Telnet |
| UC1: USER trả 331 | Chấp nhận cả 230 sau USER | Server không đòi mật khẩu |
| Sau đăng nhập chưa có `currentDir` | Gọi `PWD` ngay sau đăng nhập (`updateCurrentDir()`) | Prompt và `pwd` cần thư mục ban đầu |
| PASV: "có thể" dùng IP kênh điều khiển | Luôn dùng IP kênh điều khiển nếu khác IP trong 227 | Server sau NAT/Docker hay trả IP nội bộ |
| 421 xử lý khi "receive trả rỗng" | Xử lý 421 ngay trong `readResponse()` | Phát hiện mất phiên sớm hơn |
| — | `signal(SIGPIPE, SIG_IGN)` trên Linux | Gửi vào socket đã đóng không làm chương trình chết |

**Lỗi trong thư viện mẫu đã gặp:** `tcpsocket.cpp` thiếu `#include <cstring>` (dùng `strlen`) – MinGW biên dịch được nhưng GCC/Linux báo lỗi.
`cli.cpp` lặp vô hạn nếu stdin kết thúc (Ctrl+Z/Ctrl+D) vì `fgets` trả NULL mà không kiểm tra – hãy thoát bằng lệnh `quit`.

**Giới hạn đã biết:** tên tệp/thư mục có khoảng trắng chưa hỗ trợ (CLI tách lệnh bằng `strtok` theo dấu cách); `LIST` hiển thị nguyên văn; chỉ chế độ Passive; chưa có download.

**Lỗi thường gặp khi chạy thật:** `ls`/`put` treo hoặc báo "Khong mo duoc kenh du lieu" → tường lửa hoặc server chưa mở dải cổng Passive. Với FileZilla Server hãy đặt *Passive mode port range* (ví dụ 50000–50100) và cho phép trong Windows Firewall.
