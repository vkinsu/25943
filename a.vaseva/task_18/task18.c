#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <errno.h>

void print_permissions(mode_t mode) {
    if (S_ISDIR(mode)) {
        printf("d");
    } else if (S_ISREG(mode)) {
        printf("-");
    } else if (S_ISLNK(mode)) {
        printf("l"); 
    } else {
        printf("?"); 
    }
    
    printf( (mode & S_IRUSR) ? "r" : "-");
    printf( (mode & S_IWUSR) ? "w" : "-");
    printf( (mode & S_IXUSR) ? "x" : "-");
    printf( (mode & S_IRGRP) ? "r" : "-");
    printf( (mode & S_IWGRP) ? "w" : "-");
    printf( (mode & S_IXGRP) ? "x" : "-");
    printf( (mode & S_IROTH) ? "r" : "-");
    printf( (mode & S_IWOTH) ? "w" : "-");
    printf( (mode & S_IXOTH) ? "x" : "-");
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <file_or_dir> [file_or_dir...]\n", argv[0]);
        return 1;
    }

    for (int i = 1; i < argc; i++) {
        struct stat st;
        
        if (lstat(argv[i], &st) == -1) {
            perror(argv[i]);
            continue;
        }

        print_permissions(st.st_mode);
        printf(" %3lu", (unsigned long)st.st_nlink);

        struct passwd *pw = getpwuid(st.st_uid);
        struct group *gr = getgrgid(st.st_gid);
        printf(" %-8s %-8s", pw ? pw->pw_name : "unknown", gr ? gr->gr_name : "unknown");

        if (S_ISREG(st.st_mode)) {
            printf(" %8ld", (long)st.st_size);
        } else {
            printf(" %8s", "");
        }

        char timebuf[64];
        struct tm *tm_info = localtime(&st.st_mtime);
        strftime(timebuf, sizeof(timebuf), "%b %d %H:%M", tm_info);
        printf(" %s", timebuf);

        char *base_name = strrchr(argv[i], '/');
        if (base_name) {
            base_name++;
        } else {
            base_name = argv[i];
        }
        printf(" %s", base_name);

        if (S_ISLNK(st.st_mode)) {
            char link_target[1024];
            ssize_t len = readlink(argv[i], link_target, sizeof(link_target) - 1);
            if (len != -1) {
                link_target[len] = '\0';
                printf(" -> %s", link_target);
            }
        }
        
        printf("\n");
    }

    return 0;
}
