// init: o primeiro processo. Cria os outros e espera cada um terminar.
// Saída esperada (a ordem dos dígitos pode variar com o escalonamento):
//   I      <- o init começou
//   ...    <- dois "contador": cada um imprime 1 2 3 (se os dados fossem compartilhados, um deles passaria de 3)
//   EXCECAO 5 no processo N ip=...   <- o "segfault" é morto pela falta de página
//   EXCECAO 1 no processo N ip=...   <- o "escrita_codigo" é morto pela violação de proteção
//   EBFADC K  <- o "grande" executa páginas de código que só foram carregadas na hora (ver 'Faltas' no relatório)
//   K      <- a pilha funda (80 níveis de recursão) coube nas duas páginas de pilha, sem pisar nas globais
//   p....  <- a recursão sem fim estoura a pilha: EXCECAO 5 só para ela
//   LK     <- o "localidade" roda com as quentes/frias (FIFO x LRU): K = soma conferida
//   F      <- o init chegou ao fim: o sistema encerra e imprime as métricas
#include "../mstdlib.h"

// 1 = só roda o programa "localidade" (para os experimentos de FIFO x LRU com limite de quadros)
#define MODO_EXPERIMENTO 0

void init(void) {
    int a;
    int b;
    int s;
    int e;
    int g;
    int l;

    escreve('I');

    if (MODO_EXPERIMENTO == 0) {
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

        // pilha no topo do espaço virtual: uma recursão funda que cabe (K) e outra sem fim que estoura (EXCECAO 5)
        g = cria_proc(PROG_PILHA_FUNDA);
        espera_proc(g);
        g = cria_proc(PROG_PILHA_ESTOURO);
        espera_proc(g);

    }

    // substituição de páginas: poucas funções quentes e muitas frias (ver o relatório de métricas)
    l = cria_proc(PROG_LOCALIDADE);
    espera_proc(l);

    escreve('F');
    escreve('\n');
}