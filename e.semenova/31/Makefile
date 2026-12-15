CC = gcc
CFLAGS = -Wall -Wextra -std=c99
LDLIBS = -lsocket -lnsl

all: server31 client

server31: server31.c common.h
	$(CC) $(CFLAGS) server31.c -o server31 $(LDLIBS)

client: client.c common.h
	$(CC) $(CFLAGS) client.c -o client $(LDLIBS)

test: all
	./server31 --test

clean:
	rm -f server31 client
