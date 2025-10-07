// ---- Include main header ----
#include "arg_parser.h"

// ---- Global includes ----
#include <stdlib.h>
#include <string.h>

// ---- Local includes ----
#include "panic.h"

// ---- Helpers (Not defined in header) ----
ValidArgument validArgs[] = { (ValidArgument){ "Prints the help message", "-h", "--help", false, HELP_MESSAGE },
                              (ValidArgument){ "Prints the version number", "-v", "--version", false, VERSION_MESSAGE },
                              (ValidArgument){ "Enables verbose output", "-vb", "--verbose", false, VERBOSE }, 
                              (ValidArgument){ "Specifies input file", "-f", "--file", false, INPUT_PATH }, 
                              (ValidArgument){ "Specifies output file for JIT with the BlueBird virtual machine", "-o", "--output", false, OUTPUT_PATH } };
size_t numberOfValidArgs = sizeof(validArgs) / sizeof(validArgs[0]);

ValidArgument CheckIsValidArg(char* argument) {
    for (size_t i = 0; i < numberOfValidArgs; i++) { 
        if (!strcmp(argument, validArgs[i].longForm) || !strcmp(argument, validArgs[i].shortForm)) return validArgs[i];
    }

    return (ValidArgument){ NULL, NULL, NULL, false, INVALID };
}

char* formatCallString(int argc, char* argv[]) {
    size_t resSize = 1;
    char* res;

    for (int i = 0; i < argc; i++) {
        resSize += strlen(argv[i]);
        resSize++;
    }

    res = malloc(resSize);
    if (!res) BB_Panic((PanicData){ false, 0, 0, "Internal Error", NULL, NULL, "Internal error, failed to allocate memory while formatting call string", MEMORY_ALLOCATION_FAILURE});

    for (int i = 0; i < argc; i++) {
        strcat(res, argv[i]);
        strcat(res, " ");
    }

    res[resSize] = '\0';

    return res;
}

int getArgumentPosition(int argc, char* argv[], char* argument) {
    int position = 0;

    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], argument)) return position;

        position += strlen(argv[i]);
        position++;
    }

    return 0;
}

// ---- Header definitions ----
args ParseArgs(int argc, char* argv[]) {
    args resArgs = (args){ false, false, NULL, NULL, false };

    for (int i = 1; i < argc; i++) {
        ValidArgument recentArg = CheckIsValidArg(argv[i]);
        
        if (recentArg.arg_number == INVALID && resArgs.inputPath == NULL)
            resArgs.inputPath = argv[i];
        else {
            switch (recentArg.arg_number) {
                case INVALID:
                    int charnum = getArgumentPosition(argc, argv, argv[i]);
                    BB_Panic((PanicData){ false, 0, charnum+1, 
                                        "(CLI Arguments)", 
                                        BuildTraceback(
                                            NULL, 
                                            formatCallString(argc, argv),
                                            0,
                                            charnum,
                                            "This argument is invalid"
                                        ), 
                                        NULL,
                                        "Unknown argument present when calling executable",
                                        INVALID_ARGUMENT });
                    break;
                case HELP_MESSAGE:
                    resArgs.helpMessage = true;
                    break;
                case VERSION_MESSAGE:
                    resArgs.versionMessage = true;
                    break;
                case INPUT_PATH:
                    if (resArgs.inputPath) {
                        int charnum = getArgumentPosition(argc, argv, argv[i]);
                        BB_Panic((PanicData){ false, 0, charnum+1, 
                                            "(CLI Arguments)", 
                                            BuildTraceback(
                                                NULL, 
                                                formatCallString(argc, argv),
                                                0,
                                                charnum,
                                                "File specification invalid"
                                            ), 
                                            NULL,
                                            "Input file has already been specified",
                                            INVALID_ARGUMENT });
                    }
                    if ((i + 1) > argc - 1) {
                        int charnum = getArgumentPosition(argc, argv, argv[i]);
                        BB_Panic((PanicData){ false, 0, charnum+1, 
                                            "(CLI Arguments)", 
                                            BuildTraceback(
                                                NULL, 
                                                formatCallString(argc, argv),
                                                0,
                                                charnum,
                                                "No file specefied"
                                            ), 
                                            NULL,
                                            "-f/--file Requires an input",
                                            INVALID_ARGUMENT });
                    }

                    resArgs.inputPath = argv[i + 1];
                    i++;
                    break;
                case OUTPUT_PATH:
                    if (resArgs.outputPath) {
                        int charnum = getArgumentPosition(argc, argv, argv[i]);
                        BB_Panic((PanicData){ false, 0, charnum+1, 
                                            "(CLI Arguments)", 
                                            BuildTraceback(
                                                NULL, 
                                                formatCallString(argc, argv),
                                                0,
                                                charnum,
                                                "File specification invalid"
                                            ), 
                                            NULL,
                                            "Output file has already been specified",
                                            INVALID_ARGUMENT });
                    }
                    if ((i + 1) > argc - 1) {
                        int charnum = getArgumentPosition(argc, argv, argv[i]);
                        BB_Panic((PanicData){ false, 0, charnum+1, 
                                            "(CLI Arguments)", 
                                            BuildTraceback(
                                                NULL, 
                                                formatCallString(argc, argv),
                                                0,
                                                charnum,
                                                "No file specefied"
                                            ), 
                                            NULL,
                                            "-o/--output Requires an input",
                                            INVALID_ARGUMENT });
                    }

                    resArgs.outputPath = argv[i + 1];
                    i++;
                    break;
                case VERBOSE:
                    resArgs.verbose = true;
                    break;
            }
        }
    }

    if (!resArgs.inputPath) { 
        BB_Panic((PanicData){ false, 0, 0, 
                            "(CLI Arguments)", 
                            BuildTraceback(
                                NULL, 
                                formatCallString(argc, argv),
                                0,
                                0,
                                "No input file specefied"
                            ), 
                            NULL,
                            "A path to a .bb file is required",
                            NO_INPUT_FILE });
    }

    return resArgs;
}