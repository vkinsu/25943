#include "socket_io.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <sys/file.h>
#include <unistd.h>

#ifndef FASYNC
#define FASYNC O_ASYNC
#endif

static int enable_sigio(int fd) {
  if (fcntl(fd, F_SETOWN, getpid()) == -1) {
    perror("fcntl F_SETOWN");
    return -1;
  }
  return add_socket_flags(fd, O_NONBLOCK | FASYNC);
}

int main(int argc, char **argv) {
  if (argc > 2) {
    fprintf(stderr, "Usage: %s [SOCKET_PATH]\n", argv[0]);
    return 1;
  }

  const char *path = argc == 2 ? argv[1] : DEFAULT_SOCKET_PATH;

  sigset_t signals;
  sigemptyset(&signals);
  sigaddset(&signals, SIGIO);
  if (sigprocmask(SIG_BLOCK, &signals, NULL) == -1) {
    perror("sigprocmask");
    return 1;
  }

  int listener = start_server(path, MAX_CLIENTS);
  if (listener == -1 || enable_sigio(listener) == -1)
    return 1;

  int clients[MAX_CLIENTS];
  for (int i = 0; i < MAX_CLIENTS; i++)
    clients[i] = -1;

  char buf[BUFFER_SIZE];
  for (;;) {
    int activity;
    do {
      activity = 0;
      for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] == -1)
          continue;

        ssize_t n = read_chunk(clients[i], buf, sizeof(buf));
        if (n > 0) {
          if (print_uppercase(buf, (size_t)n) == -1)
            return 1;
          activity = 1;
          continue;
        }
        if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK))
          continue;
        if (n == -1)
          perror("read socket");
        close(clients[i]);
        clients[i] = -1;
      }

      int client = accept_client(listener);
      if (client == -1) {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
          continue;
        perror("accept");
        return 1;
      }
      activity = 1;

      int i = 0;
      while (i < MAX_CLIENTS && clients[i] != -1)
        i++;
      if (i == MAX_CLIENTS) {
        fputs("Too many clients\n", stderr);
        close(client);
      } else if (enable_sigio(client) == -1) {
        close(client);
      } else {
        clients[i] = client;
      }
    } while (activity);

    if (sigwaitinfo(&signals, NULL) == -1 && errno != EINTR) {
      perror("sigwaitinfo");
      return 1;
    }
  }
}
