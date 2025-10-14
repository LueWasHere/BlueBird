#include "bbvm.h"

#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

uint32_t globalStack[GLOBAL_STACK_SIZE];
uint32_t stackPointer = 0;

void stack_push_frame(STACK_FRAME frame) {
    // TODO: Panic on overflow
    
    globalStack[stackPointer + 1] = frame.flags;
    globalStack[stackPointer + 2] = frame.stack_pointer;
    globalStack[stackPointer + 3] = frame.PC;

    stackPointer += STACK_FRAME_SIZE;
}

STACK_FRAME pop_stack_frame() {
    STACK_FRAME n_stack_frame = (STACK_FRAME){ globalStack[stackPointer-2], globalStack[stackPointer-1], globalStack[stackPointer] };

    stackPointer -= STACK_FRAME_SIZE;
    return n_stack_frame;
}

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

    uint32_t FLAGS = 0;

    uint32_t* heap = malloc(maxHeapSize);

    memset(globalStack, 0, GLOBAL_STACK_SIZE-1);

    int return_value = 0;

    //printf("Program starting.\n");
    for (int i = 0; i < program_length; i++) {
        STACK_FRAME current_frame = (STACK_FRAME){ FLAGS, stackPointer, i - 1 };

        uint32_t instruction = program[i];

        uint32_t t_register;
        uint32_t value;
        uint32_t f_register;
        uint32_t s_register;

        switch (instruction) {
            case NOP:
                break;
            case LOAD_REGISTER_IMMEDIATE:
                t_register = program[i + 1];
                value      = program[i + 2];

                i += 2;

                registers[t_register] = value;
                
                break;
            case DECREMENT_REGISTER:
                t_register = program[i + 1];

                i += 1;

                registers[t_register]--;
                
                break;
            case COMPARE_REGISTER_WITH_IMMEDIATE:
                t_register = program[i + 1];
                value      = program[i + 2];

                if (registers[t_register] == value) FLAGS = FLAGS | EQUAL_FLAG;

                i += 2;
                break;
            case JUMP_IF_EQUAL_WITH_IMMEDIATE_AS_ADDRESS:
                if (FLAGS & EQUAL_FLAG) i = program[i + 1];
                else i += 1;
                break;
            case LOAD_REGISTER_FROM_REGISTER:
                t_register = program[i + 1];
                f_register = program[i + 2];

                i += 2;

                registers[t_register] = registers[f_register];

                break;
            case ADD_REGISTERS:
                f_register = program[i + 1];
                s_register = program[i + 2];
                t_register = program[i + 3];

                i += 3;

                registers[t_register] = registers[s_register] + registers[f_register];

                break;
            case SWAP_REGISTERS:
                t_register = program[i + 1];
                f_register = program[i + 2];

                i += 2;

                uint32_t tmp = registers[t_register];

                registers[t_register] = registers[f_register];
                registers[f_register] = tmp;

                break;
            case MAIN_RETURN_IMMEDIATE:
                return_value = program[i + 1];
                i = program_length;
                break;
            case CALL_ADDRESS_WITH_IMMEDIATE_AS_ADDRESS:
                stack_push_frame(current_frame);

                i = program[i + 1];
                FLAGS = 0;
                break;
            case RETURN_VOID_FROM_CALL:
                STACK_FRAME resFrame = pop_stack_frame();

                i = resFrame.PC;
                stackPointer = resFrame.stack_pointer;
                FLAGS = resFrame.flags;

                i += 2;

                break;
            case JUMP_UNCONDITIONAL_WITH_IMMEDIATE_AS_ADDRESS:
                i = program[i + 1];
                break;
            default:
                printf("PANIC!! PC: %d ; OP: %d\n", i, instruction);
                // TODO: Panic here.
                break;
        }
    }
    //printf("Program finished.\n");

    //printf("Ending register values: \n");
    //for (int i = 0; i < 64; i++) {
    //    if ((i % 8) == 0) printf("\n");
    //    else printf(" ");
   
    //    printf("%u", registers[i]);
    //}
    printf("%u", registers[0]);

    free(heap);

    return return_value;
}