#include "socket_io.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *socket_path;
static struct sigaction stop_action;

static void remove_socket(void) {
  sigprocmask(SIG_BLOCK, &stop_action.sa_mask, NULL);
  unlink(socket_path);
}

static void stop_server(int signum) {
  (void)signum;
  remove_socket();
  _exit(0);
}

int open_socket(const char *path, struct sockaddr_un *addr, socklen_t *len) {
  size_t path_len = strlen(path);
  if (path_len == 0 || path_len >= sizeof(addr->sun_path)) {
    fprintf(stderr, "Socket path must contain 1 to %zu bytes\n",
            sizeof(addr->sun_path) - 1);
    return -1;
  }

  memset(addr, 0, sizeof(*addr));
  addr->sun_family = AF_UNIX;
  memcpy(addr->sun_path, path, path_len + 1);
  *len = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + path_len);

  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd == -1)
    perror("socket");
  return fd;
}

int start_server(const char *path, int backlog) {
  struct sockaddr_un addr;
  socklen_t len;
  int fd = open_socket(path, &addr, &len);
  if (fd == -1)
    return -1;

  sigset_t old_mask;
  stop_action.sa_handler = stop_server;
  sigemptyset(&stop_action.sa_mask);
  sigaddset(&stop_action.sa_mask, SIGINT);
  sigaddset(&stop_action.sa_mask, SIGTERM);
  if (sigprocmask(SIG_BLOCK, &stop_action.sa_mask, &old_mask) == -1) {
    perror("sigprocmask");
    close(fd);
    return -1;
  }

  if (bind(fd, (struct sockaddr *)&addr, len) == -1) {
    perror("bind");
    close(fd);
    return -1;
  }
  socket_path = path;
  if (atexit(remove_socket) != 0) {
    fputs("atexit failed\n", stderr);
    remove_socket();
    close(fd);
    return -1;
  }

  if (sigaction(SIGINT, &stop_action, NULL) == -1 ||
      sigaction(SIGTERM, &stop_action, NULL) == -1) {
    perror("sigaction");
    close(fd);
    return -1;
  }
  if (sigprocmask(SIG_SETMASK, &old_mask, NULL) == -1) {
    perror("sigprocmask");
    close(fd);
    return -1;
  }

  signal(SIGPIPE, SIG_IGN);
  if (listen(fd, backlog) == -1) {
    perror("listen");
    close(fd);
    return -1;
  }
  return fd;
}

int accept_client(int listener) {
  int fd;
  do {
    fd = accept(listener, NULL, NULL);
  } while (fd == -1 && (errno == EINTR || errno == ECONNABORTED));
  return fd;
}

int add_socket_flags(int fd, int flags) {
  int old_flags = fcntl(fd, F_GETFL);
  if (old_flags == -1 || fcntl(fd, F_SETFL, old_flags | flags) == -1) {
    perror("fcntl");
    return -1;
  }
  return 0;
}

ssize_t read_chunk(int fd, char *buf, size_t size) {
  ssize_t n;
  do {
    n = read(fd, buf, size);
  } while (n == -1 && errno == EINTR);
  return n;
}

int write_all(int fd, const char *buf, size_t size) {
  while (size > 0) {
    ssize_t n = write(fd, buf, size);
    if (n == -1 && errno == EINTR)
      continue;
    if (n == -1)
      return -1;
    if (n == 0) {
      errno = EIO;
      return -1;
    }
    buf += n;
    size -= (size_t)n;
  }
  return 0;
}

int print_uppercase(char *buf, size_t size) {
  for (size_t i = 0; i < size; i++)
    buf[i] = (char)toupper((unsigned char)buf[i]);

  if (write_all(STDOUT_FILENO, buf, size) == -1) {
    perror("write stdout");
    return -1;
  }
  return 0;
}
