CXX      := g++
CXXFLAGS := -std=c++11 -Wall -Wextra -g -O2
MYSQL_INC := /usr/include/mysql

all: server client

server: server.cpp server.h
	$(CXX) $(CXXFLAGS) -I$(MYSQL_INC) server.cpp -o $@ -lmysqlclient -ljsoncpp -lpthread

client: client.cpp client.h
	$(CXX) $(CXXFLAGS) client.cpp -o $@ -ljsoncpp

.PHONY: all clean
clean:
	rm -f server client
