#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#define INPUT_BUFSIZE 1024
#define HISTORY_MAX 500

/* ASCII / escape codes */
#define KEY_ENTER '\r'
#define KEY_NEWLINE '\n'
#define KEY_BACKSPACE 127 /* most terminals send DEL for backspace */
#define KEY_BACKSPACE2 8  /* some terminals send Ctrl-H            */
#define KEY_CTRL_C 3
#define KEY_CTRL_D 4
#define KEY_ESC 27

/* ANSI escape sequences for cursor/line control */
#define ANSI_CLEAR_LINE "\r\033[2K"
#define ANSI_CURSOR_LEFT "\033[1D"
#define ANSI_CURSOR_RIGHT "\033[1C"

/* ------------------------------------------------------------------ */
/*  History                                                            */
/* ------------------------------------------------------------------ */

static char *history[HISTORY_MAX];
static int hist_len = 0;
static int hist_pos = 0;

void history_add(const char *line) {
  if (!line || !*line)
    return;

  /* Skip duplicate of last entry */
  if (hist_len > 0 && strcmp(history[hist_len - 1], line) == 0)
    return;

  if (hist_len == HISTORY_MAX) {
    /* Evict oldest: shift everything left */
    free(history[0]);
    memmove(history, history + 1, (HISTORY_MAX - 1) * sizeof(char *));
    hist_len--;
  }

  history[hist_len++] = strdup(line);
}

static const char *history_get(int i) {
  if (i < 0 || i >= hist_len)
    return NULL;
  return history[i];
}

void history_free(void) {
  for (int i = 0; i < hist_len; i++) {
    free(history[i]);
    history[i] = NULL;
  }
  hist_len = 0;
}

/* ------------------------------------------------------------------ */
/*  Raw mode                                                           */
/* ------------------------------------------------------------------ */

static struct termios orig_termios;
static int raw_mode_active = 0;

/*
 * raw_mode_enter — disable canonical mode and echo.
 *
 * Canonical mode: the kernel buffers input line by line and only
 * delivers it to the program after Enter.  We need to see every
 * keystroke immediately, so we turn it off.
 *
 * Flags cleared:
 *   ICANON  — line buffering off  → we get each byte immediately
 *   ECHO    — don't echo input    → we do it ourselves
 *   ISIG    — keep signals ON     → Ctrl-C still works normally
 *   IXON    — disable Ctrl-S/Q flow control (just in case)
 */
static void raw_mode_enter(void) {
  if (raw_mode_active)
    return;

  tcgetattr(STDIN_FILENO, &orig_termios);
  struct termios raw = orig_termios;

  raw.c_iflag &= ~(IXON);
  raw.c_lflag &= ~(ICANON | ECHO);
  raw.c_cc[VMIN] = 1;
  raw.c_cc[VTIME] = 0;

  tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
  raw_mode_active = 1;
}

static void raw_mode_exit(void) {
  if (!raw_mode_active)
    return;
  tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
  raw_mode_active = 0;
}

static void raw_mode_atexit(void) { raw_mode_exit(); }

/* ------------------------------------------------------------------ */
/*  Line buffer helpers                                                */
/* ------------------------------------------------------------------ */

/*
 * We always redraw from scratch rather than tracking incremental
 * changes; it's simpler and fast enough for human typing speeds.
 */
static void line_redraw(const char *prompt, const char *buf, int len,
                        int cursor) {
  write(STDOUT_FILENO, ANSI_CLEAR_LINE, sizeof(ANSI_CLEAR_LINE) - 1);
  write(STDOUT_FILENO, prompt, strlen(prompt));
  write(STDOUT_FILENO, buf, len);

  int move_left = len - cursor;
  for (int i = 0; i < move_left; i++)
    write(STDOUT_FILENO, ANSI_CURSOR_LEFT, sizeof(ANSI_CURSOR_LEFT) - 1);
}

/* ------------------------------------------------------------------ */
/*  read_line — the main line editor                                   */
/* ------------------------------------------------------------------ */

/*
 * Reads one line of input with:
 *   - Left/Right arrows: move cursor within the line
 *   - Up/Down arrows:        navigate history
 *   - Backspace/Delete:      delete character before cursor
 *   - Home/End:              jump to start/end of line
 *   - Ctrl-D on empty line:  return NULL (EOF)
 *   - Ctrl-C:                clear the line
 *   - Enter:                 submit the line
 */
char *read_line(const char *prompt) {
  static int atexit_registered = 0;
  if (!atexit_registered) {
    atexit(raw_mode_atexit);
    atexit_registered = 1;
  }

  int bufsize = INPUT_BUFSIZE;
  char *buf = malloc(bufsize);
  if (!buf)
    return NULL;

  int len = 0;
  int cursor = 0;

  /* We keep a temporary copy of whatever the user was typing */
  char live_buf[INPUT_BUFSIZE] = {0};
  int live_len = 0;
  hist_pos = hist_len; /* "not browsing" sentinel */

  raw_mode_enter();
  write(STDOUT_FILENO, prompt, strlen(prompt));

  while (1) {
    if (len + 2 >= bufsize) {
      bufsize += INPUT_BUFSIZE;
      char *tmp = realloc(buf, bufsize);
      if (!tmp) {
        free(buf);
        raw_mode_exit();
        return NULL;
      }
      buf = tmp;
    }

    unsigned char c;
    int n = read(STDIN_FILENO, &c, 1);
    if (n <= 0) {
      free(buf);
      raw_mode_exit();
      return NULL;
    }

    if (c == KEY_ENTER || c == KEY_NEWLINE) {
      buf[len] = '\0';
      write(STDOUT_FILENO, "\r\n", 2);
      raw_mode_exit();
      return buf;
    }

    if (c == KEY_CTRL_D) {
      if (len == 0) {
        free(buf);
        raw_mode_exit();
        return NULL;
      }
      continue;
    }

    if (c == KEY_CTRL_C) {
      write(STDOUT_FILENO, "\r\n", 2);
      buf[0] = '\0';
      raw_mode_exit();
      return buf;
    }

    if (c == KEY_BACKSPACE || c == KEY_BACKSPACE2) {
      if (cursor > 0) {
        /* Shift everything after cursor one position left */
        memmove(buf + cursor - 1, buf + cursor, len - cursor);
        cursor--;
        len--;
        line_redraw(prompt, buf, len, cursor);
      }
      continue;
    }

    /* -------------------------------------------------------- */
    /* Escape sequences  (arrows, Home, End)                    */
    /*                                                           */
    /* Arrow keys send:  ESC [ A/B/C/D                          */
    /* Home:             ESC [ H   or   ESC [ 1 ~               */
    /* End:              ESC [ F   or   ESC [ 4 ~               */
    /* -------------------------------------------------------- */
    if (c == KEY_ESC) {
      unsigned char seq[3] = {0};

      /* Read the '[' */
      if (read(STDIN_FILENO, &seq[0], 1) <= 0)
        continue;
      if (seq[0] != '[')
        continue;

      /* Read the command byte */
      if (read(STDIN_FILENO, &seq[1], 1) <= 0)
        continue;

      /* Some sequences have an extra byte (e.g. "1~", "4~") */
      if (seq[1] >= '0' && seq[1] <= '9') {
        read(STDIN_FILENO, &seq[2], 1); /* consume the '~' */
      }

      switch (seq[1]) {

      /* --- Up arrow: go back in history ------------------- */
      case 'A':
        /* Save live input on first history keypress */
        if (hist_pos == hist_len) {
          memcpy(live_buf, buf, len);
          live_len = len;
        }
        if (hist_pos > 0) {
          hist_pos--;
          const char *entry = history_get(hist_pos);
          if (entry) {
            len = cursor = (int)strlen(entry);
            memcpy(buf, entry, len);
          }
        }
        line_redraw(prompt, buf, len, cursor);
        break;

      /* --- Down arrow: go forward in history -------------- */
      case 'B':
        if (hist_pos < hist_len) {
          hist_pos++;
          if (hist_pos == hist_len) {
            /* Restore what the user was typing */
            memcpy(buf, live_buf, live_len);
            len = cursor = live_len;
          } else {
            const char *entry = history_get(hist_pos);
            if (entry) {
              len = cursor = (int)strlen(entry);
              memcpy(buf, entry, len);
            }
          }
        }
        line_redraw(prompt, buf, len, cursor);
        break;

      /* --- Right arrow: move cursor right ----------------- */
      case 'C':
        if (cursor < len) {
          cursor++;
          write(STDOUT_FILENO, ANSI_CURSOR_RIGHT,
                sizeof(ANSI_CURSOR_RIGHT) - 1);
        }
        break;

      /* --- Left arrow: move cursor left ------------------- */
      case 'D':
        if (cursor > 0) {
          cursor--;
          write(STDOUT_FILENO, ANSI_CURSOR_LEFT, sizeof(ANSI_CURSOR_LEFT) - 1);
        }
        break;

      /* --- Home: jump to start of line -------------------- */
      case 'H':
      case '1':
        cursor = 0;
        line_redraw(prompt, buf, len, cursor);
        break;

      /* --- End: jump to end of line ----------------------- */
      case 'F':
      case '4':
        cursor = len;
        line_redraw(prompt, buf, len, cursor);
        break;

      default:
        break;
      }
      continue;
    }

    if (c >= 32 && c < 127) {
      /* Shift everything from cursor onwards one right */
      memmove(buf + cursor + 1, buf + cursor, len - cursor);
      buf[cursor] = (char)c;
      cursor++;
      len++;
      line_redraw(prompt, buf, len, cursor);
    }
  }
}
