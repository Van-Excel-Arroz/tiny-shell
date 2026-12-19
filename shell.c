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

int parse_args(char *line, char **args, int max_args) {
  line[strcspn(line, "\n")] = '\0';
  int argc = 0;
  int i = 0;

  while (line[i] != '\0' && argc < max_args) {
    while (line[i] == ' ' || line[i] == '\t') {
      line[i] = '\0';
      i++;
    }

    if (line[i] == '\0') {
      break;
    }

    args[argc] = &line[i];
    argc++;

    while (line[i] != ' ' && line[i] != '\t' && line[i] != '\0') {
      i++;
    }
  }
  args[argc] = NULL;
  return argc;
}

int handle_builtin(char **args) {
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
             int append) {
  int pipe_index = -1;
  for (int k = 0; k < new_argc; k++) {
    if (strcmp(args[k], "|") == 0) {
      pipe_index = k;
      break;
    }
  }

  if (pipe_index != -1) {
    args[pipe_index] = NULL;
    char **left_args = args;
    char **right_args = &args[pipe_index + 1];

    if (left_args[0] == NULL || right_args[0] == NULL) {
      fprintf(stderr, "syntax error near |.\n");
      return 1;
    }

    int pipefd[2];
    if (pipe(pipefd) < 0) {
      perror("pipe");
      return 1;
    }

    pid_t pid1 = fork();
    if (pid1 < 0) {
      perror("fork");
      close(pipefd[0]);
      close(pipefd[1]);
      return 1;
    }

    if (pid1 == 0) {
      dup2(pipefd[1], STDOUT_FILENO);
      close(pipefd[0]);
      close(pipefd[1]);
      signal(SIGINT, SIG_DFL);
      apply_redirection(infile, NULL, 0);
      execvp(left_args[0], left_args);
      perror(left_args[0]);
      exit(1);
    }

    pid_t pid2 = fork();
    if (pid2 < 0) {
      perror("fork");
      close(pipefd[0]);
      close(pipefd[1]);
      return 1;
    }

    if (pid2 == 0) {
      dup2(pipefd[0], STDIN_FILENO);
      close(pipefd[0]);
      close(pipefd[1]);
      signal(SIGINT, SIG_DFL);
      apply_redirection(NULL, outfile, append);
      execvp(right_args[0], right_args);
      perror(right_args[0]);
      exit(1);
    }
    close(pipefd[0]);
    close(pipefd[1]);

    int status;
    waitpid(pid1, &status, 0);
    waitpid(pid2, &status, 0);
    return 1;
  }
  return 0;
}

void run_single(char **args, const char *infile, const char *outfile,
                int append) {
  pid_t pid = fork();

  if (pid < 0) {
    perror("fork");
    return;
  }

  if (pid == 0) {
    signal(SIGINT, SIG_DFL);
    apply_redirection(infile, outfile, append);
    execvp(args[0], args);
    perror(args[0]);
    exit(1);
  }

  int status;
  waitpid(pid, &status, 0);
  if (WIFSIGNALED(status)) {
    printf("\n");
  }
}

int main(void) {
  char line[1024];
  char *args[64];
  signal(SIGINT, SIG_IGN);

  while (1) {
    print_prompt();
    if (fgets(line, sizeof line, stdin) == NULL) {
      break;
    }
    int argc = parse_args(line, args, 63);

    for (int j = 0; j < argc; j++) {
      printf("args[%d] = [%s]\n", j, args[j]);
    }

    if (argc == 0)
      continue;

    int builtin = handle_builtin(args);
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

    if (!run_pipe(args, new_argc, infile, outfile, append)) {
      run_single(args, infile, outfile, append);
    }
  }
  return 0;
}