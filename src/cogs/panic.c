// ---- Include main header ----
#include "panic.h"

// ---- Global includes ----
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// ---- Helpers (Not defined in header) ----
// --- Detect Platform ---
#if defined(_WIN32) || defined(_WIN64)
    char* os = "Windows";
#elif defined(__linux__)
    char* os = "Linux";
#elif defined(__APPLE__) && defined(__MACH__)
    char* os = "macOS";
#elif defined(__unix__)
    char* os = "Unix";
#endif

// --- Detect Architecture ---
#if defined(__x86_64__) || defined(_M_X64)
    char* arch = "x86_64";
#elif defined(__i386__) || defined(_M_IX86)
    char* arch = "x86";
#elif defined(__aarch64__)
    char* arch = "ARM64";
#elif defined(__arm__) || defined(_M_ARM)
    char* arch = "ARM";
#elif defined(__ppc64__)
    char* arch = "PPC64";
#elif defined(__ppc__)
    char* arch = "PPC";
#endif

char* PanicNormalPlains[] = { "MemoryAllocationFailure",
                              "SyntaxError",
                              "InvalidArgument",
                              "InvalidPanicType",
                              "NoInputFile",
                              "FileIOError" };
size_t NumberOfPanicPlains = sizeof(PanicNormalPlains) / sizeof(PanicNormalPlains[0]);

int count_lines(const char *str) {
    int lines = 0;

    if (str == NULL || *str == '\0') {
        return 0;  // empty string has 0 lines
    }

    while (*str) {
        if (*str == '\n') {
            lines++;
        }
        str++;
    }

    return lines + 1; // add one for the last line
}

// ---- Header definitions ----
void BB_Panic(PanicData panic) {
    if (panic.panicType > (int)NumberOfPanicPlains || panic.panicType < 0) {
        PanicData newPanic;
        newPanic.compact = panic.compact;
        newPanic.backtrace = panic.backtrace;
        newPanic.traceback = panic.traceback;
        newPanic.filepath = panic.filepath;
        newPanic.panicType = INVALID_PANIC_TYPE;
        newPanic.charnum = panic.charnum;
        newPanic.linenum = panic.linenum;
        
        size_t newMessageLength = strlen(PanicNormalPlains[INVALID_PANIC_TYPE]) + strlen(panic.message);
        
        newPanic.message = malloc(newMessageLength + 1);
        if (!newPanic.message) newPanic = (PanicData){ panic.compact, panic.linenum, panic.charnum, panic.filepath, panic.traceback, panic.backtrace, "Internal error, failed to allocate memory while handling invalid panic", MEMORY_ALLOCATION_FAILURE};
        else {
            snprintf(newPanic.message, newMessageLength, "Invalid panic message: %s", panic.message);
            newPanic.message[newMessageLength-1] = '\0';
        }

        panic = newPanic;
    }

    printf("✗ PANIC [BB%04d %s]  %s:%d:%d", panic.panicType, PanicNormalPlains[panic.panicType], (panic.filepath ? panic.filepath : "unknown_file.bb"), panic.linenum, panic.charnum);
    if (!panic.compact) printf("\n\n");
    else printf("  |  ");
    printf("%s\n", (panic.message ? panic.message : "-- No message --"));

    if (panic.compact) exit(EXIT_FAILURE);
    
    printf("\tTraceback:\n");
    printf("%s", (panic.traceback ? panic.traceback : "\t\t-- None --\n"));

    printf("\tBacktrace:\n");
    printf("%s", (panic.backtrace ? panic.backtrace : "\t\t-- None --\n"));

    printf("Env: BlueBird v%s • %s-%s\n", BLUEBIRD_VERSION, os, arch);

    exit(EXIT_FAILURE); 
}

char* BuildTraceback(char* context, char* offender, int linenum, int charnum, char* message) {
    char* formattedContext;
    char* fullTraceback;
    
    if (context) {
        int numberOfLinesInContext = count_lines(context);

        if (numberOfLinesInContext == 0) {
            size_t context_length = strlen(context);

            formattedContext = malloc(context_length+1);
            if (!formattedContext) BB_Panic((PanicData){ false, linenum, charnum, "Internal Error", NULL, NULL, "Internal error, failed to allocate memory while formatting traceback context", MEMORY_ALLOCATION_FAILURE});

            sprintf(formattedContext, "%d | %s", linenum-1, context);
            formattedContext[context_length-1] = '\0';
        } else if (numberOfLinesInContext != 0) {
            /*char* line = strtok(context, "\n");
            int loc_line_num = 0;

            while (line != NULL) {
                size_t line_len = strlen(line);

                char line_num_string[20]; // Twenty chars holds the biggest 64-bit number
                sprintf(line_num_string, "%d", linenum-loc_line_num);

                char* next_append = malloc(line_len+29+1);
                if (!next_append) BB_Panic((PanicData){ false, linenum, charnum, "Internal Error", NULL, NULL, "Internal error, failed to allocate memory while formatting traceback context", MEMORY_ALLOCATION_FAILURE});

                next_append[line_len+29] = '\0';

                sprintf(next_append, "\t\t%s | %s\n", line_num_string, line);
                
                char* formattedContext = realloc(formattedContext, line_len+23);
                if (!formattedContext) BB_Panic((PanicData){ false, linenum, charnum, "Internal Error", NULL, NULL, "Internal error, failed to allocate memory while building error traceback.", MEMORY_ALLOCATION_FAILURE});
                
                strcat(formattedContext, next_append);

                line = strtok(NULL, "\n");
            }*/

            formattedContext = "(TMP TRACEBACK)";
        }
    } else {
        formattedContext = "";
    }

    char line_num_string[20]; // Twenty chars holds the biggest 64-bit number
    sprintf(line_num_string, "%d", linenum);

    size_t contextLen = strlen(formattedContext);
    size_t offenderLen = strlen(offender);
    fullTraceback = malloc(contextLen+offenderLen+13+charnum+strlen(line_num_string)+strlen(message)+1);
    if (!formattedContext) BB_Panic((PanicData){ false, linenum, charnum, "Internal Error", NULL, NULL, "Internal error, failed to allocate memory while formatting traceback context", MEMORY_ALLOCATION_FAILURE});
    
    //fullTraceback[contextLen+offenderLen+11+(charnum+strlen(line_num_string)+6)] = '\0';
    sprintf(fullTraceback, "%s\t\t%d | %s\n\t\t%*s^ %s\n", formattedContext, linenum, offender, charnum+(int)strlen(line_num_string)+3, "", message);

    return fullTraceback;
}