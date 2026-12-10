# Linux / MinGW (make)   |  Windows: mingw32-make
CXX  = g++
SRCS = main.cpp ftpservercli.cpp ftpserver.cpp ftpsession.cpp ftpserverconfig.cpp \
       cli.cpp tcpserver.cpp session.cpp serverconfig.cpp tcpserversocket.cpp tcpsocket.cpp socket.cpp

ifeq ($(OS),Windows_NT)
  LIBS = -lws2_32
  OUT  = ftpserver.exe
else
  LIBS = -pthread
  OUT  = ftpserver
endif

all:
	$(CXX) -std=c++17 -Wall -o $(OUT) $(SRCS) $(LIBS)

clean:
	rm -f ftpserver ftpserver.exe
