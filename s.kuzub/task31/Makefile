CC = gcc
CFLAGS = -std=gnu99 -Wall -Wextra -g
LDLIBS = -lsocket -lnsl

all: server client

server: server.o socket_io.o
	$(CC) $(LDFLAGS) -o $@ server.o socket_io.o $(LDLIBS)

client: client.o socket_io.o
	$(CC) $(LDFLAGS) -o $@ client.o socket_io.o $(LDLIBS)

server.o client.o socket_io.o: socket_io.h

clean:
	rm -f server client *.o

.PHONY: all clean
