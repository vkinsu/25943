all:
	if [ "`uname -s`" = "SunOS" ]; then LIBS="-lsocket -lnsl"; else LIBS=""; fi; \
	gcc task32_server.c -o lab32_server -Wall -Wextra -Wpedantic -g $$LIBS
	if [ "`uname -s`" = "SunOS" ]; then LIBS="-lsocket -lnsl"; else LIBS=""; fi; \
	gcc task32_client.c -o lab32_client -Wall -Wextra -Wpedantic -g $$LIBS
	./lab32_server & pid=$$!; sleep 1; \
	./lab32_client "client one"; ./lab32_client "client two"; \
	kill $$pid 2>/dev/null; wait

clean:
	rm -rf lab32_server lab32_client lab32_server.dSYM lab32_client.dSYM /tmp/uds_32_d.tikhonov_upper.sock
