CC = gcc
CFLAGS = -Wall -Wextra -std=c99
LDLIBS = -lsocket -lnsl

all: server32 client

server32: server32.c common.h
	$(CC) $(CFLAGS) server32.c -o server32 $(LDLIBS)

client: client.c common.h
	$(CC) $(CFLAGS) client.c -o client $(LDLIBS)

test: all
	./server32 --test

clean:
	rm -f server32 client
