#ifndef SOL_ERROR_H
#define SOL_ERROR_H

#include "sf/str.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#ifndef _WIN32
    #define TUI_CLR  "\x1b[0m"
    #define TUI_ERR  "\x1b[1;31m"  // bright red
    #define TUI_INFO "\x1b[94m"    // light blue
    #define TUI_UL   "\x1b[4m"
    #define TUI_BLD  "\x1b[1m"
    #define TUI_ITL  "\x1b[3m"
#else
    #define TUI_CLR  ""
    #define TUI_ERR  ""
    #define TUI_INFO ""
    #define TUI_UL   ""
    #define TUI_BLD  ""
    #define TUI_ITL  ""
#endif

#define LOG_FORMAT TUI_BLD TUI_INFO "LOG " TUI_CLR TUI_BLD "|" TUI_CLR " %s\n"
#define LOG_ERR_FORMAT TUI_BLD TUI_ERR "ERR " TUI_CLR TUI_BLD "|" TUI_CLR " %s\n"
#define ERR_FORMAT TUI_BLD TUI_ERR "ERR " TUI_CLR TUI_BLD "|" TUI_CLR " %s: %s\n"

/// Loading errors from error.def
typedef enum {
#define ERR(prefix, name, desc) FC_##prefix##_##name,
#include "error.def"
#undef ERR
    FC_ERR_COUNT
} fc_errkind;

typedef struct {
    const char *name;
    const char *desc;
} fc_errinfo;
extern const fc_errinfo FC_ERR_STRINGS[FC_ERR_COUNT];

typedef struct {
    fc_errkind kind;
    sf_str specific;
} fc_error;
#define fc_err_string(err) (err.specific.len ? err.specific.c_str : FC_ERR_STRINGS[(err.kind)].desc)
#define fc_err_name(err) (err.specific.len ? err.specific.c_str : FC_ERR_STRINGS[(err.kind)].name)
static inline fc_error fc_err(fc_errkind kind, sf_str specific) {
    return (fc_error){kind, specific};
}

#define EXPECTED_NAME fc_ex
#define EXPECTED_E fc_error
#include <sf/containers/expected.h>

#if defined(__GNUC__) || defined(__clang__)
    #define FC_PRINTF_FORMAT(fmt, args) \
        __attribute__((format(printf, fmt, args)))
#else
    #define FC_PRINTF_FORMAT(fmt, args)
#endif
void fc_log(FILE *stream, const char *format, ...) FC_PRINTF_FORMAT(2, 3);
void fc_log_err(FILE *stream, const char *format, ...) FC_PRINTF_FORMAT(2, 3);

static inline void fc_err_print(FILE *stream, fc_error error) {
    fprintf(stream, ERR_FORMAT, fc_err_name(error), fc_err_string(error));
}

#endif
