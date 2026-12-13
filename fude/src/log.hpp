#pragma once

// All program output goes through here. Log messages go to stderr with a prefix; results that
// scripts read go to stdout through log_output. Every function appends a newline. The GUI has
// no console: run it with stderr redirected to see its messages.

void log_info(const char* format, ...);

void log_warning(const char* format, ...);

void log_error(const char* format, ...);

// Program result to stdout, no prefix.
void log_output(const char* format, ...);
