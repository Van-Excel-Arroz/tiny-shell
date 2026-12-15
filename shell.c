#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <limits.h>
#include <fcntl.h>
#include <signal.h>

int main(void) {
    char line[1024];
    char *args[64];
    char cwd[PATH_MAX];
    signal(SIGINT, SIG_IGN);
    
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

        char *outfile = NULL;
        char *infile = NULL;
        int append = 0;
        int syntax_error = 0;
        int new_argc = 0;

        for (int k = 0; k < argc; k++) {
            if (strcmp(args[k], ">") == 0 || strcmp(args[k], ">>") == 0) {
                if (k + 1 >= argc) {
                    syntax_error = 1;
                    break;
                }
                outfile = args[k + 1];
                append = (strcmp(args[k], ">>") == 0);
                k++;
            } else if (strcmp(args[k], "<") == 0) {
                if (k + 1 >= argc) {
                    syntax_error = 1;
                    break;
                }
                infile = args[k + 1];
                k++;
            } else {
                args[new_argc] = args[k];
                new_argc++;
            }
        }
        args[new_argc] = NULL;

        if (syntax_error || new_argc == 0) {
            fprintf(stderr, "syntax error near redirection\n");
            continue;
        }

        pid_t pid = fork();

        if (pid < 0) {
            perror("fork");
            continue;
        }

        if (pid == 0) {
            signal(SIGINT, SIG_DFL);

            if (infile != NULL) {
                int fd = open(infile, O_RDONLY);
                if (fd < 0) {
                    perror(infile);
                    exit(1);
                }
                dup2(fd, STDIN_FILENO);
                close(fd);
            }

            if (outfile != NULL) {
                int fd = open(outfile, O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0644);
                if (fd < 0) {
                    perror(outfile);
                    exit(1);
                }
                dup2(fd, STDOUT_FILENO);
                close(fd);
            }
            
            // Child
            execvp(args[0], args);
            perror(args[0]);
            exit(1);
        }
        
        // Parent
        int status;
        waitpid(pid, &status, 0);
        if (WIFSIGNALED(status)) {
            printf("\n");
        }
    }

    return 0;
}