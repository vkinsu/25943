all: server client

.PHONY: all clean run

server: server.c
	gcc server.c -o server -Wall -pedantic -Wextra -lsocket -lnsl

client: client.c
	gcc client.c -o client -Wall -pedantic -Wextra -lsocket -lnsl


clean:
	rm -f server client

run: all
	./server & sleep 0.3; ./client; wait
