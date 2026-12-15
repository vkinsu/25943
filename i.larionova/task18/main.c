#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/sysmacros.h>   // major(), minor()
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <libgen.h>
#include <locale.h>
#include <dirent.h>
#include <errno.h>

static void perms_to_string(mode_t mode, char *out)
{
    out[0] = (mode & S_IRUSR) ? 'r' : '-';
    out[1] = (mode & S_IWUSR) ? 'w' : '-';
    if (mode & S_ISUID) out[2] = (mode & S_IXUSR) ? 's' : 'S';
    else                out[2] = (mode & S_IXUSR) ? 'x' : '-';

    out[3] = (mode & S_IRGRP) ? 'r' : '-';
    out[4] = (mode & S_IWGRP) ? 'w' : '-';
    if (mode & S_ISGID) out[5] = (mode & S_IXGRP) ? 's' : 'S';
    else                out[5] = (mode & S_IXGRP) ? 'x' : '-';

    out[6] = (mode & S_IROTH) ? 'r' : '-';
    out[7] = (mode & S_IWOTH) ? 'w' : '-';
    if (mode & S_ISVTX) out[8] = (mode & S_IXOTH) ? 't' : 'T';
    else                out[8] = (mode & S_IXOTH) ? 'x' : '-';

    out[9] = '\0';
}

static char type_char(mode_t m)
{
    if (S_ISDIR(m))  return 'd';
    if (S_ISREG(m))  return '-';
    if (S_ISLNK(m))  return 'l';
    if (S_ISCHR(m))  return 'c';
    if (S_ISBLK(m))  return 'b';
    if (S_ISFIFO(m)) return 'p';
    if (S_ISSOCK(m)) return 's';
    return '?';
}

// Элемент листинга: имя + stat
typedef struct {
    char *name;
    struct stat st;
} entry_t;

// Собираем элементы каталога: ".", ".." и всё содержимое
static entry_t *collect_dir(const char *path, int *out_n)
{
    DIR *d = opendir(path);
    if (!d) { perror(path); return NULL; }

    int cap = 16, n = 0;
    entry_t *arr = malloc(cap * sizeof(*arr));

    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (n == cap) { cap *= 2; arr = realloc(arr, cap * sizeof(*arr)); }
        char full[4096];
        snprintf(full, sizeof(full), "%s/%s", path, de->d_name);
        if (lstat(full, &arr[n].st) == -1) {
            // пропускаем то, что не смогли stat'нуть (гонка, права)
            continue;
        }
        arr[n].name = strdup(de->d_name);
        n++;
    }
    closedir(d);
    *out_n = n;
    return arr;
}

static int cmp_entry(const void *a, const void *b)
{
    return strcoll(((const entry_t *)a)->name, ((const entry_t *)b)->name);
}

// Ширины колонок по набору
typedef struct {
    int nlink_w, owner_w, group_w, size_w;
} widths_t;

static widths_t compute_widths(entry_t *arr, int n)
{
    widths_t w = {1, 1, 1, 1};
    for (int i = 0; i < n; i++) {
        char buf[64];
        int len = snprintf(buf, sizeof(buf), "%lu", (unsigned long)arr[i].st.st_nlink);
        if (len > w.nlink_w) w.nlink_w = len;

        struct passwd *pw = getpwuid(arr[i].st.st_uid);
        const char *owner = pw ? pw->pw_name : "?";
        len = (int)strlen(owner);
        if (len > w.owner_w) w.owner_w = len;

        struct group *gr = getgrgid(arr[i].st.st_gid);
        const char *group = gr ? gr->gr_name : "?";
        len = (int)strlen(group);
        if (len > w.group_w) w.group_w = len;

        if (S_ISCHR(arr[i].st.st_mode) || S_ISBLK(arr[i].st.st_mode)) {
            len = snprintf(buf, sizeof(buf), "%u, %u",
                           major(arr[i].st.st_rdev), minor(arr[i].st.st_rdev));
        } else {
            len = snprintf(buf, sizeof(buf), "%lld", (long long)arr[i].st.st_size);
        }
        if (len > w.size_w) w.size_w = len;
    }
    return w;
}

static void print_entry(const entry_t *e, const widths_t *w, const char *display_name)
{
    char perms[10];
    perms_to_string(e->st.st_mode, perms);

    struct passwd *pw = getpwuid(e->st.st_uid);
    struct group  *gr = getgrgid(e->st.st_gid);
    const char *owner = pw ? pw->pw_name : "?";
    const char *group = gr ? gr->gr_name : "?";

    char size_str[64];
    if (S_ISCHR(e->st.st_mode) || S_ISBLK(e->st.st_mode)) {
        snprintf(size_str, sizeof(size_str), "%u, %u",
                 major(e->st.st_rdev), minor(e->st.st_rdev));
    } else {
        snprintf(size_str, sizeof(size_str), "%lld", (long long)e->st.st_size);
    }

    char time_str[64];
    struct tm *tm_info = localtime(&e->st.st_mtime);
    time_t now = time(NULL);
    // как ls: если файл старше 6 месяцев или в будущем — год вместо времени
    if (now - e->st.st_mtime > 6L*30*24*60*60 || e->st.st_mtime > now) {
        strftime(time_str, sizeof(time_str), "%b %e  %Y", tm_info);
    } else {
        strftime(time_str, sizeof(time_str), "%b %e %H:%M", tm_info);
    }

    // имя: для симлинка добавим " -> target"
    char linkbuf[4096 + 8] = "";
    if (S_ISLNK(e->st.st_mode)) {
        char target[4096];
        ssize_t r = readlink(display_name, target, sizeof(target)-1);
        if (r > 0) {
            target[r] = '\0';
            snprintf(linkbuf, sizeof(linkbuf), " -> %s", target);
        }
    }

    printf("%c%s %*lu %-*s %-*s %*s %s %s%s\n",
           type_char(e->st.st_mode),
           perms,
           w->nlink_w, (unsigned long)e->st.st_nlink,
           w->owner_w, owner,
           w->group_w, group,
           w->size_w, size_str,
           time_str,
           e->name,
           linkbuf);
}

// Вывести листинг одной цели: файл — одной строкой, каталог — содержимое
static void list_target(const char *path, int show_total)
{
    struct stat st;
    if (lstat(path, &st) == -1) { perror(path); return; }

    if (S_ISDIR(st.st_mode)) {
        int n = 0;
        entry_t *arr = collect_dir(path, &n);
        if (!arr) return;

        qsort(arr, n, sizeof(*arr), cmp_entry);

        if (show_total) {
            long long total = 0;
            for (int i = 0; i < n; i++) total += arr[i].st.st_blocks;
            printf("total %lld\n", total / 2);   // 512-байтные блоки -> 1K
        }

        widths_t w = compute_widths(arr, n);
        for (int i = 0; i < n; i++) {
            char full[4096];
            snprintf(full, sizeof(full), "%s/%s", path, arr[i].name);
            print_entry(&arr[i], &w, full);
        }

        for (int i = 0; i < n; i++) free(arr[i].name);
        free(arr);
    } else {
        entry_t e = { .name = (char *)path, .st = st };
        widths_t w = compute_widths(&e, 1);
        print_entry(&e, &w, path);   // display_name = path для readlink
    }
}

int main(int argc, char *argv[])
{
    setlocale(LC_ALL, "");

    if (argc < 2) {
        // как ls: без аргументов — текущий каталог
        static char *default_argv[] = { NULL, ".", NULL };
        default_argv[0] = argv[0];
        argv = default_argv;
        argc = 2;
    }

    // как ls -la: multiple targets — каждый каталог с заголовком
    int multiple = (argc > 2);

    for (int i = 1; i < argc; i++) {
        struct stat st;
        if (lstat(argv[i], &st) == -1) { perror(argv[i]); continue; }

        if (multiple) {
            if (i > 1) printf("\n");
            if (S_ISDIR(st.st_mode)) printf("%s:\n", argv[i]);
        }

        list_target(argv[i], S_ISDIR(st.st_mode));
    }

    return 0;
}