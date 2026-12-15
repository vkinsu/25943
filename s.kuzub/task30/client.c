#include "socket_io.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

static struct termios saved_terminal;

static void restore_terminal(void) {
  tcsetattr(STDIN_FILENO, TCSANOW, &saved_terminal);
}

static void stop_client(int signum) {
  restore_terminal();
  raise(signum);
}

static void disable_terminal_echo(void) {
  if (!isatty(STDIN_FILENO) || tcgetpgrp(STDIN_FILENO) != getpgrp())
    return;
  if (tcgetattr(STDIN_FILENO, &saved_terminal) == -1) {
    perror("tcgetattr");
    return;
  }

  struct sigaction action = {0};
  action.sa_handler = stop_client;
  action.sa_flags = SA_RESETHAND;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGINT, &action, NULL) == -1 ||
      sigaction(SIGTERM, &action, NULL) == -1 ||
      sigaction(SIGHUP, &action, NULL) == -1 ||
      sigaction(SIGQUIT, &action, NULL) == -1) {
    perror("sigaction");
    return;
  }
  if (atexit(restore_terminal) != 0) {
    fputs("atexit failed\n", stderr);
    return;
  }

  struct termios input = saved_terminal;
  input.c_lflag &= ~(ECHO | ECHONL);
  if (tcsetattr(STDIN_FILENO, TCSANOW, &input) == -1)
    perror("tcsetattr");
}

int main(int argc, char **argv) {
  if (argc > 2) {
    fprintf(stderr, "Usage: %s [SOCKET_PATH]\n", argv[0]);
    return 1;
  }

  const char *path = argc == 2 ? argv[1] : DEFAULT_SOCKET_PATH;

  struct sockaddr_un addr;
  socklen_t len;
  enum { CONNECT_ATTEMPTS = 11, CONNECT_PAUSE_US = 100000 };
  int fd;

  for (int attempt = 1; ; attempt++) {
    fd = open_socket(path, &addr, &len);
    if (fd == -1)
      return 1;
    if (connect(fd, (struct sockaddr *)&addr, len) == 0)
      break;

    if (attempt == CONNECT_ATTEMPTS ||
        (errno != ENOENT && errno != ECONNREFUSED)) {
      perror("connect");
      close(fd);
      return 1;
    }
    close(fd);
    usleep(CONNECT_PAUSE_US);
  }
  signal(SIGPIPE, SIG_IGN);
  disable_terminal_echo();

  char buf[BUFFER_SIZE];
  ssize_t n;
  while ((n = read_chunk(STDIN_FILENO, buf, sizeof(buf))) > 0) {
    if (write_all(fd, buf, (size_t)n) == -1) {
      perror("write socket");
      close(fd);
      return 1;
    }
  }
  if (n == -1)
    perror("read stdin");
  close(fd);
  return n == -1;
}
