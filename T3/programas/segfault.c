// segfault: lê uma página de dados que o processo não tem (a tabela de páginas dele não a mapeia).
// A CPU causa a interrupção 5 e o kernel mata este processo; o '!' nunca deve aparecer.
#include "../mstdlib.h"

void init(void) {
    int *p;
    int x;

    escreve('s');
    p = (int *) 16384;      // página de dados 32: nunca mapeada
    x = *p;
    escreve('!');
    escreve(x);
}