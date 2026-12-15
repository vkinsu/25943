all:
	if [ "`uname -s`" = "SunOS" ]; then LIBS="-lsocket -lnsl"; else LIBS=""; fi; \
	gcc task31_server.c -o lab31_server -Wall -Wextra -Wpedantic -g $$LIBS
	if [ "`uname -s`" = "SunOS" ]; then LIBS="-lsocket -lnsl"; else LIBS=""; fi; \
	gcc task31_client.c -o lab31_client -Wall -Wextra -Wpedantic -g $$LIBS
	./lab31_server & pid=$$!; sleep 1; \
	./lab31_client "client one"; ./lab31_client "client two"; \
	kill $$pid 2>/dev/null; wait

clean:
	rm -rf lab31_server lab31_client lab31_server.dSYM lab31_client.dSYM /tmp/uds_31_d.tikhonov_upper.sock
