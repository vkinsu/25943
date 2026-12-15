all:
	gcc -Wall -Wextra -Wpedantic -g 32server.c -o server -lsocket -lnsl
	gcc -Wall -Wextra -Wpedantic -g 32client.c -o client -lsocket -lnsl
	./server &
	./client & ./client
