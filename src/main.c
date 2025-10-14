#include <stdio.h>

#include "cogs/arg_parser.h"
#include "cogs/panic.h"

#include "core/lexer.h"
#include "core/bbvm.h"
#include "cogs/verbose.h"

ValidArgument validArgsM[] = { (ValidArgument){ "Prints the help message", "-h", "--help", false, HELP_MESSAGE },
                            (ValidArgument){ "Prints the version number", "-v", "--version", false, VERSION_MESSAGE },
                            (ValidArgument){ "Enables verbose output", "-vb", "--verbose", false, VERBOSE }, 
                            (ValidArgument){ "Specifies input file", "-f", "--file", false, INPUT_PATH }, 
                            (ValidArgument){ "Specifies output file for JIT with the BlueBird virtual machine", "-o", "--output", false, OUTPUT_PATH } };
size_t numberOfValidArgsM = sizeof(validArgsM) / sizeof(validArgsM[0]);

const char* TokenNames[] = {
    "WORD",
    "DELIMETER",
    "LOGIC_OPERATOR",
    "NAMED_OPERATOR",
    "DATA_MARKER"
};

void PrintVersionNumber() {
    printf("v%s\n", BLUEBIRD_VERSION);
    exit(EXIT_SUCCESS);
}

void PrintHelpMessage() {
    printf("BlueBird v%s\n\n", BLUEBIRD_VERSION);

    printf("BlueBird programming language CLI\n");
    printf("\nUsage: (bluebird) [OPTIONS] [TARGET.BB]\n");

    for (int i = 0; i < (int)numberOfValidArgsM; i++) {
        printf("\t%s/%s: %s\n", validArgsM[i].shortForm, validArgsM[i].longForm, validArgsM[i].helpMessage);
    }

    printf("\nTweet!\n");

    exit(EXIT_SUCCESS);
}

int main(int argc, char* argv[]) {
    args parsedArgs = ParseArgs(argc, argv);

    if (parsedArgs.helpMessage) PrintHelpMessage();
    if (parsedArgs.versionMessage) PrintVersionNumber();

    if (parsedArgs.verbose) ClearTerminal();
    //TokenCollection tokens = LexFile(parsedArgs.inputPath, parsedArgs.verbose);

    //printf("Got %ld tokens\n", tokens.numberOfTokens);

    //for (int i = 0; i < (int)tokens.numberOfTokens; i++) {
    //    printf("%s | %d (%s)\n", tokens.collectedTokens[i].tokenRaw, tokens.collectedTokens[i].tokenType, TokenNames[tokens.collectedTokens[i].tokenType]);
    //}

    //printf("Running test program\n");

    int test_program[] = { CALL_ADDRESS_WITH_IMMEDIATE_AS_ADDRESS, 3, // Call Fib_Idiomatic
                           MAIN_RETURN_IMMEDIATE, 0, 
                           // Fib_idiomatic
                               LOAD_REGISTER_IMMEDIATE, 2, 47, // Calculate 92nd fib number 
                               LOAD_REGISTER_IMMEDIATE, 0, 0,  // a = 0
                               LOAD_REGISTER_IMMEDIATE, 1, 1,  // b = 1
                               
                               // _Loop:
                                   COMPARE_REGISTER_WITH_IMMEDIATE, 2, 0, // Compare register 2 with 0
                                   JUMP_IF_EQUAL_WITH_IMMEDIATE_AS_ADDRESS, 34, // If equal, goto return
                                   
                                   ADD_REGISTERS, 0, 1, 1,
                                   SWAP_REGISTERS, 0, 1,

                                   // Decrement loop counter and jump back
                                   DECREMENT_REGISTER, 2,
                                   JUMP_UNCONDITIONAL_WITH_IMMEDIATE_AS_ADDRESS, 12,
                               // _Return
                                   RETURN_VOID_FROM_CALL };
    int test_program_length = sizeof(test_program) / sizeof(test_program[0]);

    _RUN(test_program, test_program_length, 32);

    printf("K\n");

    exit(EXIT_SUCCESS);
}
