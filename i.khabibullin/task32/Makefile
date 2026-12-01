# сборка для solaris и linux
#
# на Solaris функциям сокетов нужны -lsocket -lnsl, плюс -lrt,
# на Linux таких библиотек нет.
#
# по умолчанию подставляем флаги Solaris; для сборки на Linux запускайте:
#   make LIBS=
#
# (Solaris make не понимает GNU-конструкций ifeq/$(shell), поэтому
#  выбор библиотек вынесен в переменную LIBS, а не в условия)

LIBS = -lsocket -lnsl -lrt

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
