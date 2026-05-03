#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include <setjmp.h>

#define SHELL_NAME      "dude"
#define LINE_BUFSIZE    1024
#define TOK_BUFSIZE     64
#define TOK_DELIM       "\t\r\n\a"

#define COL_RESET       "\033[0m"
#define COL_BOLD_GREEN  "\033[1;32m"
#define COL_BOLD_CYAN   "\033[1;36m"
#define COL_RED         "\033[0;31m"

static sigjmp_buf jump_env;
static volatile sig_atomic_t jump_active = 0; 

int builtin_cd(char** args);
int builtin_help(char** args);
int builtin_exit(char** args);
int builtin_pwd(char** args);

static const char *builtin_names[] = {
  "cd",
  "help",
  "exit",
  "pwd",
};

static int (*builtin_funcs[])(char**) = {
  &builtin_cd, 
  &builtin_help,
  &builtin_exit,
  &builtin_pwd,
};

static int num_builtins(void) {
  return (int)(sizeof(builtin_names) / sizeof(builtin_names[0]));
}

static void sigint_handler(int signo){
  (void)signo;
  if(!jump_active) return;
  const char nl = '\n';
  write(STDOUT_FILENO, &nl, 1);
  siglongjmp(jump_env, 1); 
}

static void setup_signals(void) {
  struct sigaction sa_int, sa_tstp;
  sa_int.sa_handler = sigint_handler;
  sigemptyset(&sa_int.sa_mask); 
  
  sa_int.sa_flags = SA_RESTART; 
  if(sigaction(SIGINT, &sa_int, NULL) == -1){
	  perror(SHELL_NAME ": sigaction SIGINT"); 
  	  exit(EXIT_FAILURE);
  }

  sa_tstp.sa_handler = SIG_IGN; 
  sigemptyset(&sa_tstp.sa_mask);
  sa_tstp.sa_flags = 0; 
  if (sigaction(SIGTSTP, &sa_tstp, NULL) == -1){
	  perror(SHELL_NAME ": sigaction SIGTSTP"); 
	  exit(EXIT_FAILURE); 
  }
}




