all: server client

server: server.c
	gcc -Wall -Wextra -Wpedantic -g server.c -o server -lsocket -lnsl

client: client.c
	gcc -Wall -Wextra -Wpedantic -g client.c -o client -lsocket -lnsl

run: all
	./server & sleep 1; ./client; wait

clean:
	rm -f server client socket30