#ifndef PANIC_H
#define PANIC_H

#include <stdbool.h>

#define BLUEBIRD_VERSION "0.1.0"

enum PanicType {
    MEMORY_ALLOCATION_FAILURE,
    SYNTAX_ERROR,
    INVALID_ARGUMENT,
    INVALID_PANIC_TYPE,
    NO_INPUT_FILE,
    FILE_IO_ERROR
};

typedef struct PanicData {
    bool compact;
    int linenum;
    int charnum;
    char* filepath;
    char* traceback;
    char* backtrace;
    char* message;
    int panicType; // PanicNormalPlains[PanicType]
} PanicData;

void BB_Panic(PanicData panic);
// Note: "context" is X amount of lines before the panic, "offender" is the line that actually caused the error.
char* BuildTraceback(char* context, char* offender, int linenum, int charnum, char* message);

#endif