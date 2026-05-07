# DudeShell

Features:

- REPL loop (read → tokenize → execute → repeat)
- Dynamic line reading with automatic buffer growth
- Tokenization via strtok with dynamic token array
- Process execution via fork() + execvp() + waitpid()
- Built-in commands: cd, help, exit, pwd
- History of commands available with up/down arrows

Signal handling:

- SIGINT (Ctrl-C) print a new line with the prompt instead of killing the shell;
- SIGTSTP (Ctrl-Z) ignored in the shell but restored to default for commands;
- Ctrl-D (EOF) exits cleanly;

Missing:

- pipe ( | )
- redirections
- escaping
