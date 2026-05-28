#include "builtins.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SHELL_NAME "dude"

#define COL_RESET "\033[0m"
#define COL_BOLD_CYAN "\033[1;36m"
#define COL_RED "\033[0;31m"

/* ------------------------------------------------------------------ */
/* Builtin dispatch table                                               */
/* ------------------------------------------------------------------ */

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

/* ------------------------------------------------------------------ */
/* Public dispatch entry point                                          */
/* ------------------------------------------------------------------ */

int builtins_execute(char **args) {
  for (int i = 0; i < num_builtins(); i++) {
    if (strcmp(args[0], builtin_names[i]) == 0)
      return (*builtin_funcs[i])(args);
  }
  return -1; /* not a builtin */
}

/* ------------------------------------------------------------------ */
/* Individual builtins                                                  */
/* ------------------------------------------------------------------ */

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
  if (getcwd(cwd, sizeof(cwd)) != NULL)
    printf("%s\n", cwd);
  else
    perror(SHELL_NAME ": pwd");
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
