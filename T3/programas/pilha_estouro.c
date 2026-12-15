// pilha_estouro: recursão sem fim. Escreve um ponto a cada 16 níveis; a pilha desce pelas PAGINAS_PILHA
// páginas do topo do espaço virtual e, na primeira página que não existe, a CPU causa a interrupção 5:
// o kernel mata este processo (EXCECAO 5) e o sistema continua. O '!' nunca deve aparecer, e as variáveis
// globais (nas páginas de dados baixas) não são pisadas. A quantidade de pontos antes do fim mostra
// quantos níveis cabem na pilha.
#include "../mstdlib.h"

int nivel;

void desce_sempre(int n) {
    nivel = n;
    if (n % 16 == 0) { escreve('.'); }
    desce_sempre(n + 1);
}

void init(void) {
    escreve('p');
    desce_sempre(1);
    escreve('!');
}