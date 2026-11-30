#include "log.h"

const fc_errinfo FC_ERR_STRINGS[FC_ERR_COUNT] = {
#define ERR(prefix, name, desc) {#prefix "_" #name, desc},
#include "error.def"
#undef ERR
};

void fc_log(FILE *stream, const char *format, ...) {
    va_list arglist;

    va_start(arglist, format);
    const size_t size =
        (size_t)vsnprintf(NULL, 0, format, arglist);
    va_end(arglist);

    char *fmt = calloc(1, size + 1);
    va_start(arglist, format);
    vsnprintf(fmt, size + 1, format, arglist);
    va_end(arglist);

    fprintf(stream, LOG_FORMAT, fmt);
}

void fc_log_err(FILE *stream, const char *format, ...) {
    va_list arglist;

    va_start(arglist, format);
    const size_t size =
        (size_t)vsnprintf(NULL, 0, format, arglist);
    va_end(arglist);

    char *fmt = calloc(1, size + 1);
    va_start(arglist, format);
    vsnprintf(fmt, size + 1, format, arglist);
    va_end(arglist);

    fprintf(stream, LOG_ERR_FORMAT, fmt);
}
