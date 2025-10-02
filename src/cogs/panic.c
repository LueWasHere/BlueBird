#include <stdlib.h>

#include "panic.h"

char* PanicNormalPlains[] = { "MemoryAllocationFailure",
                              "SyntaxError",
                              "InvalidArgument" };

void BB_Panic(PanicData panic) { 
    printf("BlueBird PANIC!: \n");
    if (panic.printTraceback) {
        printf("\tTraceback:");
        printf("\t\t%s", panic.);
    }

    exit(EXIT_FAILURE); 
}