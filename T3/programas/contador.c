// contador: conta de 1 a 3, escrevendo cada valor. A variável global fica nos DADOS do processo:
// dois processos deste mesmo programa têm duas variáveis diferentes, cada uma contando de 1 a 3.
#include "../mstdlib.h"

int contagem;   // global SEM inicializador: começa em 0 (o kernel entrega quadros de dados zerados)

void atraso(int voltas) {
    for (int i = 0; i < voltas; i++) {}
}

void init(void) {
    for (int i = 0; i < 3; i++) {
        contagem = contagem + 1;
        escreve('0' + contagem);
        atraso(2000);
    }
}