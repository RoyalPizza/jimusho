#include "log.hpp"

#include <cstdarg>
#include <cstdio>

static void write_line(FILE* stream, const char* prefix, const char* format, va_list args);

void log_info(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    write_line(stderr, "info: ", format, args);
    va_end(args);
}

void log_warning(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    write_line(stderr, "warning: ", format, args);
    va_end(args);
}

void log_error(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    write_line(stderr, "error: ", format, args);
    va_end(args);
}

void log_output(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    write_line(stdout, "", format, args);
    va_end(args);
}

static void write_line(FILE* stream, const char* prefix, const char* format, va_list args)
{
    fputs(prefix, stream);
    vfprintf(stream, format, args);
    fputc('\n', stream);
    fflush(stream);
}
