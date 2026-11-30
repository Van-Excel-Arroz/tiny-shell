#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <limits.h>


int main(void) {
    char line[1024];
    char *args[64];
    char cwd[PATH_MAX];
    
    while (1) {
        const char *path = getcwd(cwd, sizeof(cwd));
        if (path == NULL) {
            path = "?";
        } else {
            int j = strlen(cwd) - 1;
            while (cwd[j] != '/') {
                j--;
            }
            path = &cwd[j + 1];
            if (path[0] == '\0') {
                path = cwd;
            }
        }
        printf("%s > ", path);
        fflush(stdout);

        if (fgets(line, sizeof line, stdin) == NULL) {
            break;
        }

        line[strcspn(line, "\n")] = '\0';
        int argc = 0;
        int i = 0;

        while (line[i] != '\0' && argc < 63) {
            while (line[i] == ' ' || line[i] == '\t') {
                line[i] = '\0';
                i++;
            }

            if (line[i] == '\0') {
                break;
            }

            args[argc] = &line[i];
            argc++;

            while (line[i] != ' ' && line[i] != '\t' &&line[i] != '\0') {
                i++;
            }
        }
        args[argc] = NULL;
        
        for (int j = 0; j < argc; j++) {
            printf("args[%d] = [%s]\n", j, args[j]);
        }

        if (argc == 0) {
            continue;
        }

        if (strcmp(args[0], "exit") == 0) {
            break;
        }

        if (strcmp(args[0], "cd") == 0) {
            const char *dir = args[1];
            if (dir == NULL) {
                dir = getenv("HOME");
            }
            if (chdir(dir) != 0) {
                perror("cd");
            }
            continue;
        }

        pid_t pid = fork();

        if (pid < 0) {
            perror("fork");
            continue;
        }

        if (pid == 0) {
            // Child
            execvp(args[0], args);
            perror(args[0]);
            exit(1);
        }
        
        // Parent
        int status;
        waitpid(pid, &status, 0);
    }

    return 0;
}