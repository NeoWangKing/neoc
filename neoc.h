#ifndef NEOC_H_
#define NEOC_H_

#ifndef NEOCDEF
#define NEOCDEF static inline
#endif

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdbool.h>
#include <string.h>

#ifndef NEOC_IMPLEMENTATION
#define NEOC_IMPLEMENTATION
#endif

#ifdef _WIN32
#   define WIN32_LEAN_AND_MEAN
#   include <windows.h>
#else
#   include <sys/types.h>
#   include <sys/wait.h>
#   include <unistd.h>
#endif

#define DA_INIT_CAP 256
#define da_append(da, item)                                                                 \
    do {                                                                                    \
        if ((da)->count >= (da)->capacity) {                                                \
            (da)->capacity = (da)->capacity == 0 ? DA_INIT_CAP : (da)->capacity*2;          \
            (da)->items = (__typeof__((da)->items))realloc((da)->items, (da)->capacity*sizeof(*(da)->items));        \
            assert((da)->items != NULL && "Buy more RAM lol");                              \
        }                                                                                   \
                                                                                            \
        (da)->items[(da)->count++] = (item);                                                \
    } while (0)
#define da_append_many(da, new_items, new_items_count)                                      \
    do {                                                                                    \
        if ((da)->count + new_items_count > (da)->capacity) {                               \
            if ((da)->capacity == 0) {                                                      \
                (da)->capacity = DA_INIT_CAP;                                               \
            }                                                                               \
            while ((da)->count + new_items_count > (da)->capacity) {                        \
                (da)->capacity *= 2;                                                        \
            }                                                                               \
            (da)->items = (__typeof__((da)->items))realloc((da)->items, (da)->capacity*sizeof(*(da)->items));        \
            assert((da)->items != NULL && "Buy more RAM lol");                              \
        }                                                                                   \
        memcpy((da)->items + (da)->count, new_items, new_items_count*sizeof(*(da)->items)); \
        (da)->count += new_items_count;                                                     \
    } while (0)

typedef struct {
    char *items;
    size_t count;
    size_t capacity;
} String_Builder;

#define sb_append_buf da_append_many
#define sb_append_cstr(sb, cstr)    \
    do {                            \
        const char *s = (cstr);     \
        size_t n = strlen(s);       \
        da_append_many(sb, s, n);   \
    } while (0)
#define sb_append_null(sb) da_append_many(sb, "", 1)

typedef struct {
    const char **items;
    size_t count;
    size_t capacity;
} CMD;

#define da_foreach(type, item, da) \
    for (type *(item) = (da)->items; (item) < (da)->items + (da)->count; (item)++)

NEOCDEF bool is_shell_safe_char(char x);
NEOCDEF bool is_shell_safe_cstr(const char *cstr);
NEOCDEF void shell_escape_cstr(String_Builder *sb, const char *cstr);
NEOCDEF void cmd_render(CMD cmd, String_Builder *render);
NEOCDEF void cmd_append_null(CMD *cmd, ...);

#ifdef _WIN32
typedef HANDLE Process;
#define INVALID_PROC NULL
#else
typedef int Process;
#define INVALID_PROC -1
#endif // _WIN32

NEOCDEF Process cmd_run_async(CMD cmd);
NEOCDEF bool proc_wait(Process p);
NEOCDEF bool cmd_run_sync(CMD cmd);

#define cmd_append(cmd, ...) cmd_append_null(cmd, __VA_ARGS__, NULL)

#endif // NEOC_H_

#ifdef NEOC_IMPLEMENTATION

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdbool.h>
#include <string.h>

NEOCDEF bool is_shell_safe_char(char x)
{
    // const char *unsafe = "@%+=:,./-_";
    const char *unsafe = " ";
    while (*unsafe != '\0') {
        if (*unsafe == x) return false;
        unsafe += 1;
    }
    return true;
}

NEOCDEF bool is_shell_safe_cstr(const char *cstr)
{
    while (*cstr != '\0') {
        if (!is_shell_safe_char(*cstr)) return false;
        cstr += 1;
    }
    return true;
}

NEOCDEF void shell_escape_cstr(String_Builder *sb, const char *cstr)
{
    if (is_shell_safe_cstr(cstr)) {
        sb_append_cstr(sb, cstr);
    } else {
        da_append(sb, '\'');
        sb_append_cstr(sb, cstr);
        da_append(sb, '\'');
    }
}

NEOCDEF void cmd_render(CMD cmd, String_Builder *render)
{
    da_foreach(const char *, arg, &cmd) {
        shell_escape_cstr(render, *arg);
        sb_append_cstr(render, " ");
    }
}

NEOCDEF void cmd_append_null(CMD *cmd, ...)
{
    va_list args;
    va_start(args, cmd);

    const char *arg = va_arg(args, const char*);
    while (arg != NULL) {
        da_append(cmd, arg);
        arg = va_arg(args, const char*);
    }

    va_end(args);
    (void) cmd;
}

NEOCDEF Process cmd_run_async(CMD cmd)
{
    String_Builder sb = {0};
    cmd_render(cmd, &sb);
    sb_append_null(&sb);
    fprintf(stderr, "[CMD] %s\n", sb.items);

    pid_t cpid = fork();
    if (cpid < 0) {
        fprintf(stderr, "[ERROR] Could not fork child process: %s\n", strerror(errno));
        free(sb.items);
        return INVALID_PROC;
    }

    if (cpid == 0) {
        if (execvp(cmd.items[0], (char * const*) cmd.items) < 0) {
            fprintf(stderr, "[ERROR] Could not exec child process: %s\n", strerror(errno));
            free(sb.items);
            exit(1);
        }
        assert(0 && "unreachable");
    }

    free(sb.items);
    return cpid;
}

NEOCDEF bool proc_wait(Process p)
{
    for (;;) {
        int wstatus = 0;
        if (waitpid(p, &wstatus, 0) < 0) {
            fprintf(stderr, "[ERROR] could not wait on command (pid %d): %s\n", p, strerror(errno));
            return false;
        }

        if (WIFEXITED(wstatus)) {
            int exit_status = WEXITSTATUS(wstatus);
            if (exit_status != 0) {
                fprintf(stderr, "[ERROR] command exited with code %d\n", exit_status);
                return false;
            }

            break;
        }

        if (WIFSIGNALED(wstatus)) {
            fprintf(stderr, "[ERROR] command process was terminated by %s", strsignal(WTERMSIG(wstatus)));
            return false;
        }
    }
    return true;
}

NEOCDEF bool cmd_run_sync(CMD cmd)
{
    Process p = cmd_run_async(cmd);
    if (p == INVALID_PROC) return false;
    return proc_wait(p);
}
#endif // NEOC_IMPLEMENTATION
