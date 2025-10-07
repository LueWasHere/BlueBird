#include "lexer.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>

#include "../cogs/panic.h"
#include "../cogs/verbose.h"

#define MAX_LINE 1024*1024 // If your program's lines are more than 1 MiB, you have a problem

TokenCollection LexFile(char* filePath, bool verbose) {
    TokenCollection resCollection = (TokenCollection){ NULL, 0 };
    char* lastLine = malloc(1);
    lastLine[0] = '\0';
    int peakBufferUsage = 0;
    int line_num = 1;
    
    FILE *file = fopen(filePath, "r");
    if (file == NULL) {
        BB_Panic((PanicData){ true, 0, 0, filePath, NULL, NULL, strerror(errno), FILE_IO_ERROR });
    }

    char buffer[MAX_LINE];
    while (fgets(buffer, sizeof(buffer), file)) {
        if (verbose) {
            setCursorPosition(1, 1);
            ClearTerminal();
            printf("\n%s%d | %s", lastLine, line_num, buffer);
        }
        
        if ((int)strlen(buffer) > peakBufferUsage && verbose) peakBufferUsage = strlen(buffer);
        
        line_num++;
        char line_num_string[20];
        sprintf(line_num_string, "%d", line_num);
        char* nlastLine = malloc(strlen(buffer)+strlen(line_num_string)+4);
        if (!nlastLine) {
            BB_Panic((PanicData){ false, line_num, 0, filePath, BuildTraceback(lastLine, buffer, line_num, 0, "Memory allocation failed here"), NULL, strerror(errno), MEMORY_ALLOCATION_FAILURE });
        }
        sprintf(nlastLine, "%d | %s", line_num-1, buffer);
        free(lastLine);
        lastLine = nlastLine;
    }

    if (ferror(file)) {
        BB_Panic((PanicData){ false, line_num, 0, filePath, BuildTraceback(lastLine, buffer, line_num, 0, "Error here"), NULL, strerror(errno), FILE_IO_ERROR });
    }

    fclose(file);

    if (verbose) printf("Peak buffer usage: %d bytes | %d%% of %d bytes\n", peakBufferUsage, peakBufferUsage / MAX_LINE, MAX_LINE);

    return resCollection;
}