#include "bbvm.h"

#include <string.h>
#include <stdint.h>
#include <stdlib.h>

int _RUN(int program[], int program_length, int maxHeapSize) {
    uint32_t registers[] = {
        0, 0, 0, 0,   0, 0, 0, 0,
        0, 0, 0, 0,   0, 0, 0, 0,
        0, 0, 0, 0,   0, 0, 0, 0,
        0, 0, 0, 0,   0, 0, 0, 0,

        0, 0, 0, 0,   0, 0, 0, 0,
        0, 0, 0, 0,   0, 0, 0, 0,
        0, 0, 0, 0,   0, 0, 0, 0,
        0, 0, 0, 0,   0, 0, 0, 0
    }; // 64 GP-Registers

    uint32_t* heap = malloc(maxHeapSize);

    uint32_t globalStack[GLOBAL_STACK_SIZE];
    uint32_t stackPointer = 0;
    memset(globalStack, 0, GLOBAL_STACK_SIZE);
    
    printf("Program starting.\n");
    for (int i = 0; i < program_length; i++) {
        uint32_t instruction = program[i];

        switch (instruction) {
            case NOP:
                break;
            case LOAD_REGISTER_IMMEDIATE:
                uint32_t t_register = program[i + 1];
                uint32_t value      = program[i + 2];

                i += 2;

                registers[t_register] = value;
                
                break;
            case MAIN_RETURN_IMMEDIATE:
                return program[i + 1];
                break;
            default:
                printf("PANIC!!\n");
                // TODO: Panic here.
                break;
        }
    }
    printf("Program finished.\n");

    printf("Ending register values: \n");
    for (int i = 0; i < 64; i++) {
        if ((i % 8) == 0) printf("\n");
        else printf(" ");
   
        printf("%d", registers[i]);
    }
    printf("\n");

    free(heap);

    return 0;
}