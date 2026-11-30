#include "../mstdlib.h"

// se o processo retorna dá problema
// não sei se ainda dá problema, acho q sim
void proc2() {
    for (;;) {}
}

int pid_filho;
void filho_simples() {
    escreve('B');
    mata_proc(pid_filho);
}

int pid_c;
void proc_c() {
    escreve('1');
    mata_proc(pid_c);
}

int pid_b;
void proc_b() {
    int r = espera_proc(pid_c);
    if (r == 0) { escreve('2'); } else { escreve('X'); }
    mata_proc(pid_b);
}

void teste_1(void) {
    // Output esperado:
    // 0000ABC1230
    // Fim do S.O.

    if (espera_proc(99) == -1) {
        escreve('0');
    } else {
        escreve('X');
    }
    if (espera_proc(0) == -1) {
        escreve('0');
    } else {
        escreve('X');
    }
    if (espera_proc(-1) == -1) {
        escreve('0');
    } else {
        escreve('X');
    }
    if (espera_proc(1) == -1) {
        escreve('0');
    } else {
        escreve('X');
    }

    pid_filho = cria_proc(filho_simples);
    escreve('A');
    int r = espera_proc(pid_filho);
    if (r == 0) {
        escreve('C');
    }

    pid_b = cria_proc(proc_b);
    pid_c = cria_proc(proc_c);
    r = espera_proc(pid_b);
    if (r == 0) {
        escreve('3');
    }

    r = espera_proc(pid_filho);
    if (r == -1) {
        escreve('0');
    }
}

void init() {
    teste_1();
    escreve('\n');
    escreve(le());
    mata_proc(1);
}