// Mancha Standart Library (T3)

#ifndef MSTDLIB_H
#define MSTDLIB_H

#include "programas.h"        // PROG_<NOME>: numero de cada programa gravado no disco

int cria_proc(int programa);  // programa = PROG_<NOME>
int mata_proc(int pid);
void escreve(int c);
int le(void);
int espera_proc(int pid);

#endif