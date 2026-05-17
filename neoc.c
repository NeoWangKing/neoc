#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdbool.h>
#include <string.h>

#define NEOC_IMPLEMENTATION
#include "neoc.h"

typedef enum {
    PLATFORM_LINUX,
    PLATFORM_MINGW_WIN32,
} PLATFORM;

// LINES pkg_config(unsigned int flags, const char *pkg_name, LINES *args)
// {
//     CMD cmd = {0};
//     cmd_append(&cmd, "pkg-config");
//     /// ...
// }
//
// LINES args;
// if (!pkg_config(CFLAGS | LIBS, "raylib", &args)) return 0;
// cmd_append_lines(&cmd, args);

void cmd_compiler(CMD *cmd, PLATFORM platform)
{
    if (platform == PLATFORM_MINGW_WIN32){
        cmd_append(cmd, "x86_64-w64-mingw32-gcc");
    } else {
        cmd_append(cmd, "clang");
    }
}

void cflags(CMD *cmd, PLATFORM platform)
{
    cmd_append(cmd, "-Wall", "-Wextra", "-ggdb");
    (void) platform;
}

void src(CMD *cmd, PLATFORM platform)
{
    cmd_append(cmd, "main.c");
    (void)platform;
}

void link_lib(CMD *cmd, PLATFORM platform)
{
    cmd_append(cmd, "-lm");
    (void) platform;
}

char *shift_args(int *argc, char ***argv)
{
    assert(*argc > 0);
    char *result = **argv;
    (*argv) += 1;
    (*argc) -= 1;
    return result;
}

int main(int argc, char **argv)
{
    const char *program = shift_args(&argc, &argv);
    PLATFORM platform = PLATFORM_LINUX;
    if (argc > 0) {
        const char *subcmd = shift_args(&argc, &argv);
        if (strcmp(subcmd, "win32") == 0) {
            platform = PLATFORM_MINGW_WIN32;
        } else {
            fprintf(stderr, "[ERROR] unknown subcommand %s\n", subcmd);
            return 1;
        }
    }


    CMD cmd = {0};
    cmd_compiler(&cmd, platform);
    cflags(&cmd, platform);
    cmd_append(&cmd, "-o", "main");
    src(&cmd, platform);
    link_lib(&cmd, platform);

    // String_Builder stdout = {0};
    
    if (!cmd_run_sync(cmd)) return 1;
    return 0;
}
