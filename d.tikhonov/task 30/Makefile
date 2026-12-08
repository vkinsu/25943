all:
	if [ "`uname -s`" = "SunOS" ]; then LIBS="-lsocket -lnsl"; else LIBS=""; fi; \
	gcc task30_server.c -o lab30_server -Wall -Wextra -Wpedantic -g $$LIBS
	if [ "`uname -s`" = "SunOS" ]; then LIBS="-lsocket -lnsl"; else LIBS=""; fi; \
	gcc task30_client.c -o lab30_client -Wall -Wextra -Wpedantic -g $$LIBS
	./lab30_server & pid=$$!; sleep 1; \
	./lab30_client "hello from client 30"; \
	kill $$pid 2>/dev/null; wait

clean:
	rm -rf lab30_server lab30_client lab30_server.dSYM lab30_client.dSYM /tmp/uds_30_d.tikhonov_upper.sock
