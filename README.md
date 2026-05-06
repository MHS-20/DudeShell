Features:

- REPL loop (read → tokenize → execute → repeat)
- Dynamic line reading with automatic buffer growth
- Tokenization via strtok with dynamic token array
- Process execution via fork() + execvp() + waitpid()
- Built-in commands: cd, help, exit, pwd
- Signal handling: SIGINT (Ctrl-C) restarts the prompt
    instead of killing the shell; SIGTSTP (Ctrl-Z) ignored
    in the shell but restored to defatrl-D (EOF) exits cleanly
