#include "socket_io.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc > 2) {
    fprintf(stderr, "Usage: %s [SOCKET_PATH]\n", argv[0]);
    return 1;
  }

  const char *path = argc == 2 ? argv[1] : DEFAULT_SOCKET_PATH;

  int listener = start_server(path, MAX_CLIENTS);
  if (listener == -1 || add_socket_flags(listener, O_NONBLOCK) == -1)
    return 1;

  struct pollfd fds[MAX_CLIENTS + 1];
  fds[0] = (struct pollfd){listener, POLLIN, 0};
  for (int i = 1; i <= MAX_CLIENTS; i++)
    fds[i] = (struct pollfd){-1, POLLIN, 0};

  char buf[BUFFER_SIZE];
  for (;;) {
    if (poll(fds, MAX_CLIENTS + 1, -1) == -1) {
      if (errno == EINTR)
        continue;
      perror("poll");
      return 1;
    }

    for (int i = 1; i <= MAX_CLIENTS; i++) {
      if (fds[i].fd == -1 || fds[i].revents == 0)
        continue;

      ssize_t n = read_chunk(fds[i].fd, buf, sizeof(buf));
      if (n > 0) {
        if (print_uppercase(buf, (size_t)n) == -1)
          return 1;
        continue;
      }
      if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK))
        continue;
      if (n == -1)
        perror("read socket");
      close(fds[i].fd);
      fds[i].fd = -1;
    }

    if (fds[0].revents == 0)
      continue;

    int client = accept_client(listener);
    if (client == -1) {
      if (errno == EAGAIN || errno == EWOULDBLOCK)
        continue;
      perror("accept");
      return 1;
    }

    int i = 1;
    while (i <= MAX_CLIENTS && fds[i].fd != -1)
      i++;
    if (i > MAX_CLIENTS) {
      fputs("Too many clients\n", stderr);
      close(client);
    } else if (add_socket_flags(client, O_NONBLOCK) == -1) {
      close(client);
    } else {
      fds[i].fd = client;
    }
  }
}
