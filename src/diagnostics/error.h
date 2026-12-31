#pragma once

// The CLI owns the source for the whole compilation and execution.
void diagnostic_source(const char *filename, const char *source);
void diagnostic_warning(int offset, const char *format, ...);
void diagnostic_error(int offset, const char *format, ...);
_Noreturn void fail(int offset, const char *format, ...);
