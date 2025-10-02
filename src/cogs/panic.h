#ifndef PANIC_H
#define PANIC_H

enum PanicType {
    MEMORY_ALLOCATION_FAILURE,
    SYNTAX_ERROR,
    INVALID_ARGUMENT
};

typedef struct PanicData {
    int linenum;
    int charnum;
    bool printTraceback;
    char* traceback;
    char* message;
    int panicType; // PanicNormalPlains[PanicType]
} PanicData;

void BB_Panic(PanicData panic);

#endif