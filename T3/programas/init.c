// init: o primeiro processo. Cria os outros e espera cada um terminar.
// Saída esperada (a ordem dos dígitos pode variar com o escalonamento):
//   I      <- o init começou
//   ...    <- dois "contador": cada um imprime 1 2 3 (se os dados fossem compartilhados, um deles passaria de 3)
//   EXCECAO 5 no processo N ip=...   <- o "segfault" é morto pela falta de página
//   EXCECAO 1 no processo N ip=...   <- o "escrita_codigo" é morto pela violação de proteção
//   EBFADC K  <- o "grande" executa páginas de código que só foram carregadas na hora (ver 'Faltas' no relatório)
//   F      <- o init chegou ao fim: o sistema encerra e imprime as métricas
#include "../mstdlib.h"

void init(void) {
    int a;
    int b;
    int s;
    int e;
    int g;

    escreve('I');

    // o MESMO programa em dois processos: cada um com os próprios dados
    a = cria_proc(PROG_CONTADOR);
    b = cria_proc(PROG_CONTADOR);
    if (a < 0 || b < 0) { escreve('X'); }
    espera_proc(a);
    espera_proc(b);
    escreve('\n');

    // proteção: acesso a uma página que o processo não tem
    s = cria_proc(PROG_SEGFAULT);
    espera_proc(s);

    // proteção: escrita numa página somente leitura
    e = cria_proc(PROG_ESCRITA_CODIGO);
    espera_proc(e);

    // código carregado por demanda: o programa é grande e só as páginas usadas vêm do disco
    g = cria_proc(PROG_GRANDE);
    espera_proc(g);

    escreve('F');
    escreve('\n');
}