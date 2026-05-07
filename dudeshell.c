#include "keyboard_input.h"
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define SHELL_NAME "dude"
#define LINE_BUFSIZE 1024
#define TOK_BUFSIZE 64
#define TOK_DELIM " \t\r\n\a"

#define COL_RESET "\033[0m"
#define COL_BOLD_GREEN "\033[1;32m"
#define COL_BOLD_CYAN "\033[1;36m"
#define COL_RED "\033[0;31m"

static sigjmp_buf jump_env;
static volatile sig_atomic_t jump_active = 0;

int builtin_cd(char **args);
int builtin_help(char **args);
int builtin_exit(char **args);
int builtin_pwd(char **args);

static const char *builtin_names[] = {
    "cd",
    "help",
    "exit",
    "pwd",
};

static int (*builtin_funcs[])(char **) = {
    &builtin_cd,
    &builtin_help,
    &builtin_exit,
    &builtin_pwd,
};

static int num_builtins(void) {
  return (int)(sizeof(builtin_names) / sizeof(builtin_names[0]));
}

static void sigint_handler(int signo) {
  (void)signo;
  if (!jump_active)
    return;
  const char nl = '\n';
  write(STDOUT_FILENO, &nl, 1);
  siglongjmp(jump_env, 1);
}

static void setup_signals(void) {
  struct sigaction sa_int, sa_tstp;
  sa_int.sa_handler = sigint_handler;
  sigemptyset(&sa_int.sa_mask);

  sa_int.sa_flags = SA_RESTART;
  if (sigaction(SIGINT, &sa_int, NULL) == -1) {
    perror(SHELL_NAME ": sigaction SIGINT");
    exit(EXIT_FAILURE);
  }

  sa_tstp.sa_handler = SIG_IGN;
  sigemptyset(&sa_tstp.sa_mask);
  sa_tstp.sa_flags = 0;
  if (sigaction(SIGTSTP, &sa_tstp, NULL) == -1) {
    perror(SHELL_NAME ": sigaction SIGTSTP");
    exit(EXIT_FAILURE);
  }
}

static char *readline(void) {
  int bufsize = LINE_BUFSIZE;
  int pos = 0;
  char *buf = malloc(sizeof(char) * bufsize);
  int c;

  if (!buf) {
    fprintf(stderr, COL_RED "%s: allocation error\n" COL_RESET, SHELL_NAME);
    exit(EXIT_FAILURE);
  }

  while (1) {
    c = getchar();
    if (c == EOF) {
      free(buf);
      return NULL;
    }

    if (c == '\n') {
      buf[pos] = '\0';
      return buf;
    }

    buf[pos++] = (char)c;

    if (pos >= bufsize) {
      bufsize += LINE_BUFSIZE;
      buf = realloc(buf, bufsize);
      if (!buf) {
        fprintf(stderr, COL_RED "%s: allocation error\n" COL_RESET, SHELL_NAME);
        exit(EXIT_FAILURE);
      }
    }
  }
}

static char **split_line(char *line) {
  int bufsize = TOK_BUFSIZE;
  int pos = 0;
  char **tokens = malloc(bufsize * sizeof(char *));
  char *token;

  if (!tokens) {
    fprintf(stderr, COL_RED "%s: allocation error" COL_RESET, SHELL_NAME);
    exit(EXIT_FAILURE);
  }

  token = strtok(line, TOK_DELIM);
  while (token != NULL) {
    tokens[pos++] = token;

    if (pos >= bufsize) {
      bufsize += TOK_BUFSIZE;
      tokens = realloc(tokens, bufsize * sizeof(char *));
      if (!tokens) {
        fprintf(stderr, COL_RED "%s: allocation error" COL_RESET, SHELL_NAME);
        exit(EXIT_FAILURE);
      }
    }

    // NULL tells to continue with the previous string
    token = strtok(NULL, TOK_DELIM);
  }

  tokens[pos] = NULL;
  return tokens;
}

static int launch(char **args) {
  pid_t pid;
  int status;

  pid = fork();

  if (pid == 0) {
    signal(SIGINT, SIG_DFL);
    signal(SIGTSTP, SIG_DFL);

    if (execvp(args[0], args) < 0) {
      fprintf(stderr, COL_RED "%s: %s: command not found\n" COL_RESET,
              SHELL_NAME, args[0]);
    }

    exit(EXIT_FAILURE);

  } else if (pid < 0) {
    perror(SHELL_NAME ": fork");
  } else {
    do {
      waitpid(pid, &status, WUNTRACED);
    } while (!WIFEXITED(status) && !WIFSIGNALED(status));
  }

  return 1;
}

static int execute(char **args) {
  if (args[0] == NULL)
    return 1;

  for (int i = 0; i < num_builtins(); i++) {
    if (strcmp(args[0], builtin_names[i]) == 0) {
      return (*builtin_funcs[i])(args);
    }
  }

  return launch(args);
}

int builtin_cd(char **args) {
  if (args[1] == NULL) {
    const char *home = getenv("HOME");
    if (home == NULL) {
      fprintf(stderr, COL_RED "%s: cd: HOME not set\n" COL_RESET, SHELL_NAME);
      return 1;
    }
    if (chdir(home) != 0)
      perror(SHELL_NAME ": cd");
  } else {
    if (chdir(args[1]) != 0)
      perror(SHELL_NAME ": cd");
  }

  return 1;
}

int builtin_pwd(char **args) {
  (void)args;
  char cwd[4096];
  if (getcwd(cwd, sizeof(cwd)) != NULL) {
    printf("%s\n", cwd);
  } else {
    perror(SHELL_NAME ": pwd");
  }
  return 1;
}

int builtin_help(char **args) {
  (void)args;
  printf(COL_BOLD_CYAN "%s - a minimal Unix shell\n" COL_RESET, SHELL_NAME);
  printf("Built-in commands:\n");
  for (int i = 0; i < num_builtins(); i++) {
    printf("  %s\n", builtin_names[i]);
    printf("All other commands are looked up in $PATH and executed\n"
           "via fork() + execvp().  Use man <command> for details.\n");
  }
  return 1;
}

int builtin_exit(char **args) {
  (void)args;
  return 0;
}

char *get_prompt(void) {
  char cwd[4096];
  const char *user = getenv("USER");

  if (user == NULL)
    user = "user";

  if (getcwd(cwd, sizeof(cwd)) == NULL)
    snprintf(cwd, sizeof(cwd), "?");

  int bufsize = 5000;
  char *prompt = malloc(bufsize);
  if (!prompt)
    return NULL;

  snprintf(prompt, bufsize,
           COL_BOLD_GREEN "%s" COL_RESET "@" COL_BOLD_CYAN "%s" COL_RESET " $ ",
           user, cwd);

  return prompt;
}

static void shell_loop(void) {
  char *line;
  char **args;
  int status = 1;

  do {
    if (sigsetjmp(jump_env, 1) == 1) {
    }
    jump_active = 1;

    char *prompt = get_prompt();
    line = read_line(prompt);
    free(prompt);
    if (line == NULL) {
      printf("\n");
      break;
    }

    if (line[0] == '\0') {
      free(line);
      continue;
    }

    args = split_line(line);
    status = execute(args);
    history_add(line);
    free(args);
    free(line);
  } while (status);
  history_free();
}

int main(void) {
  setup_signals();
  shell_loop();
  return EXIT_SUCCESS;
}
