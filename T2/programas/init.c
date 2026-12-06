#include "../mstdlib.h"

void atraso(int voltas) {
    for (int i = 0; i < voltas; i++) {}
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

    if (espera_proc(99) == -1) { escreve('0'); } else { escreve('X'); }
    if (espera_proc(0) == -1)  { escreve('0'); } else { escreve('X'); }
    if (espera_proc(-1) == -1) { escreve('0'); } else { escreve('X'); }
    if (espera_proc(1) == -1)  { escreve('0'); } else { escreve('X'); }

    pid_filho = cria_proc(filho_simples);
    escreve('A');
    int r = espera_proc(pid_filho);
    if (r == 0) { escreve('C'); }

    pid_b = cria_proc(proc_b);
    pid_c = cria_proc(proc_c);
    r = espera_proc(pid_b);
    if (r == 0) { escreve('3'); }

    r = espera_proc(pid_filho);
    if (r == -1) { escreve('0'); }
}

// --- Teste 2: Preempção por quantum (CPU-bound concorrentes) ---
int pid_cpu_a;
void cpu_a(void) {
    for (int i = 0; i < 8; i++) {
        escreve('A');
        atraso(1500);
    }
    mata_proc(pid_cpu_a);
}

int pid_cpu_b;
void cpu_b(void) {
    for (int i = 0; i < 8; i++) {
        escreve('B');
        atraso(1500);
    }
    mata_proc(pid_cpu_b);
}

void teste_preempcao_rr(void) {
    pid_cpu_a = cria_proc(cpu_a);
    pid_cpu_b = cria_proc(cpu_b);
    espera_proc(pid_cpu_a);
    espera_proc(pid_cpu_b);
}

// --- Teste 3: Prioridade (CPU-bound vs I/O-bound) ---
int pid_cpu_1;
void cpu_1(void) {
    for (int i = 0; i < 10; i++) {
        escreve('1');
        atraso(1500);
    }
    mata_proc(pid_cpu_1);
}

int pid_cpu_2;
void cpu_2(void) {
    for (int i = 0; i < 10; i++) {
        escreve('2');
        atraso(1500);
    }
    mata_proc(pid_cpu_2);
}

int pid_io;
void proc_io(void) {
    for (int i = 0; i < 3; i++) {
        escreve('?');
        int ch = le();
        escreve('I');
        escreve(ch);
    }
    mata_proc(pid_io);
}

void teste_prioridade_io(void) {
    pid_cpu_1 = cria_proc(cpu_1);
    pid_cpu_2 = cria_proc(cpu_2);
    pid_io = cria_proc(proc_io);
    espera_proc(pid_cpu_1);
    espera_proc(pid_cpu_2);
    espera_proc(pid_io);
}

void init() {
    teste_1();
    escreve('\n');
    teste_preempcao_rr();
    escreve('\n');
    teste_prioridade_io();
    escreve(le()); // testa idle sem nenhum processo pronto antes de encerrar
    mata_proc(1);
}
