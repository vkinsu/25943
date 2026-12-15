CC = gcc
CFLAGS = -Wall -Wextra -std=c99

all: server client

server: server.c
	libs=""; \
	if [ "$$(uname -s)" = "SunOS" ]; then libs="-lsocket -lnsl"; fi; \
	$(CC) $(CFLAGS) server.c -o server $$libs

client: client.c
	libs=""; \
	if [ "$$(uname -s)" = "SunOS" ]; then libs="-lsocket -lnsl"; fi; \
	$(CC) $(CFLAGS) client.c -o client $$libs

clean:
	rm -f server client task32.sock