// localidade: programa para comparar FIFO e LRU. Duas funções "quentes" (quente_a e quente_b) rodam em toda
// volta; quatro "frias" (fria_0 a fria_3) rodam uma por volta, em rodízio. Cada função ocupa mais ou menos
// uma página de código. Com poucos quadros de código, uma política que guarda o que foi usado
// recentemente (LRU) mantém as quentes na memória; FIFO retira as quentes assim que ficam velhas.
// Saída: L e depois K (a soma confere) ou X (alguma página foi carregada errada).
// Se mudar o número de linhas de uma função, ajuste o valor em init: chamadas (72) x linhas x 7.
#include "../mstdlib.h"

int acumulador;   // global SEM inicializador: começa em 0

void quente_a(void) {
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
}

void quente_b(void) {
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
}

void fria_0(void) {
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
}

void fria_1(void) {
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
}

void fria_2(void) {
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
}

void fria_3(void) {
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
    acumulador = acumulador + 7;
}

void init(void) {
    int volta;
    int r;

    for (volta = 0; volta < 24; volta++) {
        quente_a();
        quente_b();
        r = volta % 4;
        if (r == 0) { fria_0(); }
        if (r == 1) { fria_1(); }
        if (r == 2) { fria_2(); }
        if (r == 3) { fria_3(); }
    }
    escreve('L');
    if (acumulador == 15120) { escreve('K'); } else { escreve('X'); }
    escreve('\n');
}