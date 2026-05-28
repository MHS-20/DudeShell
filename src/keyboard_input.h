#ifndef INPUT_H
#define INPUT_H

/*
 * read_line — read one line with full line editing.
 *
 * prompt   — the prompt string (may contain ANSI colour codes).
 * Returns a heap-allocated string the caller must free().
 * Returns NULL on EOF (Ctrl-D on empty line).
 */
char *read_line(const char *prompt);

/*
 * history_add — add a line to the history buffer.
 * Called by the shell loop after a successful command.
 */
void history_add(const char *line);

/*
 * history_free — release all history memory.
 * Call once at shell exit.
 */
void history_free(void);

#endif /* INPUT_H */
