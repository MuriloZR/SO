// pilha_funda: uma recursão que usa mais de uma página de pilha. A pilha começa no último endereço da
// última página do espaço virtual (sp = 0, o primeiro push grava em 0xFFFE) e DESCE de página em página;
// com PAGINAS_PILHA = 2 cabem 1024 bytes. Medido no simulador (com o pilha_estouro): cada chamada do mcc
// gasta 6 bytes (argumento, endereço de retorno e bp), então cabem uns 170 níveis. Com 120 níveis a
// recursão usa uns 720 bytes: passa dos 512 da última página, cruza para a de baixo e ainda cabe.
// A variável global "marca" fica nas páginas de dados baixas: tem que sobreviver, porque a pilha nunca chega lá.
// Saída: @FFxx (o endereço de uma variável local, perto do fim do espaço virtual) e depois K se a
// recursão terminou certa e a global está intacta, X se não.
#include "../mstdlib.h"

#define PROFUNDIDADE 120

int marca;

int desce(int n) {
    if (n == 0) { return 0; }
    return 1 + desce(n - 1);
}

// escreve um número de 16 bits em hexadecimal (4 dígitos)
void escreve_hex(int v) {
    int i;
    int d;
    for (i = 12; i >= 0; i = i - 4) {
        d = (v >> i) & 15;
        if (d < 10) { escreve('0' + d); } else { escreve('A' + d - 10); }
    }
}

void init(void) {
    int r;

    marca = 1234;
    r = desce(PROFUNDIDADE);
    if (r == PROFUNDIDADE && marca == 1234) { escreve('K'); } else { escreve('X'); }
    escreve('\n');
}