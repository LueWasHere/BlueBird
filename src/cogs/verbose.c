#include "verbose.h"

#include <stdio.h>

#ifdef _WIN32
    #include <windows.h>
#endif

void ClearTerminal() {
    #ifdef _WIN32
        system("cls"); // Windows
    #else
        printf("\033[2J"); // Linux/macOS
    #endif
}

void setCursorPosition(int x, int y) {
    #ifdef _WIN32
        HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
        COORD position = {x, y}; // x is the column, y is the row
        SetConsoleCursorPosition(hConsole, position);
    #else
        // ANSI escape code to move the cursor to (x, y)
        printf("\033[%d;%dH", y, x);
    #endif
}