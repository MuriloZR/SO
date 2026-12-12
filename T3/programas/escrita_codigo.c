// escrita_codigo: escreve numa página mapeada somente leitura (a página 0 do próprio código, que
// todo processo enxerga em ENDERECO_SO_LEITURA). A CPU causa a interrupção 1 e o kernel mata
// este processo; o '!' nunca deve aparecer.
#include "../mstdlib.h"

void init(void) {
    int *p;

    escreve('e');
    p = (int *) ENDERECO_SO_LEITURA;
    escreve('0' + (*p > 0));     // ler é permitido: o cabeçalho (tamanho do módulo) é maior que 0
    *p = 1;                      // escrever não
    escreve('!');
}