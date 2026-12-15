// Numero do programa = posicao em PROGRAMAS no Makefile = trilha do disco (face 0, setor 0).
// Ao incluir, remover ou reordenar um programa, mude os DOIS lugares (Makefile e aqui);
// 'make ids' mostra a correspondencia que o Makefile esta usando.

#ifndef PROGRAMAS_H
#define PROGRAMAS_H

#define PROG_INIT            0
#define PROG_CONTADOR        1
#define PROG_SEGFAULT        2
#define PROG_ESCRITA_CODIGO  3
#define PROG_GRANDE          4
#define PROG_LOCALIDADE      5
#define PROG_PILHA_FUNDA     6
#define PROG_PILHA_ESTOURO   7

#define NUM_PROGRAMAS        8

// Todo processo enxerga, a partir deste endereço virtual (página de dados 50), a PRIMEIRA página do
// próprio código como dado SOMENTE LEITURA. Ler dá o cabeçalho (tamanho do módulo); escrever causa a
// interrupção 1 (violação de proteção). Serve para demonstrar a proteção por página.
#define PAGINA_SO_LEITURA    50
#define ENDERECO_SO_LEITURA  25600   // 50 * 512

#endif