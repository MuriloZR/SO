// grande: um programa propositalmente comprido, para ocupar várias páginas de código (use 'make tamanhos').
// No T3 parte II o kernel só carrega a página 0 na criação; as outras vêm do disco QUANDO o processo as
// executa. Cada função abaixo é uma sequência longa de contas e ocupa mais ou menos uma página. O init
// as chama FORA da ordem em que estão no arquivo (E B F A D C), então as faltas de página acontecem em
// ordem diferente da ordem das páginas. Cada função escreve a sua letra; no fim, a soma confere.
//
// Saída esperada: as seis letras na ordem das chamadas (EBFADC) e depois K. Um X no lugar do K
// significa que alguma página foi carregada errada. Se 'make tamanhos' mostrar menos de 5 páginas,
// copie mais linhas "acumulador = acumulador + 7;" dentro das funções (e ajuste TOTAL em init).
#include "../mstdlib.h"

int acumulador;   // global SEM inicializador: começa em 0 (o kernel entrega quadros de dados zerados)
void etapa_a(void) {
    escreve('A');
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

void etapa_b(void) {
    escreve('B');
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

void etapa_c(void) {
    escreve('C');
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

void etapa_d(void) {
    escreve('D');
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

void etapa_e(void) {
    escreve('E');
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

void etapa_f(void) {
    escreve('F');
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
    etapa_e();
    etapa_b();
    etapa_f();
    etapa_a();
    etapa_d();
    etapa_c();
    if (acumulador == 1890) { escreve('K'); } else { escreve('X'); }
    escreve('\n');
}