
LIBS = -lsocket -lnsl

CC = gcc
CFLAGS = -Wall -pedantic -Wextra

all: server client

server: server.c
	$(CC) server.c -o server $(CFLAGS) $(LIBS)

client: client.c
	$(CC) client.c -o client $(CFLAGS) $(LIBS)

clean:
	rm -f server client

run: all
	sh run.sh

.PHONY: all clean run
