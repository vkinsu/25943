all:
	gcc -Wall -Wextra -Wpedantic -g 30server.c -o server -lsocket -lnsl
	gcc -Wall -Wextra -Wpedantic -g 30client.c -o client -lsocket -lnsl
	./server &
	./client "blahblahblah"
