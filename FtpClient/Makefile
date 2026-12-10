# Linux / MinGW (make)   |  Windows: mingw32-make
CXX  = g++
SRCS = main.cpp ftpcli.cpp ftpclient.cpp cli.cpp socket.cpp tcpsocket.cpp
ifeq ($(OS),Windows_NT)
  LIBS = -lws2_32
  OUT  = ftpclient.exe
else
  LIBS =
  OUT  = ftpclient
endif

all:
	$(CXX) -std=c++11 -Wall -o $(OUT) $(SRCS) $(LIBS)

clean:
	rm -f ftpclient ftpclient.exe
