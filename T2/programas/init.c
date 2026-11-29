#include "../mstdlib.h"

// se o processo retorna dá problema
void proc2() {
    for (;;) {}
}

void init() {
    if (cria_proc(proc2) == 2) {
        escreve('0');
    } else {
        escreve('X');
    }
    if (mata_proc(2) == 2) {
        escreve('0');
    } else {
        escreve('X');
    }
    if (cria_proc(proc2) == 3) {
        escreve('0');
    } else {
        escreve('X');
    }
    if (mata_proc(3) == 3) {
        escreve('0');
    } else {
        escreve('X');
    }

    int c = 0;
    while (1) {
        c = le();
        if (c == '*') { break; }
        if (c > 0) { escreve(c); }
    }

    mata_proc(1);
}