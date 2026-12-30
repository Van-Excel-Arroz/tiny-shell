#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

void print_prompt(void) {
  char cwd[PATH_MAX];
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
}

int parse_args(char *line, char *buf, int buf_size, char **args, int max_args) {
  int argc = 0;
  int i = 0;
  int b = 0;

  while (line[i] != '\0' && argc < max_args) {
    while (line[i] == ' ' || line[i] == '\t')
      i++;

    if (line[i] == '\0')
      break;

    args[argc++] = &buf[b];

    if (strchr("|<>&", line[i])) {
      if (b >= buf_size - 1)
        return -1;

      char op = line[i++];
      buf[b++] = op;

      if (op == '>' && line[i] == '>') {
        if (b >= buf_size - 1)
          return -1;
        buf[b++] = line[i++];
      }
    } else {
      while (line[i] != '\0' && !strchr(" \t|<>&", line[i])) {
        if (line[i] == '"' || line[i] == '\'') {
          char quote = line[i++];

          while (line[i] != '\0' && line[i] != quote) {
            if (b >= buf_size - 1)
              return -1;
            buf[b++] = line[i++];
          }

          if (line[i] == '\0') {
            fprintf(stderr, "unclosed quote\n");
            return -1;
          }

          i++;
          continue;
        }

        if (b >= buf_size - 1)
          return -1;

        buf[b++] = line[i++];
      }
    }

    buf[b++] = '\0';
  }

  args[argc] = NULL;
  return argc;
}

int handle_builtin(char **args, char history[][1024], int *history_c) {
  if (strcmp(args[0], "exit") == 0) {
    return -1;
  }

  if (strcmp(args[0], "cd") == 0) {
    const char *dir = args[1];
    if (dir == NULL) {
      dir = getenv("HOME");
    }
    if (chdir(dir) != 0) {
      perror("cd");
    }
    return 0;
  }

  if (strcmp(args[0], "history") == 0) {
    if (args[1] != NULL && strcmp(args[1], "-c") == 0) {
      *history_c = 0;
    } else {
      int count = *history_c >= 10 ? 10 : *history_c;
      int start = *history_c >= 10 ? *history_c % 10 : 0;

      for (int i = 0; i < count; i++) {
        int index = (start + i) % 10;
        printf("%d %s\n", i + 1, history[index]);
      }
    }
    return 0;
  }
  return 1;
}

int run_redirection(char **args, char **infile, char **outfile, int argc,
                    int *append) {
  int syntax_error = 0;
  int new_argc = 0;

  for (int k = 0; k < argc; k++) {
    if (strcmp(args[k], ">") == 0 || strcmp(args[k], ">>") == 0) {
      if (k + 1 >= argc) {
        syntax_error = 1;
        break;
      }
      *outfile = args[k + 1];
      *append = (strcmp(args[k], ">>") == 0);
      k++;
    } else if (strcmp(args[k], "<") == 0) {
      if (k + 1 >= argc) {
        syntax_error = 1;
        break;
      }
      *infile = args[k + 1];
      k++;
    } else {
      args[new_argc] = args[k];
      new_argc++;
    }
  }
  args[new_argc] = NULL;

  if (syntax_error || new_argc == 0) {
    fprintf(stderr, "syntax error near redirection\n");
    return -1;
  }
  return new_argc;
}

void apply_redirection(const char *infile, const char *outfile, int append) {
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
    int fd =
        open(outfile, O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0644);
    if (fd < 0) {
      perror(outfile);
      exit(1);
    }
    dup2(fd, STDOUT_FILENO);
    close(fd);
  }
}

int run_pipe(char **args, int new_argc, const char *infile, const char *outfile,
             int append, int background) {
  char **cmd[64];
  cmd[0] = &args[0];
  int num_cmds = 1;

  for (int i = 1; i < new_argc; i++) {
    if (strcmp(args[i], "|") == 0) {
      args[i] = NULL;
      cmd[num_cmds++] = &args[i + 1];
    }
  }

  if (num_cmds <= 1)
    return 0;

  pid_t pids[64];
  int prev_read = -1;

  for (int j = 0; j < num_cmds; j++) {
    if (cmd[j][0] == NULL) {
      fprintf(stderr, "syntax error near |.\n");
      return 1;
    }

    int fd[2] = {-1, -1};
    int last = (j == num_cmds - 1);

    if (!last && pipe(fd) < 0) {
      perror("pipe");
      break;
    }

    pids[j] = fork();

    if (pids[j] == 0) {
      if (!background)
        signal(SIGINT, SIG_DFL);
      if (prev_read != -1) {
        dup2(prev_read, STDIN_FILENO);
        close(prev_read);
      }
      if (!last) {
        dup2(fd[1], STDOUT_FILENO);
        close(fd[0]);
        close(fd[1]);
      }
      apply_redirection(j == 0 ? infile : NULL, last ? outfile : NULL, append);
      execvp(cmd[j][0], cmd[j]);
      perror(cmd[j][0]);
      exit(1);
    }

    if (prev_read != -1)
      close(prev_read);

    if (!last) {
      close(fd[1]);
      prev_read = fd[0];
    }
  }

  if (background) {
    printf("[bg] %d\n", pids[num_cmds - 1]);
  } else {
    for (int k = 0; k < num_cmds; k++)
      waitpid(pids[k], NULL, 0);
  }

  return 1;
}

void run_single(char **args, const char *infile, const char *outfile,
                int append, int background) {
  pid_t pid = fork();

  if (pid < 0) {
    perror("fork");
    return;
  }

  if (pid == 0) {
    if (!background)
      signal(SIGINT, SIG_DFL);
    apply_redirection(infile, outfile, append);
    execvp(args[0], args);
    perror(args[0]);
    exit(1);
  }

  if (background) {
    printf("[bg] %d\n", pid);
  } else {
    int status;
    waitpid(pid, &status, 0);

    if (WIFSIGNALED(status))
      printf("\n");
  }
}

void reap_background(void) {
  int status;
  pid_t pid;

  while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
    printf("[done] %d\n", pid);
  }
}

int main(void) {
  char line[1024];
  char token_buf[2048];
  char *args[64];
  char history[10][1024];
  int history_c = 0;
  signal(SIGINT, SIG_IGN);

  while (1) {
    reap_background();
    print_prompt();
    if (fgets(line, sizeof line, stdin) == NULL) {
      break;
    }
    line[strcspn(line, "\n")] = '\0';

    if (strcmp(line, "!!") == 0) {
      if (history_c == 0) {
        fprintf(stderr, "syntax error near !!.\n");
        continue;
      }
      char *prev_cmd = history[(history_c - 1) % 10];
      strcpy(line, prev_cmd);
    }

    if (line[0] == '!') {
      const char *buf = line + 1;
      char *endptr = NULL;
      long num = strtol(buf, &endptr, 10);

      if (num <= 0 || num > 10 || num > history_c || *endptr != '\0') {
        fprintf(stderr, "syntax error near !.\n");
        continue;
      }
      int start = history_c >= 10 ? history_c % 10 : 0;
      int index = (start + (num - 1)) % 10;
      strcpy(line, history[index]);
    }

    int argc = parse_args(line, token_buf, sizeof(token_buf), args, 63);

    for (int j = 0; j < argc; j++) {
      printf("args[%d] = [%s]\n", j, args[j]);
    }

    if (argc <= 0)
      continue;

    strcpy(history[(history_c++) % 10], line);

    int background = 0;

    if (strcmp(args[argc - 1], "&") == 0) {
      background = 1;
      args[--argc] = NULL;

      if (argc == 0) {
        fprintf(stderr, "syntax error near &.\n");
        continue;
      }
    }

    int builtin = handle_builtin(args, history, &history_c);
    if (builtin == -1)
      break;
    if (builtin == 0)
      continue;

    char *outfile = NULL;
    char *infile = NULL;
    int append = 0;
    int new_argc = run_redirection(args, &infile, &outfile, argc, &append);

    if (new_argc == -1)
      continue;

    if (!run_pipe(args, new_argc, infile, outfile, append, background)) {
      run_single(args, infile, outfile, append, background);
    }
  }
  return 0;
}