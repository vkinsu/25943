#include "socket_io.h"

#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc > 2) {
    fprintf(stderr, "Usage: %s [SOCKET_PATH]\n", argv[0]);
    return 1;
  }

  const char *path = argc == 2 ? argv[1] : DEFAULT_SOCKET_PATH;

  int listener = start_server(path, 1);
  if (listener == -1)
    return 1;

  int client = accept_client(listener);
  if (client == -1)
    perror("accept");
  close(listener);
  if (client == -1)
    return 1;

  char buf[BUFFER_SIZE];
  ssize_t n;
  while ((n = read_chunk(client, buf, sizeof(buf))) > 0) {
    if (print_uppercase(buf, (size_t)n) == -1) {
      close(client);
      return 1;
    }
  }
  if (n == -1)
    perror("read socket");
  close(client);
  return n == -1;
}
