#include "lexer.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <ctype.h>

#include "../cogs/panic.h"
#include "../cogs/verbose.h"

#define MAX_LINE 1024*1024 // If your program's lines are more than 1 MiB, you have a problem

char* delimeters[] = { "(", ")", "{", "}", "[", "]",
                       ",", ":", ".", "\"", "'", ";" };
int number_of_delimeters = sizeof(delimeters) / sizeof(delimeters[0]);

char* logic[]      = { "<", ">", ">=", "<=", "+", "-", 
                       "/", "//", "%%", "*", "**", "!", 
                       "&", "|", "^", "!|", "!&" "@",
                       "=>", "=<", "==", "=", "->" };
int number_of_logic = sizeof(logic) / sizeof(logic[0]);

char* keywords[]   = { "in", "and", "or", "not", "if",
                       "while", "for", "switch", "case", "fn",
                       "mut", "imut", "pub", "priv", "class",
                       "ref", "this", "super", "guard", "else",
                       "elif", "panic", "throw", "try", "on", 
                       "finally", "capture", "as" };
int number_of_keywords = sizeof(keywords) / sizeof(keywords[0]);

bool _CheckInCollection(char* collection[], int collectionSize, char* value) {
    for (int i = 0; i < collectionSize; i++) {
        if (!strcmp(collection[i], value)) return true;
    }

    return false;
}

Token* _AllocateNewToken(TokenCollection* tokenCollection) {
    Token *newTokenArray = realloc(tokenCollection->collectedTokens, sizeof(Token)*(tokenCollection->numberOfTokens+1));

    if (newTokenArray) {
        tokenCollection->collectedTokens = newTokenArray;

        tokenCollection->numberOfTokens++;
        return &tokenCollection->collectedTokens[tokenCollection->numberOfTokens - 1];
    }

    // TODO: PANIC!!
    printf("PANIC!!!");

    return NULL; // TMP, Silence warn;
}

void _AddTokenToCollection(char* raw, int tokenType, TokenCollection* collection) {
    Token* resToken = _AllocateNewToken(collection);

    resToken->tokenRaw = malloc(strlen(raw) + 1);
    strcpy(resToken->tokenRaw, raw);

    resToken->tokenType = tokenType;

    return;
}

void _AddWordToCollectionIfNotEmpty(char** word, int* length, TokenCollection* collection) {
    if (*length != 0) {
        Token* resToken = _AllocateNewToken(collection);

        resToken->tokenRaw = malloc(*length + 1);
        strcpy(resToken->tokenRaw, *word);

        if (_CheckInCollection(keywords, number_of_keywords, *word)) resToken->tokenType = NAMED_OPERATOR;
        else resToken->tokenType = WORD;

        memset(*word, '\0', *length);
        *length = 0;
    }

    return;
}

TokenCollection LexFile(char* filePath, bool verbose) {
    TokenCollection resCollection = (TokenCollection){ NULL, 0 };
    TokenCollection simpleTokens = (TokenCollection){ NULL, 0 };
    char* lastLine = malloc(1);
    lastLine[0] = '\0';
    int peakBufferUsage = 0;
    int line_num = 1;
    
    FILE *file = fopen(filePath, "r");
    if (file == NULL) {
        BB_Panic((PanicData){ true, 0, 0, filePath, NULL, NULL, strerror(errno), FILE_IO_ERROR });
    }

    char* build_word = malloc(MAX_LINE);
    int build_length = 0;
    char* build_word_pointer = &build_word;

    bool build_string = false;
    bool build_with_single = false;

    memset(build_word, '\0', MAX_LINE);

    bool inComment = false;
    bool inMultilineComment = false;

    char buffer[MAX_LINE];
    while (fgets(buffer, sizeof(buffer), file)) {
        if (verbose) {
            setCursorPosition(1, 1);
            ClearTerminal();
            printf("\n%s%d | %s", lastLine, line_num, buffer);
        }

        // Actual token parsing
        char tripleCheck[] = {0, 0, 0, 0};
        char doubleCheck[] = {0, 0, 0};
        char singleCheck[] = {0, 0};

        for (int i = 0; i < MAX_LINE; i++) {
            if (!buffer[i]) break;

            tripleCheck[0] = buffer[i]; tripleCheck[1] = buffer[i+1]; tripleCheck[2] = buffer[i+2]; tripleCheck[3] = '\0';
            doubleCheck[0] = buffer[i]; doubleCheck[1] = buffer[i+1]; doubleCheck[2] = '\0';
            singleCheck[0] = buffer[i]; singleCheck[1] = '\0';

            if (!strcmp(tripleCheck, "###")) inMultilineComment = (inMultilineComment ^ 1);
            else if (!strcmp(singleCheck, "#")) inComment = true;
            if (inMultilineComment) inComment = true;

            bool foundToken = false;

            if (!inComment && !build_string) {
                // First, check for a delimeter in order of length
                //if (_CheckInCollection(delimeters, number_of_delimeters, tripleCheck)) { _AddTokenToCollection(tripleCheck, DELIMETER, &simpleTokens); }
                //else if (_CheckInCollection(delimeters, number_of_delimeters, doubleCheck)) { _AddTokenToCollection(doubleCheck, DELIMETER, &simpleTokens); }
                
                // Delimeters can only be single for now...
                if (_CheckInCollection(delimeters, number_of_delimeters, singleCheck)) { 
                    _AddWordToCollectionIfNotEmpty(build_word_pointer, &build_length, &simpleTokens); 
                    _AddTokenToCollection(singleCheck, DELIMETER, &simpleTokens); 
                    foundToken = true; 

                    if (!strcmp("\"", singleCheck)) {
                        build_string = true;
                        build_with_single = false;
                    } else if (!strcmp("'", singleCheck)) {
                        build_string = true;
                        build_with_single = true;
                    }
                }
                
                // Then check for logicals in order of length
                //if (_CheckInCollection(delimeters, number_of_delimeters, tripleCheck)) { _AddTokenToCollection(tripleCheck, DELIMETER, &simpleTokens); }
                
                // Logicals can only be single or double for now...
                if (_CheckInCollection(logic, number_of_logic, doubleCheck) && !foundToken) { 
                    _AddWordToCollectionIfNotEmpty(build_word_pointer, &build_length, &simpleTokens); 
                    _AddTokenToCollection(doubleCheck, LOGIC_OPERATOR, &simpleTokens); 
                    foundToken = true; 
                    i++; // Avoid reclassification of token (if applicable) in second slot of doubleCheck 
                }
                else if (_CheckInCollection(logic, number_of_logic, singleCheck) && !foundToken) { 
                    _AddWordToCollectionIfNotEmpty(build_word_pointer, &build_length, &simpleTokens); 
                    _AddTokenToCollection(singleCheck, LOGIC_OPERATOR, &simpleTokens); 
                    foundToken = true; 
                }
                
                // Finally, handle word logic
                if (!foundToken && strcmp(singleCheck, "\r") && strcmp(singleCheck, "\n") && strcmp(singleCheck, " ") && !build_string) {
                    strcat(build_word, singleCheck);
                    build_length++;
                } else if (!foundToken && (!strcmp(singleCheck, "\r") || !strcmp(singleCheck, "\n") || !strcmp(singleCheck, " ")) && !build_string) {
                    _AddWordToCollectionIfNotEmpty(build_word_pointer, &build_length, &simpleTokens);
                }
            } else if (!strcmp(doubleCheck, "\n") && !inMultilineComment) inComment = false;
            else if (build_string) {
                if (!strcmp("'", singleCheck) && build_with_single) { 
                    _AddWordToCollectionIfNotEmpty(build_word_pointer, &build_length, &simpleTokens); 
                    build_string = false;
                    _AddTokenToCollection(singleCheck, DELIMETER, &simpleTokens);
                } else if (!strcmp("\"", singleCheck) && !build_with_single) {
                    _AddWordToCollectionIfNotEmpty(build_word_pointer, &build_length, &simpleTokens); 
                    build_string = false;
                    _AddTokenToCollection(singleCheck, DELIMETER, &simpleTokens);
                } else {
                    strcat(build_word, singleCheck);
                    build_length++;
                }
            }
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

    free(build_word);

    if (ferror(file)) {
        BB_Panic((PanicData){ false, line_num, 0, filePath, BuildTraceback(lastLine, buffer, line_num, 0, "Error here"), NULL, strerror(errno), FILE_IO_ERROR });
    }

    fclose(file);

    if (verbose) printf("Peak buffer usage: %d bytes | %d%% of %d bytes\n", peakBufferUsage, peakBufferUsage / MAX_LINE, MAX_LINE);

    return simpleTokens;
}