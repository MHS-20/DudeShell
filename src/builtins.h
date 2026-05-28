#ifndef BUILTINS_H
#define BUILTINS_H

/* Individual builtin implementations */
int builtin_cd(char **args);
int builtin_help(char **args);
int builtin_exit(char **args);
int builtin_pwd(char **args);

/* Dispatch: look up args[0] in the builtin table and run it.
 * Returns -1 if args[0] is not a builtin, otherwise the builtin's
 * return value. */
int builtins_execute(char **args);

#endif /* BUILTINS_H */
