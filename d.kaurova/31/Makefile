all:
	gcc -Wall -Wextra -Wpedantic -g 31server.c -o server -lsocket -lnsl
	gcc -Wall -Wextra -Wpedantic -g 31client.c -o client -lsocket -lnsl
	./server &
	./client & ./client
