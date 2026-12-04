/*
 * teste.c -- testes da LÓGICA PURA do SO (roda no seu computador, não no simulador)
 *
 *   gcc -std=gnu11 -Wall -Wno-pointer-to-int-cast \
 *       -ffunction-sections -Wl,--gc-sections -o teste teste.c
 *   ./teste
 *
 * Por que -ffunction-sections / --gc-sections: o init() do kernel chama funções
 * que só existem no assembly (cria_proc, mata_proc, escreve). Este teste nunca
 * chama o init(), então o linker pode descartá-lo e ignorar essas referências.
 * (No macOS, troque o último flag por -Wl,-dead_strip.)
 *
 * Requisitos:
 *   - kernel.c no mesmo diretório (ajuste o #include abaixo se o nome for outro);
 *   - o kernel.c NÃO pode conter main() nem depender de símbolos do assembly,
 *     exceto cpu_halt(), escreve_caractere(), console_disponivel() e le_console(),
 *     que este arquivo substitui por "dublês" (stubs).
 *
 * Limites deste teste (importante):
 *   - o int do computador tem 32 bits e o do mcc tem 16: não teste estouro aqui;
 *   - isto só prova a lógica da tabela e do escalonador. Pontes em assembly,
 *     pilha, quadro empilhado pela CPU e interrupções só se testam no simulador.
 */

#include <stdio.h>
#include <string.h>

#include "kernel.c"   /* <-- ajuste o nome do seu arquivo, se preciso */

/* Se o seu kernel.c ainda não define PID_INIT, os cenários do init vão falhar
 * de propósito: é o aviso de que a regra ainda não foi implementada. */
#ifndef PID_INIT
#define PID_INIT 1
#endif

/* ---------- infraestrutura ---------- */

static int total = 0;
static int falhas = 0;

/* Em vez de abortar na primeira falha (assert), conta e mostra todas. */
#define CHECK(cond)                                                          \
    do {                                                                     \
        total++;                                                             \
        if (!(cond)) {                                                       \
            falhas++;                                                        \
            printf("  FALHOU (linha %d): %s\n", __LINE__, #cond);            \
        }                                                                    \
    } while (0)

/* dublê da rotina de parada: no simulador é "halt" em assembly */
static int halt_chamado = 0;
void cpu_halt(void) { halt_chamado++; }

/* dublê da escrita na console: no simulador é "outb" em assembly.
 * Guarda tudo o que o kernel "imprimiria", para podermos conferir. */
static char saida[256];
static int saida_n = 0;
int escreve_caractere(int c) {
    if (saida_n < (int)sizeof saida - 1) {
        saida[saida_n++] = (char)c;
        saida[saida_n] = '\0';
    }
    return 0x5A5A;   /* o retorno real é lixo (o que sobrou em r0): o kernel não pode usá-lo */
}

/* dublês das rotinas de leitura da BIOS (no simulador são assembly):
 * um buffer de entrada simulado, mais contadores de chamadas.
 * console_n_falso permite simular a contagem "envenenada" (negativa). */
static char cons_buf[32];
static int cons_n = 0;          /* quantos caracteres há no buffer */
static int cons_ini = 0;        /* posição do próximo a ler        */
static int cons_chamadas_le = 0;
static int cons_n_forcado = 0;  /* se != 0, console_disponivel() devolve cons_n_valor */
static int cons_n_valor = 0;

int console_disponivel(void) { return cons_n_forcado ? cons_n_valor : cons_n; }
int le_console(void) {
    cons_chamadas_le++;
    int c = cons_buf[cons_ini] & 255;
    cons_ini = (cons_ini + 1) % 32;
    cons_n--;
    return c;
}
/* dublê da porta de estado da console: bit 0 = pronta para enviar,
 * bit 1 = chegou caractere (como na tabela 17 do PDF e no dispositivos.c) */
static int cons_estado_val = 1;
int console_estado(void) { return cons_estado_val; }

static void cons_poe(const char *txt) {
    for (; *txt; txt++) { cons_buf[(cons_ini + cons_n) % 32] = *txt; cons_n++; }
}

/* F = o quadro "empilhado pela CPU" (no simulador, fica em pilha_sistema-32) */
static int F[TAM_QUADRO];

static void reset(void) {
    memset(tabela_processos, 0, sizeof tabela_processos);
    memset(F, 0, sizeof F);
    processo_execucao = -1;
    next_pid = 1;
    halt_chamado = 0;
    saida_n = 0;
    saida[0] = '\0';
    cons_n = 0; cons_ini = 0; cons_chamadas_le = 0; cons_n_forcado = 0; cons_estado_val = 1;
    for (int i = 0; i < NUM_PROCESSOS; i++) fila_processos[i] = -1;
}

/* Preenche a entrada idx. O quadro recebe valores reconhecíveis
 * (100*(idx+1) + i), para dar para ver QUAL quadro foi copiado. */
static void poe(int idx, int pid, int estado) {
    muda_estado(idx, LIVRE);                      /* se já estava PRONTO, sai da fila (evita duplicata) */
    tabela_processos[idx].pid = pid;
    for (int i = 0; i < TAM_QUADRO; i++) {
        tabela_processos[idx].quadro[i] = 100 * (idx + 1) + i;
    }
    muda_estado(idx, estado);                     /* PRONTO entra no fim da fila, na ordem das chamadas */
}

/* F recebe o "contexto do processo interrompido" (valores 900+i) */
static void poe_F(void) {
    for (int i = 0; i < TAM_QUADRO; i++) F[i] = 900 + i;
}

static int quadros_iguais(const int *a, const int *b) {
    return memcmp(a, b, TAM_QUADRO * sizeof(int)) == 0;
}

static int todas_livres(void) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (tabela_processos[i].pid != 0 || tabela_processos[i].estado != LIVRE) return 0;
    }
    return 1;
}

/* ---------- testes ---------- */

static void t_tabela_e_pid(void) {
    printf("[tabela e pid]\n");
    reset();
    CHECK(idx_livre_tabela() == 0);
    poe(0, 1, PRONTO);
    CHECK(idx_livre_tabela() == 1);
    for (int i = 0; i < NUM_PROCESSOS; i++) poe(i, i + 1, PRONTO);
    CHECK(idx_livre_tabela() == -1);

    reset();
    CHECK(pid_gen() == 1);
    CHECK(pid_gen() == 2);
    CHECK(pid_gen() == 3);
}

static void t_libera_entrada(void) {
    printf("[libera_entrada]\n");
    reset();
    poe(3, 7, PRONTO);
    CHECK(libera_entrada(3) == 7);
    CHECK(tabela_processos[3].pid == 0);
    CHECK(tabela_processos[3].estado == LIVRE);
}

static void t_monta_quadro_inicial(void) {
    printf("[monta_quadro_inicial]\n");
    reset();
    poe(3, 7, BLOQUEADO);   /* deixa "lixo" de um processo anterior no quadro */
    tabela_processos[3].motivo_bloqueio = ESPERA;   /* e uma espera velha */
    tabela_processos[3].pid_esperado = 5;
    CHECK(monta_quadro_inicial(3, 9, 0x1234, 0x5678) == 0);
    CHECK(tabela_processos[3].motivo_bloqueio == NENHUM);
    CHECK(tabela_processos[3].pid_esperado == 0);
    CHECK(tabela_processos[3].pid == 9);
    CHECK(tabela_processos[3].estado == PRONTO);
    CHECK(tabela_processos[3].quadro[REG_SP] == 0x1234);
    CHECK(tabela_processos[3].quadro[REG_IP] == 0x5678);
    CHECK(tabela_processos[3].quadro[REG_SR] == 0);
    int resto_zerado = 1;   /* as outras 13 palavras não podem herdar lixo */
    for (int i = 0; i < TAM_QUADRO; i++) {
        if (i == REG_SP || i == REG_IP || i == REG_SR) continue;
        if (tabela_processos[3].quadro[i] != 0) resto_zerado = 0;
    }
    CHECK(resto_zerado);

    /* argumentos inválidos */
    CHECK(monta_quadro_inicial(-1, 1, 0, 0) == -1);
    CHECK(monta_quadro_inicial(NUM_PROCESSOS, 1, 0, 0) == -1);
    CHECK(monta_quadro_inicial(0, 0, 0, 0) == -1);
}

static void t_escolhe_proximo(void) {
    printf("[escolhe_proximo]\n");

    /* a. o atual em EXECUCAO continua (regra da Parte I) */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    escolhe_proximo();
    CHECK(processo_execucao == 0);
    CHECK(tabela_processos[0].estado == EXECUCAO);
    CHECK(tabela_processos[1].estado == PRONTO);

    /* b. sem processo atual: escolhe o primeiro PRONTO */
    reset();
    poe(2, 3, PRONTO);
    escolhe_proximo();
    CHECK(processo_execucao == 2);
    CHECK(tabela_processos[2].estado == EXECUCAO);

    /* c. sem atual e sem pronto: continua -1 */
    reset();
    escolhe_proximo();
    CHECK(processo_execucao == -1);

    /* d. a VOLTA da busca circular (o bug que você já corrigiu):
     *    atual=2 (não está em EXECUCAO), único pronto é o 1 */
    reset();
    poe(2, 3, BLOQUEADO); poe(1, 2, PRONTO);
    processo_execucao = 2;
    escolhe_proximo();
    CHECK(processo_execucao == 1);
    CHECK(tabela_processos[1].estado == EXECUCAO);

    /* e. atual não está em EXECUCAO e ninguém está pronto: -1 */
    reset();
    poe(2, 3, BLOQUEADO);
    processo_execucao = 2;
    escolhe_proximo();
    CHECK(processo_execucao == -1);

    /* f. quem manda é a ordem de CHEGADA na fila, não o índice na tabela */
    reset();
    poe(1, 2, BLOQUEADO); poe(0, 1, PRONTO); poe(3, 4, PRONTO);
    processo_execucao = 1;
    escolhe_proximo();
    CHECK(processo_execucao == 0);                 /* 0 ficou pronto antes do 3 */
    CHECK(tabela_processos[0].estado == EXECUCAO);
    CHECK(tabela_processos[3].estado == PRONTO);

    /* g. o contrário: o 3 chegou antes do 0, então o 3 vai primeiro */
    reset();
    poe(1, 2, BLOQUEADO); poe(3, 4, PRONTO); poe(0, 1, PRONTO);
    processo_execucao = 1;
    escolhe_proximo();
    CHECK(processo_execucao == 3);
    CHECK(fila_processos[0] == 0);                 /* o 0 é o próximo da fila */

    /* h. o atual executando NÃO é substituído (ainda não há quantum) */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    escolhe_proximo();
    CHECK(processo_execucao == 0);
    CHECK(tabela_processos[1].estado == PRONTO);
    CHECK(fila_processos[0] == 1);
}

static void t_so_escalona(void) {
    printf("[so_escalona: salva, escolhe, restaura]\n");
    int F0[TAM_QUADRO];

    /* a. o atual continua: o contexto é salvo na tabela e F não muda */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    poe_F(); memcpy(F0, F, sizeof F);
    so_escalona(F);
    CHECK(processo_execucao == 0);
    CHECK(quadros_iguais(tabela_processos[0].quadro, F0));  /* salvou */
    CHECK(quadros_iguais(F, F0));                           /* restaurou o mesmo */

    /* b. troca de verdade (simula a Parte II: o atual bloqueou) */
    reset();
    poe(0, 1, BLOQUEADO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    poe_F(); memcpy(F0, F, sizeof F);
    so_escalona(F);
    CHECK(processo_execucao == 1);
    CHECK(tabela_processos[1].estado == EXECUCAO);
    CHECK(quadros_iguais(tabela_processos[0].quadro, F0));            /* salvou quem saiu */
    CHECK(quadros_iguais(F, tabela_processos[1].quadro));             /* restaurou quem entrou */

    /* c. sem processo atual: não pode gravar F em nenhuma entrada */
    reset();
    poe(0, 1, PRONTO);
    int antes[TAM_QUADRO];
    memcpy(antes, tabela_processos[0].quadro, sizeof antes);
    processo_execucao = -1;
    poe_F();
    so_escalona(F);
    CHECK(processo_execucao == 0);
    CHECK(quadros_iguais(tabela_processos[0].quadro, antes));   /* a entrada não foi sobrescrita */
    CHECK(quadros_iguais(F, tabela_processos[0].quadro));

    /* d. ninguém para rodar: -1, e F passa a ser o quadro do idle */
    reset();
    processo_execucao = -1;
    poe_F();
    so_escalona(F);
    CHECK(processo_execucao == -1);
    CHECK(F[REG_IP] == (int)idle_loop);
    CHECK(F[REG_SP] == (int)&idle_pilha[TAM_QUADRO]);
    CHECK(F[REG_SR] == 0);   /* interrupções ligadas: o relógio ainda interrompe o idle */
}

static void t_kernel_mata_proc(void) {
    printf("[kernel_mata_proc]\n");

    /* a. mata OUTRO processo: o atual segue, F não muda */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    poe_F(); int F0[TAM_QUADRO]; memcpy(F0, F, sizeof F);
    CHECK(kernel_mata_proc(2, F) == 2);
    CHECK(tabela_processos[1].pid == 0);
    CHECK(tabela_processos[1].estado == LIVRE);
    CHECK(processo_execucao == 0);
    CHECK(quadros_iguais(F, F0));
    CHECK(halt_chamado == 0);
    CHECK(saida_n == 0);                  /* nada é impresso se o init não morre */

    /* b. o processo se mata (não é o init): F passa a ser o do próximo,
     *    e o valor devolvido é o r0 desse próximo (quadro[0]) */
    reset();
    poe(0, 1, PRONTO); poe(1, 2, EXECUCAO); poe(2, 3, PRONTO);
    processo_execucao = 1;
    poe_F();
    int ret = kernel_mata_proc(2, F);
    CHECK(tabela_processos[1].pid == 0);
    CHECK(tabela_processos[1].estado == LIVRE);
    CHECK(processo_execucao == 0);                      /* primeiro PRONTO da tabela */
    CHECK(tabela_processos[0].estado == EXECUCAO);
    CHECK(tabela_processos[2].estado == PRONTO);
    CHECK(quadros_iguais(F, tabela_processos[0].quadro));
    CHECK(ret == F[0]);                                 /* devolve o r0 de quem entrou */
    CHECK(halt_chamado == 0);
    CHECK(saida_n == 0);                  /* nada é impresso se o init não morre */

    /* c. pids inválidos ou inexistentes: -1 e a tabela não muda */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    struct Processo snap[NUM_PROCESSOS];
    memcpy(snap, tabela_processos, sizeof snap);
    int pids_ruins[3] = { 99, 0, -1 };
    for (int k = 0; k < 3; k++) {
        CHECK(kernel_mata_proc(pids_ruins[k], F) == -1);
        CHECK(memcmp(snap, tabela_processos, sizeof snap) == 0);
        CHECK(processo_execucao == 0);
    }
    CHECK(halt_chamado == 0);
    CHECK(saida_n == 0);                  /* nada é impresso se o init não morre */

    /* d. o init sozinho se mata: o sistema encerra */
    reset();
    poe(0, PID_INIT, EXECUCAO);
    processo_execucao = 0;
    CHECK(kernel_mata_proc(PID_INIT, F) == PID_INIT);
    CHECK(halt_chamado == 1);
    CHECK(strstr(saida, "Fim do S.O.") != NULL);   /* provisório: troque quando o relatório real existir */
    CHECK(todas_livres());

    /* e. o init se mata com outro processo vivo: todos morrem */
    reset();
    poe(0, PID_INIT, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    kernel_mata_proc(PID_INIT, F);
    CHECK(halt_chamado == 1);
    CHECK(strstr(saida, "Fim do S.O.") != NULL);   /* provisório: troque quando o relatório real existir */
    CHECK(todas_livres());

    /* f. OUTRO processo mata o init: o sistema também encerra */
    reset();
    poe(0, PID_INIT, PRONTO); poe(1, 2, EXECUCAO);
    processo_execucao = 1;
    kernel_mata_proc(PID_INIT, F);
    CHECK(halt_chamado == 1);
    CHECK(strstr(saida, "Fim do S.O.") != NULL);   /* provisório: troque quando o relatório real existir */
    CHECK(todas_livres());
}

static void t_kernel_le(void) {
    printf("[kernel_le: bloqueante]\n");
    int F0[TAM_QUADRO];

    /* 1. há caractere: devolve direto, sem bloquear nem trocar de processo */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    poe_F(); memcpy(F0, F, sizeof F);
    cons_poe("A");
    CHECK(kernel_le(F) == 'A');
    CHECK(cons_chamadas_le == 1);
    CHECK(tabela_processos[0].estado == EXECUCAO);
    CHECK(processo_execucao == 0);
    CHECK(quadros_iguais(F, F0));

    /* 2. vários caracteres, em ordem (sem passar do último) */
    reset();
    poe(0, 1, EXECUCAO);
    processo_execucao = 0;
    cons_poe("oi\n");
    CHECK(kernel_le(F) == 'o');
    CHECK(kernel_le(F) == 'i');
    CHECK(kernel_le(F) == '\n');
    CHECK(cons_chamadas_le == 3);

    /* 3. sem caractere, com outro processo pronto: o leitor bloqueia, é salvo,
     *    e F passa a ser o quadro do próximo (devolve o r0 de quem entrou).
     *    A BIOS NUNCA é chamada para ler (senão o contador envenena). */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    poe_F(); memcpy(F0, F, sizeof F);
    int ret = kernel_le(F);
    CHECK(cons_chamadas_le == 0);
    CHECK(tabela_processos[0].estado == BLOQUEADO);
    CHECK(tabela_processos[0].motivo_bloqueio == LEITURA);
    CHECK(quadros_iguais(tabela_processos[0].quadro, F0));
    CHECK(processo_execucao == 1);
    CHECK(tabela_processos[1].estado == EXECUCAO);
    CHECK(quadros_iguais(F, tabela_processos[1].quadro));
    CHECK(ret == F[0]);

    /* 4. sem caractere e sem mais ninguém: -1 em processo_execucao, F vira o idle */
    reset();
    poe(0, 1, EXECUCAO);
    processo_execucao = 0;
    poe_F();
    kernel_le(F);
    CHECK(tabela_processos[0].estado == BLOQUEADO);
    CHECK(processo_execucao == -1);
    CHECK(F[REG_IP] == (int)idle_loop);
    CHECK(cons_chamadas_le == 0);

    /* 5. sem processo atual (não deveria acontecer numa chamada de sistema):
     *    devolve -1 e NÃO mexe na tabela (cuidado com o índice -1) */
    reset();
    poe(0, 1, PRONTO);
    struct Processo snap[NUM_PROCESSOS];
    memcpy(snap, tabela_processos, sizeof snap);
    CHECK(kernel_le(F) == -1);
    CHECK(memcmp(snap, tabela_processos, sizeof snap) == 0);

    /* 6. contagem negativa ("envenenada") é tratada como vazia: nunca lê */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    cons_n_forcado = 1; cons_n_valor = -1;
    kernel_le(F);
    CHECK(cons_chamadas_le == 0);
    CHECK(tabela_processos[0].estado == BLOQUEADO);
}

/* No simulador, o init vem do programa de usuário. Aqui basta existir, para
 * podermos chamar inicializa_processos(). "weak" evita conflito se o seu
 * kernel.c ainda definir um init. */
__attribute__((weak)) void init(void) {}

/* O bug do reinício (tecla R do simulador): a memória NÃO é zerada, então o
 * kernel enxerga o estado da execução anterior e precisa reinicializá-lo. */
static void t_reinicio(void) {
    printf("[inicializa_processos depois de um reinicio]\n");
    reset();
    /* estado "sujo", como ficaria depois de uma execução anterior */
    poe(0, 1, BLOQUEADO); poe(3, 6, PRONTO); poe(5, 7, EXECUCAO);
    next_pid = 8;
    processo_execucao = 5;
    poe_F();

    CHECK(inicializa_processos(F) == 0);        /* init precisa receber o pid 1 */
    CHECK(tabela_processos[0].pid == PID_INIT);
    CHECK(processo_execucao == 0);
    CHECK(tabela_processos[0].estado == EXECUCAO);
    int resto_livre = 1;                        /* nada da execução anterior sobrou */
    for (int i = 1; i < NUM_PROCESSOS; i++) {
        if (tabela_processos[i].pid != 0 || tabela_processos[i].estado != LIVRE) resto_livre = 0;
    }
    CHECK(resto_livre);
    CHECK(quadros_iguais(F, tabela_processos[0].quadro)); /* o quadro do init foi para F */

    /* repetir deve dar o mesmo resultado */
    CHECK(inicializa_processos(F) == 0);
    CHECK(tabela_processos[0].pid == PID_INIT);
}


static void t_kernel_espera_proc(void) {
    printf("[kernel_espera_proc]\n");
    int F0[TAM_QUADRO];

    /* bloqueio com troca: o chamador é salvo e F passa a ser o quadro do próximo */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    poe_F(); memcpy(F0, F, sizeof F);
    int ret = kernel_espera_proc(2, F);
    CHECK(tabela_processos[0].estado == BLOQUEADO);
    CHECK(tabela_processos[0].motivo_bloqueio == ESPERA);
    CHECK(tabela_processos[0].pid_esperado == 2);
    CHECK(quadros_iguais(tabela_processos[0].quadro, F0));    /* salvou quem bloqueou */
    CHECK(processo_execucao == 1);
    CHECK(tabela_processos[1].estado == EXECUCAO);
    CHECK(quadros_iguais(F, tabela_processos[1].quadro));     /* F é o de quem entrou */
    CHECK(ret == F[0]);                                       /* devolve o r0 de quem entrou */

    /* erros: -1, sem bloquear ninguém e sem mexer em F */
    int ruins[5] = { 99, 0, -1, 1 /* o próprio chamador */, 1000 };
    for (int k = 0; k < 5; k++) {
        reset();
        poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
        processo_execucao = 0;
        poe_F(); memcpy(F0, F, sizeof F);
        CHECK(kernel_espera_proc(ruins[k], F) == -1);
        CHECK(tabela_processos[0].estado == EXECUCAO);
        CHECK(processo_execucao == 0);
        CHECK(quadros_iguais(F, F0));
    }

    /* ninguém pronto (uma espera pela outra): -1 em processo_execucao e F vira o idle */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, BLOQUEADO);
    tabela_processos[1].motivo_bloqueio = ESPERA;
    tabela_processos[1].pid_esperado = 1;
    processo_execucao = 0;
    poe_F();
    kernel_espera_proc(2, F);
    CHECK(processo_execucao == -1);
    CHECK(tabela_processos[0].estado == BLOQUEADO);
    CHECK(F[REG_IP] == (int)idle_loop);
}

static void t_morte_acorda_esperando(void) {
    printf("[a morte acorda quem esperava]\n");
    int F0[TAM_QUADRO];

    /* o 2 se mata; o 1 esperava por ele: acorda com r0 = 0 e roda a seguir */
    reset();
    poe(0, 1, BLOQUEADO);
    tabela_processos[0].motivo_bloqueio = ESPERA;
    tabela_processos[0].pid_esperado = 2;
    poe(1, 2, EXECUCAO);
    processo_execucao = 1;
    poe_F();
    int ret = kernel_mata_proc(2, F);
    CHECK(tabela_processos[1].estado == LIVRE);
    CHECK(processo_execucao == 0);
    CHECK(tabela_processos[0].estado == EXECUCAO);
    CHECK(tabela_processos[0].motivo_bloqueio == NENHUM);
    CHECK(tabela_processos[0].pid_esperado == 0);
    CHECK(F[0] == 0);          /* o acordado leva 0 ("o esperado morreu") em r0 */
    CHECK(ret == 0);

    /* o 3 é morto por OUTRO processo; o 2 esperava por ele: acorda, e o atual segue */
    reset();
    poe(0, 1, EXECUCAO);
    poe(1, 2, BLOQUEADO);
    tabela_processos[1].motivo_bloqueio = ESPERA;
    tabela_processos[1].pid_esperado = 3;
    poe(2, 3, PRONTO);
    processo_execucao = 0;
    poe_F(); memcpy(F0, F, sizeof F);
    CHECK(kernel_mata_proc(3, F) == 3);
    CHECK(tabela_processos[2].estado == LIVRE);
    CHECK(tabela_processos[1].estado == PRONTO);
    CHECK(tabela_processos[1].quadro[0] == 0);
    CHECK(processo_execucao == 0);
    CHECK(quadros_iguais(F, F0));

    /* quem espera OUTRO pid não acorda */
    reset();
    poe(0, 1, EXECUCAO);
    poe(1, 2, BLOQUEADO);
    tabela_processos[1].motivo_bloqueio = ESPERA;
    tabela_processos[1].pid_esperado = 4;
    poe(2, 3, PRONTO); poe(3, 4, PRONTO);
    processo_execucao = 0;
    kernel_mata_proc(3, F);
    CHECK(tabela_processos[1].estado == BLOQUEADO);
    CHECK(tabela_processos[1].pid_esperado == 4);
}

static void bloqueia_lendo(int idx, int pid) {
    poe(idx, pid, BLOQUEADO);
    tabela_processos[idx].motivo_bloqueio = LEITURA;
}

static void t_pendencias_leitura(void) {
    printf("[trata_pendencias_leitura]\n");

    /* um leitor bloqueado e um caractere: acorda com o caractere em r0 */
    reset();
    bloqueia_lendo(0, 1);
    cons_poe("A");
    trata_pendencias_leitura();
    CHECK(tabela_processos[0].estado == PRONTO);
    CHECK(tabela_processos[0].motivo_bloqueio == NENHUM);
    CHECK(tabela_processos[0].quadro[0] == 'A');
    CHECK(cons_chamadas_le == 1);

    /* dois leitores e um caractere: só o de menor índice acorda */
    reset();
    bloqueia_lendo(0, 1); bloqueia_lendo(1, 2);
    cons_poe("A");
    trata_pendencias_leitura();
    CHECK(tabela_processos[0].estado == PRONTO);
    CHECK(tabela_processos[1].estado == BLOQUEADO);
    CHECK(tabela_processos[1].motivo_bloqueio == LEITURA);
    CHECK(cons_chamadas_le == 1);

    /* dois leitores e dois caracteres: cada um recebe um, em ordem */
    reset();
    bloqueia_lendo(0, 1); bloqueia_lendo(1, 2);
    cons_poe("xy");
    trata_pendencias_leitura();
    CHECK(tabela_processos[0].quadro[0] == 'x');
    CHECK(tabela_processos[1].quadro[0] == 'y');

    /* ninguém bloqueado lendo: o caractere NÃO pode ser consumido */
    reset();
    poe(0, 1, EXECUCAO);
    cons_poe("A");
    trata_pendencias_leitura();
    CHECK(cons_chamadas_le == 0);
    CHECK(console_disponivel() == 1);

    /* bloqueado por OUTRO motivo não é tocado */
    reset();
    poe(0, 1, BLOQUEADO);
    tabela_processos[0].motivo_bloqueio = ESPERA;
    cons_poe("A");
    trata_pendencias_leitura();
    CHECK(tabela_processos[0].estado == BLOQUEADO);
    CHECK(cons_chamadas_le == 0);

    /* entrada livre com motivo velho não é acordada */
    reset();
    poe(0, 1, LIVRE);
    tabela_processos[0].motivo_bloqueio = LEITURA;
    cons_poe("A");
    trata_pendencias_leitura();
    CHECK(tabela_processos[0].estado == LIVRE);
    CHECK(cons_chamadas_le == 0);
}


static void bloqueia_escrevendo(int idx, int pid, char c) {
    poe(idx, pid, BLOQUEADO);
    tabela_processos[idx].motivo_bloqueio = ESCRITA;
    tabela_processos[idx].c_escrita = c;
}

static void t_console_pronta(void) {
    printf("[console_pronto_escrita: so o bit 0 vale]\n");
    int casos[4][2] = { {0x00, 0}, {0x01, 1}, {0x02, 0}, {0x03, 1} };
    for (int k = 0; k < 4; k++) {
        cons_estado_val = casos[k][0];
        CHECK(console_pronto_escrita() == casos[k][1]);
    }
    cons_estado_val = 1;
}

static void t_kernel_escreve(void) {
    printf("[kernel_escreve: bloqueante]\n");
    int F0[TAM_QUADRO];

    /* 1. console pronta: escreve na hora e devolve 1, sem trocar de processo */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    poe_F(); memcpy(F0, F, sizeof F);
    CHECK(kernel_escreve('A', F) == 1);
    CHECK(strcmp(saida, "A") == 0);
    CHECK(tabela_processos[0].estado == EXECUCAO);
    CHECK(processo_execucao == 0);
    CHECK(quadros_iguais(F, F0));

    /* 2. caractere nulo: ignorado */
    reset();
    poe(0, 1, EXECUCAO);
    processo_execucao = 0;
    CHECK(kernel_escreve(0, F) == 0);
    CHECK(saida_n == 0);

    /* 3. console ocupada: bloqueia, guarda o caractere, troca de processo */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    poe_F(); memcpy(F0, F, sizeof F);
    cons_estado_val = 0;
    int ret = kernel_escreve('B', F);
    CHECK(saida_n == 0);                                     /* nada saiu ainda */
    CHECK(tabela_processos[0].estado == BLOQUEADO);
    CHECK(tabela_processos[0].motivo_bloqueio == ESCRITA);
    CHECK(tabela_processos[0].c_escrita == 'B');             /* o caractere ficou guardado */
    CHECK(quadros_iguais(tabela_processos[0].quadro, F0));
    CHECK(processo_execucao == 1);
    CHECK(quadros_iguais(F, tabela_processos[1].quadro));
    CHECK(ret == F[0]);

    /* 4. a pendência com a console ainda ocupada não escreve */
    trata_pendencias_escrita();
    CHECK(saida_n == 0);
    CHECK(tabela_processos[0].estado == BLOQUEADO);

    /* 5. console pronta de novo: escreve UMA vez e acorda com r0 = 1
     *    (o mesmo valor que o processo veria se não tivesse bloqueado) */
    cons_estado_val = 1;
    trata_pendencias_escrita();
    CHECK(strcmp(saida, "B") == 0);
    CHECK(tabela_processos[0].estado == PRONTO);
    CHECK(tabela_processos[0].motivo_bloqueio == NENHUM);
    CHECK(tabela_processos[0].quadro[0] == 1);
    trata_pendencias_escrita();
    CHECK(strcmp(saida, "B") == 0);                          /* não escreveu de novo */

    /* 6. só o bit 1 ligado ("chegou caractere") NÃO é console pronta */
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    cons_estado_val = 0x02;
    kernel_escreve('C', F);
    CHECK(saida_n == 0);
    CHECK(tabela_processos[0].estado == BLOQUEADO);

    /* 7. ocupada e sem processo atual: -1 e a tabela não muda */
    reset();
    poe(0, 1, PRONTO);
    cons_estado_val = 0;
    struct Processo snap[NUM_PROCESSOS];
    memcpy(snap, tabela_processos, sizeof snap);
    CHECK(kernel_escreve('D', F) == -1);
    CHECK(memcmp(snap, tabela_processos, sizeof snap) == 0);

    /* 8. matar um escritor bloqueado descarta o caractere */
    reset();
    poe(0, 1, EXECUCAO);
    bloqueia_escrevendo(1, 2, 'Z');
    processo_execucao = 0;
    CHECK(kernel_mata_proc(2, F) == 2);
    cons_estado_val = 1;
    trata_pendencias_escrita();
    CHECK(saida_n == 0);

    /* 9. dois escritores, console pronta: saem em ordem de índice, ambos recebem 1 */
    reset();
    bloqueia_escrevendo(0, 1, 'a'); bloqueia_escrevendo(1, 2, 'b');
    trata_pendencias_escrita();
    CHECK(strcmp(saida, "ab") == 0);
    CHECK(tabela_processos[0].quadro[0] == 1);
    CHECK(tabela_processos[1].quadro[0] == 1);
    CHECK(tabela_processos[0].estado == PRONTO);
    CHECK(tabela_processos[1].estado == PRONTO);
}

static void t_so_escalona_escrita(void) {
    printf("[so_escalona trata as pendencias de escrita]\n");

    /* idle: todos bloqueados escrevendo; no tique seguinte o escritor sai e volta */
    reset();
    bloqueia_escrevendo(0, 1, 'k');
    processo_execucao = -1;
    poe_F();
    so_escalona(F);
    CHECK(strcmp(saida, "k") == 0);
    CHECK(processo_execucao == 0);
    CHECK(F[0] == 1);

    /* ordem: o atual acabou de bloquear escrevendo. O salvamento vem ANTES da
     * pendência; se viesse depois, apagaria o r0 = 1 que a pendência escreveu */
    reset();
    bloqueia_escrevendo(0, 1, 'q');
    processo_execucao = 0;
    poe_F();
    so_escalona(F);
    CHECK(strcmp(saida, "q") == 0);
    CHECK(tabela_processos[0].quadro[0] == 1);
    CHECK(F[0] == 1);
}

/* Este teste descreve onde as pendências devem ser tratadas: dentro do
 * so_escalona, DEPOIS de salvar o contexto. Ele falha até isso existir. */
static void t_so_escalona_acorda_leitor(void) {
    printf("[so_escalona trata as pendencias de leitura]\n");

    /* 1. todos bloqueados (idle) e chega um caractere: no próximo tique o
     *    leitor volta a rodar, com o caractere no r0 que será restaurado */
    reset();
    bloqueia_lendo(0, 1);
    processo_execucao = -1;
    poe_F();
    cons_poe("z");
    so_escalona(F);
    CHECK(processo_execucao == 0);
    CHECK(tabela_processos[0].estado == EXECUCAO);
    CHECK(F[0] == 'z');

    /* 2. ordem: o atual acabou de bloquear lendo. O contexto dele é salvo ANTES
     *    de a pendência escrever o caractere no r0 salvo; se fosse depois, o
     *    salvamento apagaria o caractere (o r0 do quadro é o número da chamada) */
    reset();
    bloqueia_lendo(0, 1);
    processo_execucao = 0;
    poe_F();
    cons_poe("q");
    so_escalona(F);
    CHECK(tabela_processos[0].quadro[0] == 'q');
    CHECK(F[0] == 'q');
}

/* função qualquer, só para ter um endereço de entrada de processo */
static void dummy(void) {}

/* ---------- fila de prontos ---------- */

/* Invariante: a fila contém EXATAMENTE os processos em PRONTO, sem repetição,
 * compactada no início (nada depois de uma posição vazia). */
static int fila_ok(void) {
    int vistos[NUM_PROCESSOS];
    memset(vistos, 0, sizeof vistos);
    int n = 0, vazio = 0;
    for (int k = 0; k < NUM_PROCESSOS; k++) {
        int idx = fila_processos[k];
        if (idx == -1) { vazio = 1; continue; }
        if (vazio) return 0;                              /* buraco na fila */
        if (idx < 0 || idx >= NUM_PROCESSOS) return 0;    /* índice inválido */
        if (vistos[idx]) return 0;                        /* repetido */
        if (tabela_processos[idx].estado != PRONTO) return 0;
        vistos[idx] = 1; n++;
    }
    int prontos = 0;
    for (int i = 0; i < NUM_PROCESSOS; i++) if (tabela_processos[i].estado == PRONTO) prontos++;
    return n == prontos;
}

/* a fila é exatamente esperado[0..n-1], com o resto vazio (-1) */
static int fila_igual(const int *esperado, int n) {
    for (int k = 0; k < NUM_PROCESSOS; k++) {
        int quero = (k < n) ? esperado[k] : -1;
        if (fila_processos[k] != quero) return 0;
    }
    return 1;
}

static void cria_n(int n) {
    for (int i = 0; i < n; i++) kernel_cria_proc(dummy);
}

static void t_fila(void) {
    printf("[fila de prontos]\n");

    /* criação: entram na ordem */
    reset();
    cria_n(3);
    CHECK(fila_igual((int[]){0, 1, 2}, 3));
    CHECK(fila_ok());

    /* a cabeça vai executar: sai da fila, os demais avançam */
    muda_estado(0, EXECUCAO);
    CHECK(fila_igual((int[]){1, 2}, 2));
    CHECK(fila_ok());

    /* quem perde a CPU por quantum volta para o FIM */
    muda_estado(0, PRONTO);
    CHECK(fila_igual((int[]){1, 2, 0}, 3));
    CHECK(fila_ok());

    /* morte de um PRONTO no meio da fila: sai dela, os de trás avançam */
    muda_estado(2, LIVRE);
    CHECK(fila_igual((int[]){1, 0}, 2));
    CHECK(fila_ok());

    /* quem vai executar NÃO é obrigatoriamente a cabeça: sai ELE da fila */
    reset();
    cria_n(3);
    muda_estado(2, EXECUCAO);
    CHECK(fila_igual((int[]){0, 1}, 2));
    CHECK(fila_ok());

    /* fila cheia (8 prontos): remover um do meio não deixa duplicata no fim */
    reset();
    cria_n(NUM_PROCESSOS);
    CHECK(fila_igual((int[]){0, 1, 2, 3, 4, 5, 6, 7}, 8));
    muda_estado(3, LIVRE);
    CHECK(fila_igual((int[]){0, 1, 2, 4, 5, 6, 7}, 7));
    CHECK(fila_ok());

    /* fila cheia: a cabeça executa e o último lugar fica vazio (-1) */
    reset();
    cria_n(NUM_PROCESSOS);
    muda_estado(0, EXECUCAO);
    CHECK(fila_igual((int[]){1, 2, 3, 4, 5, 6, 7}, 7));
    CHECK(fila_ok());

    /* mesmo estado: não entra duas vezes */
    reset();
    cria_n(1);
    muda_estado(0, PRONTO);
    muda_estado(0, PRONTO);
    CHECK(fila_igual((int[]){0}, 1));

    /* índice inválido: nada muda */
    reset();
    cria_n(2);
    muda_estado(-1, PRONTO);
    muda_estado(NUM_PROCESSOS, LIVRE);
    CHECK(fila_igual((int[]){0, 1}, 2));

    /* quem não estava na fila (executando ou bloqueado) morre sem mexer nela */
    reset();
    cria_n(3);
    muda_estado(0, EXECUCAO);
    muda_estado(0, LIVRE);
    CHECK(fila_igual((int[]){1, 2}, 2));
    CHECK(fila_ok());

    /* desbloquear: bloqueado volta para o FIM */
    reset();
    cria_n(3);
    muda_estado(0, EXECUCAO);
    muda_estado(0, BLOQUEADO);
    CHECK(fila_igual((int[]){1, 2}, 2));
    muda_estado(0, PRONTO);
    CHECK(fila_igual((int[]){1, 2, 0}, 3));
    CHECK(fila_ok());

    /* reinício (tecla R): estado sujo da execução anterior, fila inclusive */
    reset();
    cria_n(4);
    muda_estado(1, EXECUCAO);
    fila_processos[0] = 7; fila_processos[5] = 3;     /* lixo */
    CHECK(inicializa_processos(F) == 0);
    CHECK(fila_ok());
    CHECK(tabela_processos[0].pid == PID_INIT);
}

static void t_pid_diferente_da_entrada(void) {
    printf("[entrada reaproveitada, pid novo]\n");
    reset();
    int p1 = kernel_cria_proc(dummy);   /* entrada 0 */
    int p2 = kernel_cria_proc(dummy);   /* entrada 1 */
    CHECK(p1 == 1);
    CHECK(p2 == 2);
    CHECK(tabela_processos[0].pid == 1);
    CHECK(tabela_processos[1].pid == 2);
    CHECK(tabela_processos[1].estado == PRONTO);

    libera_entrada(1);                  /* o processo da entrada 1 morre */
    int p3 = kernel_cria_proc(dummy);   /* a entrada 1 é reaproveitada */
    CHECK(p3 == 3);                     /* mas o pid NÃO */
    CHECK(tabela_processos[1].pid == 3);
    CHECK(tabela_processos[1].estado == PRONTO);
    CHECK(tabela_processos[1].quadro[REG_SR] == 0);
}

/* ---------- exercício seu ---------- */
static void t_cria_proc_tabela_cheia(void) {
    printf("[kernel_cria_proc com a tabela cheia]  (TODO: escreva você)\n");
    /* Ideia: encha as 8 entradas, guarde next_pid, chame kernel_cria_proc(dummy) e confira
     *   - que o retorno é -1;
     *   - que next_pid NÃO mudou (nenhum pid foi gasto à toa).
     * Dica: reset() e poe() já fazem o trabalho pesado.
     * Use a função dummy (abaixo), NÃO o init: referenciar o init faria o linker
     * exigir cria_proc/mata_proc/escreve, que só existem no assembly. */
}

int main(void) {
    t_tabela_e_pid();
    t_libera_entrada();
    t_monta_quadro_inicial();
    t_escolhe_proximo();
    t_so_escalona();
    t_kernel_mata_proc();
    t_kernel_le();
    t_kernel_espera_proc();
    t_morte_acorda_esperando();
    t_pendencias_leitura();
    t_so_escalona_acorda_leitor();
    t_console_pronta();
    t_kernel_escreve();
    t_so_escalona_escrita();
    t_reinicio();
    t_pid_diferente_da_entrada();
    t_fila();
    t_cria_proc_tabela_cheia();

    printf("\n%d verificacoes, %d falha(s)\n", total, falhas);
    return falhas ? 1 : 0;
}