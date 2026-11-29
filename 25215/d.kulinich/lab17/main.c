#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <ctype.h>
#include <errno.h>

#define MAX_LINE 40
#define CTRL_D   0x04  // ASCII EOT
#define CTRL_W   0x17  // ASCII ETB

int write_all(int fd, const char *buf, size_t len) {
    size_t written = 0;
    while (written < len) {
        ssize_t res = write(fd, buf + written, len - written);
        if (res == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        written += (size_t)res;
    }
    return 0;
}

int erase_chars(size_t count) {
    for (size_t i = 0; i < count; i++) {
        if (write_all(STDOUT_FILENO, "\b \b", 3) == -1) {
            return -1;
        }
    }
    return 0;
}

int main(void) {
    struct termios orig_tty, new_tty;
    cc_t erase_ch, kill_ch;
 
    if (!isatty(STDIN_FILENO)) {
        perror("stdin not a terminal");
        return 1;
    }

    if (tcgetattr(STDIN_FILENO, &orig_tty) == -1) {
        perror("tcgetattr");
        return 1;
    }

    erase_ch = orig_tty.c_cc[VERASE];
    kill_ch  = orig_tty.c_cc[VKILL];

    new_tty = orig_tty;
    new_tty.c_lflag &= ~(ICANON | ECHO | ISIG);
    new_tty.c_cc[VMIN]  = 1; 
    new_tty.c_cc[VTIME] = 0; 
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &new_tty) == -1) {
        perror("tcsetattr");
        return 1;
    }

    int running = 1;
    size_t len = 0;
    char in_buf[64];
    char line[MAX_LINE];

    while (running) {
        ssize_t n = read(STDIN_FILENO, in_buf, sizeof in_buf);
        if (n == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("read");
            break;
        }
        if (n == 0) {
            break;
        }

        for (ssize_t i = 0; i < n; i++) {
            unsigned char ch = (unsigned char)in_buf[i];

            // Rule 5
            if (ch == CTRL_D && len == 0) {
                running = 0;
                break;
            }

            // Rule 2
            if (ch == erase_ch) {
                if (len > 0) {
                    len--;
                    if (erase_chars(1) == -1) {
                        perror("write");
                        running = 0;
                        break;
                    }
                }
                continue;
            }

            // Rule 3
            if (ch == kill_ch) {
                if (erase_chars(len) == -1) {
                    perror("write");
                    running = 0;
                    break;
                }
                len = 0;
                continue;
            }

            // Rule 4
            if (ch == CTRL_W) {
                size_t old_len = len;

                while (len > 0 && line[len - 1] == ' ') {
                    len--;
                }

                while (len > 0 && line[len - 1] != ' ') {
                    len--;
                }

                if (erase_chars(old_len - len) == -1) {
                    perror("write");
                    running = 0;
                    break;
                }
                continue;
            }

            if (ch == '\n') {
                if (write_all(STDOUT_FILENO, "\n", 1) == -1) {
                    perror("write");
                    running = 0;
                    break;
                }
                len = 0;
                continue;
            }

            // Rule 1 and 7
            if (isprint(ch)) {
                if (len < MAX_LINE) {
                    line[len++] = (char)ch;
                    if (write_all(STDOUT_FILENO, (const char *)&ch, 1) == -1) {
                        perror("write");
                        running = 0;
                        break;
                    }
                } else {
                    if (ch == ' ' || line[MAX_LINE - 1] == ' ') {
                        if (write_all(STDOUT_FILENO, "\n", 1) == -1) {
                            perror("write");
                            running = 0;
                            break;
                        }
                        line[0] = (char)ch;
                        len = 1;
                        if (write_all(STDOUT_FILENO, line, 1) == -1) {
                            perror("write");
                            running = 0;
                            break;
                        }
                    } else {
                        size_t word_start = MAX_LINE;
                        while (word_start > 0 && line[word_start - 1] != ' ') {
                            word_start--;
                        }

                        if (word_start == 0) {
                            if (write_all(STDOUT_FILENO, "\n", 1) == -1) {
                                perror("write");
                                running = 0;
                                break;
                            }
                            line[0] = (char)ch;
                            len = 1;
                            if (write_all(STDOUT_FILENO, line, 1) == -1) {
                                perror("write");
                                running = 0;
                                break;
                            }
                        } else {
                            size_t word_len = MAX_LINE - word_start;
                            if (erase_chars(word_len) == -1 ||
                                write_all(STDOUT_FILENO, "\n", 1) == -1) {
                                perror("write");
                                running = 0;
                                break;
                            }
                            memmove(line, line + word_start, word_len);
                            line[word_len] = (char)ch;
                            len = word_len + 1;
                            if (write_all(STDOUT_FILENO, line, len) == -1) {
                                perror("write");
                                running = 0;
                                break;
                            }
                        }
                    }
                }
                continue;
            }

            // Rule 6
            if (write_all(STDOUT_FILENO, "\a", 1) == -1) {
                perror("write");
                running = 0;
                break;
            }
        }
    }

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_tty) == -1) {
        perror("tcsetattr restore");
        return 1;
    }

    return 0;
}