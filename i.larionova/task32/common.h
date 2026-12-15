#ifndef COMMON_H
#define COMMON_H

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// получение пути к unix-сокету из переменной окружения или по имени текущей папки
static inline int get_socket_path(char *buf, size_t size)
{
    const char *env_path = getenv("SOCKET_PATH");
    if (env_path != NULL && env_path[0] != '\0')
    {
        int written = snprintf(buf, size, "%s", env_path);
        return (written < 0 || (size_t)written >= size) ? -1 : 0;
    }

    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) == NULL)
    {
        perror("getcwd");
        return -1;
    }

    const char *base = strrchr(cwd, '/');
    base = (base != NULL && *(base + 1) != '\0') ? (base + 1) : cwd;

    int written;
    if (strncmp(base, "task", 4) == 0)
    {
        written = snprintf(buf, size, "/tmp/%s_larionova_socket", base);
    }
    else
    {
        written = snprintf(buf, size, "/tmp/task%s_larionova_socket", base);
    }

    if (written < 0 || (size_t)written >= size)
    {
        fprintf(stderr, "слишком длинный путь к сокету\n");
        return -1;
    }

    return 0;
}

#endif