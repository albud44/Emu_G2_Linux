/*
 * log.h - ck-linux's messages, all on stderr (ck-linux.sh appends them
 * to ~/.local/share/ck-linux/ck-linux.log).
 */
#ifndef LOG_H
#define LOG_H

void logmsg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void fatal(const char *fmt, ...)
    __attribute__((format(printf, 1, 2), noreturn));
/* -v: 1 more messages, 2 every frame of the link */
extern int log_verbose;

/* The prefix of the messages ("ck-linux") and the folder name under
   ~/.config and ~/.local/share ("ck-linux"), from main.c. */
extern const char prog_name[];
extern const char prog_dir[];

#endif
