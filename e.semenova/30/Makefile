CC = gcc
CFLAGS = -Wall -Wextra -std=c99
LDLIBS = -lsocket -lnsl

all: server30 client

server30: server30.c common.h
	$(CC) $(CFLAGS) server30.c -o server30 $(LDLIBS)

client: client.c common.h
	$(CC) $(CFLAGS) client.c -o client $(LDLIBS)

clean:
	rm -f server30 client
