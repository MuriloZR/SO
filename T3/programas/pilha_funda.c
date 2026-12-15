// pilha_funda: uma recursão que usa mais de uma página de pilha. A pilha começa no último endereço da
// última página do espaço virtual (sp = 0, o primeiro push grava em 0xFFFE) e DESCE de página em página;
// com PAGINAS_PILHA = 2 cabem 1024 bytes. Cada chamada gasta uns 6 a 12 bytes (argumento, endereço de retorno
// e bp), então 80 níveis passam de 512 bytes (cruzam para a 2ª página) e ainda cabem nas duas.
// A variável global "marca" fica nas páginas de dados baixas: tem que sobreviver, porque a pilha nunca chega lá.
// Saída: K se a recursão terminou certa e a global está intacta, X se não.
// Se o mcc gastar mais de 12 bytes por chamada, diminua PROFUNDIDADE; se gastar menos de 6, aumente.
#include "../mstdlib.h"

#define PROFUNDIDADE 80

int marca;

int desce(int n) {
    if (n == 0) { return 0; }
    return 1 + desce(n - 1);
}

void init(void) {
    int r;

    marca = 1234;
    r = desce(PROFUNDIDADE);
    if (r == PROFUNDIDADE && marca == 1234) { escreve('K'); } else { escreve('X'); }
    escreve('\n');
}