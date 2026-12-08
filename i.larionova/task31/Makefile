CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -pedantic
LDFLAGS = -lsocket -lnsl
SERVER = server
CLIENT = client

.PHONY: all clean

all: $(SERVER) $(CLIENT)

$(SERVER): server.c
	$(CC) $(CFLAGS) server.c -o $(SERVER) $(LDFLAGS)

$(CLIENT): client.c
	$(CC) $(CFLAGS) client.c -o $(CLIENT) $(LDFLAGS)

clean:
	rm -f $(SERVER) $(CLIENT)
	