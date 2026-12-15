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

#define TESTE   /* kernel.c não define mem_ptr: ela é um dublê, abaixo */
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
static char saida[4096];
static int saida_n = 0;
int escreve_caractere(int c) {
    if (saida_n < (int)sizeof saida - 1) {
        saida[saida_n++] = (char)c;
        saida[saida_n] = '\0';
    }
    return 0x5A5A;   /* o retorno real é lixo (o que sobrou em r0): o kernel não pode usá-lo */
}

/* dublê de escreve_inteiro (no simulador é bios_imprime_dec): escreve o decimal na mesma saida */
int escreve_inteiro(int c) {
    char buf[16];
    snprintf(buf, sizeof buf, "%d", c);
    for (char *p = buf; *p; p++) escreve_caractere(*p);
    return 0;
}

/* dublê de espera_tecla (no simulador espera uma tecla na porta 2): não bloqueia.
 * Conta as pausas e guarda em que posição da saída cada uma aconteceu. */
static int pausas = 0;
static int pausa_pos[16];
void espera_tecla(void) {
    if (pausas < 16) pausa_pos[pausas] = saida_n;
    pausas++;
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


/* ---------- T3: memória física e disco simulados ---------- */

#define PRIMEIRO_LIVRE_TESTE 20          /* o "kernel" ocupa os quadros 0 a 19 */
static int mem_sim[MAX_QUADROS][TAM_QUADRO_MEM / 2];
int *mem_ptr(int q) { return mem_sim[q]; }
int fim_imagem(void) { return PRIMEIRO_LIVRE_TESTE * TAM_QUADRO_MEM; }

/* o programa k tem disco_tamanho[k] bytes e fica na trilha k; o setor 0 começa com esse tamanho
 * (é o cabeçalho que o crt0.asm grava) e a palavra 1 de cada setor diz de onde ele veio */
static int disco_tamanho[NUM_PROGRAMAS];
static int disco_leituras = 0;
static int disco_ultima[NUM_PROGRAMAS][18];   /* valor da última palavra de cada setor (0 = nada de especial) */
static int disco_falha_na_leitura = 0;    /* n > 0: a n-ésima leitura devolve erro */
int disco_le_setor(int face, int trilha, int setor, int endereco) {
    disco_leituras++;
    if (disco_falha_na_leitura && disco_leituras == disco_falha_na_leitura) return 2;
    if (face != 0 || trilha < 0 || trilha >= NUM_PROGRAMAS || setor < 0 || setor >= 18) return 2;
    if (endereco < 0 || endereco % TAM_QUADRO_MEM != 0) return 2;
    int q = endereco / TAM_QUADRO_MEM;
    if (q >= MAX_QUADROS) return 2;
    for (int i = 0; i < TAM_QUADRO_MEM / 2; i++) mem_sim[q][i] = 0;
    mem_sim[q][1] = trilha * 100 + setor + 1;
    mem_sim[q][TAM_QUADRO_MEM / 2 - 1] = disco_ultima[trilha][setor];
    if (setor == 0) mem_sim[q][0] = disco_tamanho[trilha];
    return 0;
}

/* quantos quadros de usuário estão ocupados */
#define QUADROS_USADOS() (quadros_alocados)

/* F = o quadro "empilhado pela CPU" (no simulador, fica em pilha_sistema-32) */
static int F[TAM_QUADRO];

static void reset(void) {
    memset(tabela_processos, 0, sizeof tabela_processos);
    memset(F, 0, sizeof F);
    memset(mem_sim, 0x5A, sizeof mem_sim);          /* lixo: o gerenciador tem que entregar quadros zerados */
    mem_inicializa(PRIMEIRO_LIVRE_TESTE);
    repl_inicializa();
    for (int i = 0; i < NUM_PROGRAMAS; i++) disco_tamanho[i] = 100;
    disco_tamanho[PROG_INIT] = 600;                 /* 2 páginas de código */
    disco_tamanho[PROG_CONTADOR] = 100;             /* 1 página */
    disco_tamanho[PROG_SEGFAULT] = 300;
    disco_tamanho[PROG_ESCRITA_CODIGO] = 700;       /* 2 páginas */
    disco_leituras = 0; disco_falha_na_leitura = 0;
    memset(disco_ultima, 0, sizeof disco_ultima);
    processo_execucao = -1;
    next_pid = 1;
    halt_chamado = 0;
    saida_n = 0;
    saida[0] = '\0';
    pausas = 0;
    paginas_metricas = TRUE;
    cons_n = 0; cons_ini = 0; cons_chamadas_le = 0; cons_n_forcado = 0; cons_estado_val = 1;
    for (int i = 0; i < NUM_PROCESSOS; i++) fila_processos[i] = -1;
    limpa_metricas();
    quantum_restante = 0;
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
    CHECK(tabela_processos[3].quadro[REG_SR] == SR_PAGINACAO);   /* usuário, P=1, interrupções ligadas */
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
    int pids_ruins[2] = { 99, -1 };      /* o pid 0 agora significa "eu mesmo": tem teste próprio, abaixo */
    for (int k = 0; k < 2; k++) {
        CHECK(kernel_mata_proc(pids_ruins[k], F) == -1);
        CHECK(memcmp(snap, tabela_processos, sizeof snap) == 0);
        CHECK(processo_execucao == 0);
    }
    CHECK(halt_chamado == 0);
    CHECK(saida_n == 0);                  /* nada é impresso se o init não morre */

    /* c2. pid 0 sem nenhum processo em execução: não há "eu mesmo" */
    reset();
    poe(0, 1, PRONTO);
    CHECK(kernel_mata_proc(0, F) == -1);
    CHECK(tabela_processos[0].estado == PRONTO);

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
    for (int i = 0; i < n; i++) kernel_cria_proc(PROG_CONTADOR);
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
    int p1 = kernel_cria_proc(PROG_CONTADOR);   /* entrada 0 */
    int p2 = kernel_cria_proc(PROG_CONTADOR);   /* entrada 1 */
    CHECK(p1 == 1);
    CHECK(p2 == 2);
    CHECK(tabela_processos[0].pid == 1);
    CHECK(tabela_processos[1].pid == 2);
    CHECK(tabela_processos[1].estado == PRONTO);

    libera_entrada(1);                  /* o processo da entrada 1 morre */
    int p3 = kernel_cria_proc(PROG_CONTADOR);   /* a entrada 1 é reaproveitada */
    CHECK(p3 == 3);                     /* mas o pid NÃO */
    CHECK(tabela_processos[1].pid == 3);
    CHECK(tabela_processos[1].estado == PRONTO);
    CHECK(tabela_processos[1].quadro[REG_SR] == SR_PAGINACAO);
}



static void t_cria_proc_tabela_cheia(void) {
    printf("[kernel_cria_proc com a tabela cheia]\n");
    reset();
    for (int i = 0; i < NUM_PROCESSOS; i++) CHECK(kernel_cria_proc(PROG_CONTADOR) == i + 1);
    int antes_pid = next_pid, antes_criados = num_processos_criados;
    CHECK(kernel_cria_proc(PROG_CONTADOR) == -1);
    CHECK(next_pid == antes_pid);                    /* nenhum pid gasto à toa */
    CHECK(num_processos_criados == antes_criados);   /* nem processo contado   */
}


/* =====================================================================
 * Testes do T2 parte III: quantum, prioridade e métricas
 * ===================================================================== */

/* avança o relógio n ticks, como se o gancho do relógio disparasse n vezes */
static void avanca(int n) { for (int i = 0; i < n; i++) so_tick(F); }

/* soma dos tempos de um registro do histórico */
static int soma_tempos(int pid) {
    int t = 0;
    for (int e = 0; e < 4; e++) t += historico_metricas[pid - 1].tempo_total_estado[e];
    return t;
}

static void t_overflow_da_prioridade(void) {
    printf("[prioridade cabe em 16 bits]\n");
    /* o int do mcc vai até 32767: a conta t_exec*ESCALA_PRIO e (prio+uso) não pode passar disso */
    CHECK((long)T_QUANTUM * ESCALA_PRIO <= 32767);
    CHECK(2L * ESCALA_PRIO <= 32767);
}

static void t_atualiza_prio(void) {
    printf("[atualiza_prio]\n");
    reset();
    poe(0, 1, PRONTO);
    int ini = ESCALA_PRIO / 2;

    tabela_processos[0].prioridade = ini; quantum_restante = T_QUANTUM;      /* usou 0%   */
    atualiza_prio(0);
    CHECK(tabela_processos[0].prioridade == (ini + 0) / 2);

    tabela_processos[0].prioridade = ini; quantum_restante = 0;              /* usou 100% */
    atualiza_prio(0);
    CHECK(tabela_processos[0].prioridade == (ini + ESCALA_PRIO) / 2);

    tabela_processos[0].prioridade = ini; quantum_restante = T_QUANTUM / 2;  /* usou 50%  */
    atualiza_prio(0);
    CHECK(tabela_processos[0].prioridade == (ini + ESCALA_PRIO / 2) / 2);

    atualiza_prio(-1);                 /* índices inválidos não podem quebrar */
    atualiza_prio(NUM_PROCESSOS);
    CHECK(1);
}

static void t_escolhe_por_prioridade(void) {
    printf("[escolha por prioridade x round-robin]\n");
    int salvo = escalonador;
    for (int e = 0; e < 2; e++) {
        escalonador = e;
        reset();
        poe(0, 1, PRONTO); poe(1, 2, PRONTO); poe(2, 3, PRONTO);
        tabela_processos[0].prioridade = 800;
        tabela_processos[1].prioridade = 300;
        tabela_processos[2].prioridade = 500;
        poe_F();
        so_escalona(F);
        /* RR escolhe a cabeça (0); PRIO escolhe a menor prioridade numérica (1) */
        CHECK(processo_execucao == (e == ESCALONADOR_PRIO ? 1 : 0));
        CHECK(quantum_restante == T_QUANTUM);
        CHECK(fila_ok());

        /* empate: vence quem está antes na fila */
        reset();
        poe(0, 1, PRONTO); poe(1, 2, PRONTO);
        tabela_processos[0].prioridade = 400; tabela_processos[1].prioridade = 400;
        so_escalona(F);
        CHECK(processo_execucao == 0);
    }
    escalonador = salvo;
}

static void t_so_tick_quantum(void) {
    printf("[so_tick: expiração do quantum]\n");
    int salvo = escalonador;
    for (int e = 0; e < 2; e++) {
        escalonador = e;
        reset();
        poe(0, 1, PRONTO); poe(1, 2, PRONTO);
        poe_F();
        so_escalona(F);
        CHECK(processo_execucao == 0);

        avanca(T_QUANTUM - 1);
        CHECK(processo_execucao == 0);
        CHECK(quantum_restante == 1);
        CHECK(tempo_total_exec == T_QUANTUM - 1);
        CHECK(contagem_interrupcoes[RELOGIO] == T_QUANTUM - 1);
        CHECK(num_preempcoes == 0);

        avanca(1);                                  /* o quantum zera: preempção */
        CHECK(processo_execucao == 1);
        CHECK(tabela_processos[0].estado == PRONTO);
        CHECK(tabela_processos[1].estado == EXECUCAO);
        CHECK(fila_processos[0] == 0 && fila_processos[1] == -1);
        CHECK(quantum_restante == T_QUANTUM);
        CHECK(num_preempcoes == 1);
        CHECK(tabela_processos[0].num_preempcoes == 1);
        CHECK(tabela_processos[1].num_preempcoes == 0);
        for (int i = 0; i < TAM_QUADRO; i++) CHECK(tabela_processos[0].quadro[i] == 100 + i); /* salvou o 0 */
        for (int i = 0; i < TAM_QUADRO; i++) CHECK(F[i] == 200 + i);                           /* restaurou o 1 */

        avanca(T_QUANTUM);                          /* volta ao 0 (empate de prio => ordem da fila) */
        CHECK(processo_execucao == 0);
        CHECK(num_preempcoes == 2);
        CHECK(fila_ok());
    }
    escalonador = salvo;
}

static void t_so_tick_fila_vazia(void) {
    printf("[so_tick: único pronto expira o quantum]\n");
    reset();
    poe(0, 1, PRONTO);
    poe_F();
    so_escalona(F);
    avanca(T_QUANTUM);
    /* continua rodando, com quantum novo. DECISÃO ATUAL: a expiração conta como preempção
     * mesmo sem troca real. Se mudar a decisão, mude estas duas linhas. */
    CHECK(processo_execucao == 0);
    CHECK(tabela_processos[0].estado == EXECUCAO);
    CHECK(quantum_restante == T_QUANTUM);
    CHECK(num_preempcoes == 1);
    for (int i = 0; i < TAM_QUADRO; i++) CHECK(F[i] == 100 + i);
    CHECK(fila_ok());
}

static void t_so_tick_acordado_e_preemptado(void) {
    printf("[so_tick: acordado e preemptado no mesmo tique]\n");
    int salvo = escalonador;
    for (int e = 0; e < 2; e++) {
        escalonador = e;
        reset();
        poe(0, 1, PRONTO);
        poe(1, 2, BLOQUEADO); tabela_processos[1].motivo_bloqueio = LEITURA;
        poe(2, 3, PRONTO);
        poe_F();
        so_escalona(F);                              /* fila [0,2]; executa o 0 */
        CHECK(processo_execucao == 0);
        avanca(T_QUANTUM - 1);
        cons_poe("Z");
        avanca(1);
        /* as pendências rodam ANTES do rebaixamento: fila [2,1,0] */
        CHECK(processo_execucao == 2);
        CHECK(fila_processos[0] == 1 && fila_processos[1] == 0 && fila_processos[2] == -1);
        CHECK(tabela_processos[1].estado == PRONTO);
        CHECK(tabela_processos[1].quadro[0] == 'Z');
        CHECK(fila_ok());
    }
    escalonador = salvo;
}

static void t_so_tick_idle(void) {
    printf("[so_tick: sem processo (idle)]\n");
    reset();
    poe_F();
    processo_execucao = -1;
    avanca(3);
    CHECK(tempo_total_exec == 3);
    CHECK(tempo_total_ocioso == 3);
    CHECK(processo_execucao == -1);
    CHECK(quantum_restante == 0);
    CHECK(F[REG_IP] == (int)idle_loop);
    CHECK(F[REG_SP] == (int)&idle_pilha[TAM_QUADRO]);

    /* um leitor bloqueado acorda durante o idle */
    poe(0, 1, BLOQUEADO); tabela_processos[0].motivo_bloqueio = LEITURA;
    cons_poe("k");
    avanca(1);
    CHECK(tempo_total_ocioso == 4);                  /* o tique começou ocioso */
    CHECK(processo_execucao == 0);
    CHECK(F[0] == 'k');
}

static void t_prioridade_io_vs_cpu(void) {
    printf("[prioridade: quem bloqueia cedo passa na frente]\n");
    int salvo = escalonador;
    for (int e = 0; e < 2; e++) {
        escalonador = e;
        reset();
        poe(0, 1, PRONTO); poe(1, 2, PRONTO); poe(2, 3, PRONTO);   /* A (CPU), B (E/S), C (CPU) */
        poe_F();
        so_escalona(F);
        CHECK(processo_execucao == 0);
        avanca(T_QUANTUM);                           /* A gasta o quantum todo e sofre preempção */
        CHECK(processo_execucao == 1);               /* B */
        avanca(1);
        kernel_le(F);                                /* B pede entrada, não há nada: bloqueia cedo */
        CHECK(tabela_processos[1].estado == BLOQUEADO);
        CHECK(processo_execucao == 2);               /* C */
        CHECK(tabela_processos[1].prioridade < tabela_processos[0].prioridade);

        cons_poe("x");
        avanca(T_QUANTUM);                           /* B acorda no 1º tique; C esgota o quantum */
        CHECK(tabela_processos[1].quadro[0] == 'x');
        /* fila: [A,B,C]. RR escolhe A. PRIO escolhe B (prio baixa, pois bloqueou cedo). */
        CHECK(processo_execucao == (e == ESCALONADOR_PRIO ? 1 : 0));
        CHECK(fila_ok());
    }
    escalonador = salvo;
}

static void t_metricas_muda_estado(void) {
    printf("[métricas: contabilidade em muda_estado]\n");
    reset();
    tempo_total_exec = 5;
    int pid = kernel_cria_proc(PROG_CONTADOR);               /* entrada 0, nasce no tick 5 */
    struct Processo *p = &tabela_processos[0];
    CHECK(pid == 1);
    CHECK(num_processos_criados == 1);
    CHECK(p->data_criacao == 5);
    CHECK(p->num_vezes_estado[PRONTO] == 1);

    tempo_total_exec = 8;  muda_estado(0, EXECUCAO);          /* 3 ticks pronto */
    CHECK(p->tempo_total_estado[PRONTO] == 3);
    CHECK(p->num_respostas == 0);                             /* 1ª vez: não é "resposta" */
    tempo_total_exec = 10; muda_estado(0, BLOQUEADO);         /* 2 executando */
    CHECK(p->tempo_total_estado[EXECUCAO] == 2);
    tempo_total_exec = 15; muda_estado(0, PRONTO);            /* 5 bloqueado */
    CHECK(p->tempo_total_estado[BLOQUEADO] == 5);
    CHECK(p->esperando_resposta == TRUE);
    tempo_total_exec = 17; muda_estado(0, EXECUCAO);          /* 2 pronto: tempo de resposta */
    CHECK(p->tempo_total_estado[PRONTO] == 5);
    CHECK(p->tempo_resposta_total == 2 && p->num_respostas == 1);
    CHECK(p->esperando_resposta == FALSE);
    CHECK(p->num_vezes_estado[PRONTO] == 2);
    CHECK(p->num_vezes_estado[EXECUCAO] == 2);
    CHECK(p->num_vezes_estado[BLOQUEADO] == 1);

    tempo_total_exec = 20;
    CHECK(libera_entrada(0) == 1);                            /* devolve o pid que morreu */
    struct MetricasProcessos *m = &historico_metricas[0];
    CHECK(m->pid == 1);
    CHECK(m->tempo_retorno == 15);
    CHECK(soma_tempos(1) == m->tempo_retorno);                /* invariante */
    CHECK(m->tempo_total_estado[PRONTO] == 5);
    CHECK(m->tempo_total_estado[EXECUCAO] == 5);
    CHECK(m->tempo_total_estado[BLOQUEADO] == 5);
    CHECK(m->tempo_medio_resposta == 2);
    CHECK(tabela_processos[0].pid == 0 && tabela_processos[0].estado == LIVRE);
}

static void t_metricas_sem_resposta(void) {
    printf("[métricas: processo que nunca bloqueou]\n");
    reset();
    kernel_cria_proc(PROG_CONTADOR);
    tempo_total_exec = 4; muda_estado(0, EXECUCAO);
    tempo_total_exec = 9;
    libera_entrada(0);                                        /* não pode dividir por zero */
    CHECK(historico_metricas[0].pid == 1);
    CHECK(historico_metricas[0].tempo_medio_resposta == 0);
    CHECK(historico_metricas[0].tempo_retorno == 9);
    CHECK(soma_tempos(1) == 9);
}

static void t_metricas_entrada_reaproveitada(void) {
    printf("[métricas: entrada reaproveitada não herda lixo]\n");
    reset();
    kernel_cria_proc(PROG_CONTADOR);
    struct Processo *p = &tabela_processos[0];
    p->num_preempcoes = 3; p->tempo_total_estado[PRONTO] = 99; p->num_vezes_estado[EXECUCAO] = 7;
    p->num_respostas = 4; p->tempo_resposta_total = 40; p->esperando_resposta = TRUE;
    libera_entrada(0);

    tempo_total_exec = 30;
    int pid = kernel_cria_proc(PROG_CONTADOR);                        /* mesma entrada 0, pid novo */
    CHECK(pid == 2);
    CHECK(p->data_criacao == 30);
    CHECK(p->num_preempcoes == 0);
    for (int e = 0; e < 4; e++) CHECK(p->tempo_total_estado[e] == 0);
    CHECK(p->num_vezes_estado[EXECUCAO] == 0);
    CHECK(p->num_vezes_estado[PRONTO] == 1);
    CHECK(p->num_respostas == 0 && p->tempo_resposta_total == 0 && p->esperando_resposta == FALSE);
    CHECK(p->tick_ultimo_estado == 30);
}

static void t_metricas_invariantes(void) {
    printf("[métricas: invariantes ao longo de uma execução]\n");
    int salvo = escalonador;
    for (int e = 0; e < 2; e++) {
        escalonador = e;
        /* cenário: A e B competem; A lê da console (bloqueia, idle, acorda) */
        reset();
        poe(0, 1, PRONTO);
        poe_F();
        so_escalona(F);
        avanca(1);
        kernel_le(F);                                /* bloqueia: ninguém pronto => idle */
        CHECK(processo_execucao == -1);
        avanca(5);
        cons_poe("q");
        avanca(1);                                   /* acorda no idle */
        CHECK(processo_execucao == 0);
        avanca(2);
        encerra_processos();
        CHECK(halt_chamado == 1);
        CHECK(todas_livres());
        CHECK(tempo_total_exec == 9);
        CHECK(tempo_total_ocioso == 6);
        CHECK(historico_metricas[0].tempo_retorno == 9);
        CHECK(soma_tempos(1) == historico_metricas[0].tempo_retorno);
        CHECK(historico_metricas[0].tempo_total_estado[EXECUCAO] + tempo_total_ocioso == tempo_total_exec);
        CHECK(historico_metricas[0].tempo_total_estado[BLOQUEADO] == 6);
        CHECK(strstr(saida, "Fim do S.O.") != NULL);

        /* cenário com preempção: 3 processos, soma de tempos de execução + ocioso = total */
        reset();
        poe(0, 1, PRONTO); poe(1, 2, PRONTO); poe(2, 3, PRONTO);
        poe_F();
        so_escalona(F);
        avanca(3 * T_QUANTUM + 4);
        encerra_processos();
        int soma_exec = 0;
        for (int pid = 1; pid <= 3; pid++) {
            CHECK(historico_metricas[pid - 1].pid == pid);
            CHECK(historico_metricas[pid - 1].tempo_retorno == tempo_total_exec);
            CHECK(soma_tempos(pid) == historico_metricas[pid - 1].tempo_retorno);
            soma_exec += historico_metricas[pid - 1].tempo_total_estado[EXECUCAO];
        }
        CHECK(soma_exec + tempo_total_ocioso == tempo_total_exec);
        CHECK(num_preempcoes == (3 * T_QUANTUM + 4) / T_QUANTUM);   /* uma expiração a cada T_QUANTUM ticks */
    }
    escalonador = salvo;
}

static void t_contagem_syscalls(void) {
    printf("[contagem de chamadas de sistema]\n");
    reset();
    poe(0, 1, EXECUCAO); poe(1, 2, PRONTO);
    processo_execucao = 0;
    poe_F();
    int c = contagem_interrupcoes[SYSCALL];

    kernel_escreve('\0', F);        CHECK(contagem_interrupcoes[SYSCALL] == c + 1); c++;   /* conta mesmo sem fazer nada */
    kernel_escreve('a', F);         CHECK(contagem_interrupcoes[SYSCALL] == c + 1); c++;
    kernel_espera_proc(99, F);      CHECK(contagem_interrupcoes[SYSCALL] == c + 1); c++;   /* erro também conta */
    kernel_mata_proc(99, F);        CHECK(contagem_interrupcoes[SYSCALL] == c + 1); c++;
    kernel_cria_proc(PROG_CONTADOR);        CHECK(contagem_interrupcoes[SYSCALL] == c + 1); c++;   /* sucesso */
    for (int i = 0; i < NUM_PROCESSOS; i++) kernel_cria_proc(PROG_CONTADOR);
    c = contagem_interrupcoes[SYSCALL];
    kernel_cria_proc(PROG_CONTADOR);        CHECK(contagem_interrupcoes[SYSCALL] == c + 1); c++;   /* tabela cheia */
    cons_poe("a");
    kernel_le(F);                   CHECK(contagem_interrupcoes[SYSCALL] == c + 1); c++;   /* com caractere */
    kernel_le(F);                   CHECK(contagem_interrupcoes[SYSCALL] == c + 1); c++;   /* bloqueando */
}

static void t_reinicio_limpa_metricas(void) {
    printf("[reinício: sobras do boot anterior não vão para o histórico]\n");
    reset();
    /* sobras de uma execução anterior (a memória não é zerada no reinício) */
    poe(2, 5, PRONTO); poe(4, 6, BLOQUEADO); poe(6, MAX_HISTORICO + 4, PRONTO);  /* pid fora do histórico */
    tempo_total_exec = 123; num_preempcoes = 9; contagem_interrupcoes[RELOGIO] = 77;
    num_processos_criados = 6;
    CHECK(inicializa_processos(F) == 0);
    CHECK(tabela_processos[0].pid == PID_INIT);
    CHECK(num_processos_criados == 1);                       /* só o init */
    CHECK(tempo_total_exec == 0 && tempo_total_ocioso == 0 && num_preempcoes == 0);
    CHECK(contagem_interrupcoes[RELOGIO] == 0);
    CHECK(contagem_interrupcoes[BOOT] == 1);
    for (int i = 0; i < MAX_HISTORICO; i++) CHECK(historico_metricas[i].pid == 0);  /* histórico vazio */
    CHECK(fila_ok());
}

static void t_historico_limite(void) {
    printf("[histórico: limites do vetor]\n");
    /* o último pid que cabe é MAX_HISTORICO (índice MAX_HISTORICO-1) */
    reset();
    next_pid = MAX_HISTORICO;
    int pid = kernel_cria_proc(PROG_CONTADOR);
    CHECK(pid == MAX_HISTORICO);
    libera_entrada(0);
    CHECK(historico_metricas[MAX_HISTORICO - 1].pid == MAX_HISTORICO);

    /* o seguinte NÃO cabe: tem que ser ignorado sem escrever fora do vetor */
    reset();
    next_pid = MAX_HISTORICO + 1;
    int g2 = num_processos_criados, g3 = tempo_total_ocioso, g4 = num_preempcoes;
    int g5 = quantum_restante, g6 = contagem_interrupcoes[0];
    pid = kernel_cria_proc(PROG_CONTADOR);
    CHECK(pid == MAX_HISTORICO + 1);
    g2++;
    libera_entrada(0);
    CHECK(num_processos_criados == g2);
    CHECK(tempo_total_ocioso == g3 && num_preempcoes == g4 && quantum_restante == g5);
    CHECK(contagem_interrupcoes[0] == g6);
    CHECK(tabela_processos[0].estado == LIVRE && tabela_processos[0].pid == 0);
}


/* =====================================================================
 * print_metricas: formato, valores, paginação e integração com encerra
 * ===================================================================== */

static void preenche_hist(int pid, int ret, int pre, int resp, int v0, int v1, int v2, int t0, int t1, int t2) {
    struct MetricasProcessos *m = &historico_metricas[pid - 1];
    m->pid = pid; m->tempo_retorno = ret; m->num_preempcoes = pre; m->tempo_medio_resposta = resp;
    m->num_vezes_estado[PRONTO] = v0; m->num_vezes_estado[EXECUCAO] = v1; m->num_vezes_estado[BLOQUEADO] = v2;
    m->tempo_total_estado[PRONTO] = t0; m->tempo_total_estado[EXECUCAO] = t1; m->tempo_total_estado[BLOQUEADO] = t2;
}

static void t_print_metricas_formato(void) {
    printf("[print_metricas: formato e valores]\n");
    reset();
    num_processos_criados = 7; num_preempcoes = 4; tempo_total_exec = 123; tempo_total_ocioso = 9;
    contagem_interrupcoes[BOOT] = 1; contagem_interrupcoes[SYSCALL] = 31; contagem_interrupcoes[CONSOLE] = 2;
    contagem_interrupcoes[DISCO] = 0; contagem_interrupcoes[RELOGIO] = 120;
    contagem_interrupcoes[VIOLACAO_SEGMENTO] = 1; contagem_interrupcoes[AUSENCIA_QUADRO] = 3;
    num_faltas_pagina = 2;
    preenche_hist(2, 15, 1, 2, 3, 4, 5, 6, 7, 8);
    historico_metricas[1].faltas_pagina = 4;
    preenche_hist(5, 40, 0, 0, 1, 1, 0, 0, 40, 0);
    print_metricas();

    CHECK(strstr(saida, "=== METRICAS DO S.O. ===") != NULL);
    CHECK(strstr(saida, "Processos criados: 7  |  Preempcoes: 4\n") != NULL);
    CHECK(strstr(saida, "Tempo execucao (ticks): 123  |  Tempo ocioso: 9\n") != NULL);
    CHECK(strstr(saida, "Interrupcoes -> Boot:1 Sys:31 Con:2 Dsk:0 Rel:120\n") != NULL);
    CHECK(strstr(saida, "Excecoes -> Seg:1 Priv:0 Div0:0 Ileg:0 Pag:3\n") != NULL);
    char livres[96];
    snprintf(livres, sizeof livres, "Memoria -> Quadros livres:%d de %d | Limite:%d | Politica:LRU\n",
             MAX_QUADROS - PRIMEIRO_LIVRE_TESTE, MAX_QUADROS - PRIMEIRO_LIVRE_TESTE, MAX_QUADROS);
    CHECK(strstr(saida, livres) != NULL);
    CHECK(strstr(saida, "Paginas -> Faltas:2 Precargas:0 Substituicoes:0 Falhas de memoria:0\n") != NULL);
    /* a ordem dos campos P/E/B tem que bater com os estados */
    CHECK(strstr(saida, "PID 2 | Retorno:15 | Preemp:1 | Resp.Med:2 | Vezes(P/E/B):3/4/5 | Tempo(P/E/B):6/7/8 | Faltas:4\n") != NULL);
    CHECK(strstr(saida, "PID 5 | Retorno:40 | Preemp:0 | Resp.Med:0 | Vezes(P/E/B):1/1/0 | Tempo(P/E/B):0/40/0 | Faltas:0\n") != NULL);
    CHECK(strstr(saida, "PID 3 ") == NULL && strstr(saida, "PID 1 ") == NULL);   /* só quem tem registro */
    CHECK(strstr(saida, "PID 2 ") < strstr(saida, "PID 5 "));                    /* em ordem de pid */
    CHECK(strstr(saida, "Fim do S.O.") != NULL);                                 /* o teste de regressão do init.c */
    /* o console mostra 5 linhas: uma pausa depois da 1ª página (título, processos, tempos, interrupções),
     * outra depois da 2ª (exceções, memória, páginas) e então os processos */
    CHECK(pausas == 2);
    CHECK(strstr(saida, "Interrupcoes ->") < saida + pausa_pos[0] && saida + pausa_pos[0] <= strstr(saida, "Excecoes ->"));
    CHECK(strstr(saida, "Paginas ->") < saida + pausa_pos[1] && saida + pausa_pos[1] <= strstr(saida, "PID 2 "));
    CHECK(strstr(saida, "-- Pressione") != NULL && strstr(saida, "-- Pressione") < saida + pausa_pos[0]);
    CHECK(strstr(saida, "=== METRICAS DO S.O. ===") == saida);           /* o título é a primeira linha da tela */
}

static void t_print_metricas_paginacao(void) {
    printf("[print_metricas: paginação de 4 em 4]\n");
    int n_proc[]  = { 0, 1, 4, 5, 8, 9, 16 };
    int esperado[] = { 2, 2, 2, 3, 3, 4, 5 };    /* 2 pausas gerais + 1 a cada 4 processos, menos depois do último */
    for (int k = 0; k < 7; k++) {
        reset();
        for (int pid = 1; pid <= n_proc[k]; pid++) preenche_hist(pid, pid, 0, 0, 1, 1, 0, 0, pid, 0);
        print_metricas();
        CHECK(pausas == esperado[k]);
        CHECK(strstr(saida, "Fim do S.O.") != NULL);
        for (int pid = 1; pid <= n_proc[k]; pid++) {     /* ninguém some entre as páginas */
            char buf[32]; snprintf(buf, sizeof buf, "PID %d |", pid);
            CHECK(strstr(saida, buf) != NULL);
        }
    }
    /* a segunda pausa cai entre o 4º e o 5º processo */
    reset();
    for (int pid = 1; pid <= 5; pid++) preenche_hist(pid, pid, 0, 0, 1, 1, 0, 0, pid, 0);
    print_metricas();
    CHECK(pausas == 3);
    CHECK(strstr(saida, "PID 4 |") < saida + pausa_pos[2]);
    CHECK(saida + pausa_pos[2] <= strstr(saida, "PID 5 |"));
    /* registros vazios no meio do vetor são pulados e não contam para a página */
    reset();
    preenche_hist(1, 1, 0, 0, 1, 1, 0, 0, 1, 0);
    preenche_hist(9, 9, 0, 0, 1, 1, 0, 0, 9, 0);
    print_metricas();
    CHECK(pausas == 2);
}

static void t_print_metricas_pelo_encerra(void) {
    printf("[print_metricas: chamado por encerra_processos com dados reais]\n");
    reset();
    for (int i = 0; i < 3; i++) CHECK(kernel_cria_proc(PROG_CONTADOR) == i + 1);
    so_escalona(F);
    avanca(3 * T_QUANTUM + 4);
    int total_ticks = tempo_total_exec;
    encerra_processos();
    CHECK(halt_chamado == 1);
    CHECK(pausas == 2);                                   /* 3 processos: cabem numa página (mais as 2 do bloco geral) */
    char esperado[64];
    snprintf(esperado, sizeof esperado, "Processos criados: 3  |  Preempcoes: %d\n", num_preempcoes);
    CHECK(strstr(saida, esperado) != NULL);
    snprintf(esperado, sizeof esperado, "Tempo execucao (ticks): %d  |  Tempo ocioso: 0\n", total_ticks);
    CHECK(strstr(saida, esperado) != NULL);
    snprintf(esperado, sizeof esperado, "Rel:%d\n", total_ticks);
    CHECK(strstr(saida, esperado) != NULL);               /* um tique do relógio por avanca() */
    for (int pid = 1; pid <= 3; pid++) {
        snprintf(esperado, sizeof esperado, "PID %d | Retorno:%d |", pid, total_ticks);
        CHECK(strstr(saida, esperado) != NULL);
    }
    CHECK(strstr(saida, "Fim do S.O.") != NULL);
    CHECK(todas_livres());
}


static void t_print_metricas_sem_paginacao(void) {
    printf("[print_metricas: paginas_metricas desligada]\n");
    int n_proc[] = { 0, 1, 4, 5, 9, 16 };
    for (int k = 0; k < 6; k++) {
        reset();
        paginas_metricas = FALSE;
        for (int pid = 1; pid <= n_proc[k]; pid++) preenche_hist(pid, pid, 0, 0, 1, 1, 0, 0, pid, 0);
        print_metricas();
        CHECK(pausas == 0);                                   /* nunca espera tecla */
        CHECK(strstr(saida, "Pressione") == NULL);
        CHECK(strstr(saida, "Mais processos") == NULL);
        CHECK(strstr(saida, "=== METRICAS DO S.O. ===") != NULL);
        CHECK(strstr(saida, "Interrupcoes ->") != NULL);
        CHECK(strstr(saida, "Fim do S.O.") != NULL);
        for (int pid = 1; pid <= n_proc[k]; pid++) {          /* a lista sai inteira, de uma vez */
            char buf[32]; snprintf(buf, sizeof buf, "PID %d |", pid);
            CHECK(strstr(saida, buf) != NULL);
        }
    }

    /* pelo caminho real de encerramento, também sem esperar */
    reset();
    paginas_metricas = FALSE;
    for (int i = 0; i < 6; i++) kernel_cria_proc(PROG_CONTADOR);
    so_escalona(F);
    avanca(2 * T_QUANTUM);
    encerra_processos();
    CHECK(halt_chamado == 1);
    CHECK(pausas == 0);
    for (int pid = 1; pid <= 6; pid++) {
        char buf[32]; snprintf(buf, sizeof buf, "PID %d |", pid);
        CHECK(strstr(saida, buf) != NULL);
    }

    /* o padrão (ligada) volta a pausar: a flag não "vaza" entre execuções */
    reset();
    CHECK(paginas_metricas == TRUE);
    preenche_hist(1, 1, 0, 0, 1, 1, 0, 0, 1, 0);
    print_metricas();
    CHECK(pausas == 2);
}


/* =====================================================================
 * T3: processos paginados, programas carregados do disco
 * ===================================================================== */

/* quantos quadros o programa pede: 1 (tabela) + código + (código + 1) de dados */
/* na criação: 1 (tabela) + 1 (só a página 0 do código) + paginas_codigo de dados (globais) + PAGINAS_PILHA de pilha */
static int quadros_do_programa(int paginas_codigo) { return 1 + 1 + paginas_codigo + PAGINAS_PILHA; }

static int *pt_do_processo(int idx) { return mem_sim[tabela_processos[idx].pt]; }

static void t_cria_proc_paginado(void) {
    printf("[T3: kernel_cria_proc monta o espaço de endereçamento]\n");
    reset();
    int pid = kernel_cria_proc(PROG_INIT);                    /* 600 bytes = 2 páginas de código */
    CHECK(pid == 1);
    struct Processo *p = &tabela_processos[0];
    CHECK(p->estado == PRONTO && p->programa == PROG_INIT);
    CHECK(quadros_alocados == quadros_do_programa(2));
    CHECK(p->pt >= PRIMEIRO_LIVRE_TESTE && p->pt < MAX_QUADROS);
    CHECK(p->quadro[REG_PT] == p->pt * TAM_QUADRO_MEM);       /* s4 = endereço físico da tabela */
    CHECK(p->quadro[REG_IP] == IP_INICIAL);                   /* pula a palavra de cabeçalho */
    CHECK(p->quadro[REG_SR] == SR_PAGINACAO);
    CHECK(p->quadro[REG_SP] == SP_INICIAL);
    CHECK((SP_INICIAL & 0xFFFF) == 0 && SP_INICIAL == 128 * TAM_QUADRO_MEM);   /* 65536: o fim do espaço (0 em 16 bits); o 1º push grava em 0xFFFE */
    CHECK(((SP_INICIAL - 2) & 0xFFFF) == 0xFFFE);                              /* e esse endereço está na última página */
    CHECK((((SP_INICIAL - 2) & 0xFFFF) >> 9) == PAGINA_TOPO);

    int *pt = pt_do_processo(0);
    CHECK(pt_tipo(pt[0]) == PAG_LEITURA);
    CHECK(pt_tipo(pt[1]) == PAG_AUSENTE);                     /* parte II: a página 1 só vem se for usada */
    CHECK(pt_tipo(pt[2]) == PAG_AUSENTE);                     /* além do código: ausente */
    CHECK(p->paginas_codigo == 2 && p->faltas_pagina == 0);
    for (int i = 0; i < 2; i++) CHECK(pt_tipo(pt[PT_DADOS_BASE + i]) == PAG_ESCRITA_MOD);   /* globais: páginas 0 e 1 (C = 2) */
    CHECK(pt_tipo(pt[PT_DADOS_BASE + 2]) == PAG_AUSENTE);                                  /* a seguir, nada até a pilha */
    for (int i = 0; i < PAGINAS_PILHA; i++) CHECK(pt_tipo(pt[PT_DADOS_BASE + PAGINA_TOPO - i]) == PAG_ESCRITA_MOD);
    CHECK(pt_tipo(pt[PT_DADOS_BASE + PAGINA_TOPO - PAGINAS_PILHA]) == PAG_AUSENTE);        /* abaixo da pilha: ausente (guarda) */
    int n_mapeadas = 0;
    for (int i = 0; i < PT_ENTRADAS; i++) if (pt_tipo(pt[i]) != PAG_AUSENTE) n_mapeadas++;
    CHECK(n_mapeadas == 1 + 2 + PAGINAS_PILHA + 1);           /* 1 de código + 2 de globais + a pilha + o alias só leitura */
    CHECK(pt_tipo(pt[PT_DADOS_BASE + PAGINA_SO_LEITURA]) == PAG_LEITURA);
    CHECK(pt_quadro(pt[PT_DADOS_BASE + PAGINA_SO_LEITURA]) == pt_quadro(pt[0]));   /* é o mesmo quadro do código */

    /* o código veio do disco: setor 0 e setor 1 da trilha do programa */
    CHECK(disco_leituras == 1);                               /* só a página 0 */
    CHECK(mem_ptr(pt_quadro(pt[0]))[0] == 600);               /* cabeçalho: tamanho do módulo */
    CHECK(mem_ptr(pt_quadro(pt[0]))[1] == PROG_INIT * 100 + 0 + 1);
    /* os dados começam zerados (o simulador não zera a memória: o kernel tem que zerar) */
    int paginas_de_dados[2 + 8];
    int n_dados = 0;
    for (int i = 0; i < 2; i++) paginas_de_dados[n_dados++] = PT_DADOS_BASE + i;
    for (int i = 0; i < PAGINAS_PILHA; i++) paginas_de_dados[n_dados++] = PT_DADOS_BASE + PAGINA_TOPO - i;
    for (int k = 0; k < n_dados; k++) {
        int *d = mem_ptr(pt_quadro(pt[paginas_de_dados[k]]));
        int sujo = 0;
        for (int j = 0; j < TAM_QUADRO_MEM / 2; j++) if (d[j] != 0) sujo++;
        CHECK(sujo == 0);
    }
    /* a tabela de páginas não é nenhum dos quadros que ela mapeia, e nenhum quadro se repete */
    int vistos[MAX_QUADROS]; memset(vistos, 0, sizeof vistos);
    vistos[p->pt] = 1;
    int repetido = 0;
    for (int i = 0; i < PT_ENTRADAS; i++) if (pt_tipo(pt[i]) != PAG_AUSENTE) {
        if (vistos[pt_quadro(pt[i])]) repetido++;
        vistos[pt_quadro(pt[i])] = 1;
    }
    CHECK(repetido == 1);                                     /* só o alias repete um quadro (o do código) */
    for (int q = 0; q < MAX_QUADROS; q++) CHECK(quadro_ocupado[q] == (q < PRIMEIRO_LIVRE_TESTE || vistos[q]));
    CHECK(num_processos_criados == 1);
}

static void t_programas_diferentes(void) {
    printf("[T3: tamanhos diferentes de programa]\n");
    reset();
    CHECK(kernel_cria_proc(PROG_CONTADOR) == 1);              /* 1 página de código */
    CHECK(quadros_alocados == quadros_do_programa(1));
    CHECK(pt_tipo(pt_do_processo(0)[0]) == PAG_LEITURA && pt_tipo(pt_do_processo(0)[1]) == PAG_AUSENTE);
    CHECK(tabela_processos[0].quadro[REG_SP] == SP_INICIAL);
    disco_tamanho[PROG_SEGFAULT] = 512;                       /* exatamente 1 página: não pode virar 2 */
    CHECK(kernel_cria_proc(PROG_SEGFAULT) == 2);
    CHECK(quadros_alocados == 2 * quadros_do_programa(1));
    disco_tamanho[PROG_ESCRITA_CODIGO] = 513;                 /* 1 byte a mais: 2 páginas */
    CHECK(kernel_cria_proc(PROG_ESCRITA_CODIGO) == 3);
    CHECK(quadros_alocados == 2 * quadros_do_programa(1) + quadros_do_programa(2));
    disco_tamanho[PROG_INIT] = 18 * TAM_QUADRO_MEM;           /* o maior que cabe numa trilha */
    CHECK(kernel_cria_proc(PROG_INIT) == 4);
}

static void t_mesmo_binario_dados_isolados(void) {
    printf("[T3: o mesmo programa em dois processos tem dados isolados]\n");
    reset();
    int a = kernel_cria_proc(PROG_CONTADOR);
    int b = kernel_cria_proc(PROG_CONTADOR);
    CHECK(a == 1 && b == 2);
    int *pa = pt_do_processo(0), *pb = pt_do_processo(1);
    CHECK(tabela_processos[0].pt != tabela_processos[1].pt);
    for (int i = 0; i < PT_ENTRADAS; i++) {                   /* nenhum quadro compartilhado entre os dois */
        if (pt_tipo(pa[i]) == PAG_AUSENTE) continue;
        for (int j = 0; j < PT_ENTRADAS; j++) {
            if (pt_tipo(pb[j]) == PAG_AUSENTE) continue;
            CHECK(pt_quadro(pa[i]) != pt_quadro(pb[j]));
        }
    }
    /* mesmo conteúdo de código (a cópia veio da mesma trilha do disco) */
    CHECK(mem_ptr(pt_quadro(pa[0]))[0] == mem_ptr(pt_quadro(pb[0]))[0]);
    CHECK(mem_ptr(pt_quadro(pa[0]))[1] == mem_ptr(pt_quadro(pb[0]))[1]);
    /* escrever nos dados de um não aparece no outro */
    mem_ptr(pt_quadro(pa[PT_DADOS_BASE + 0]))[3] = 777;
    CHECK(mem_ptr(pt_quadro(pb[PT_DADOS_BASE + 0]))[3] == 0);
    /* cada processo tem a própria tabela no próprio s4 */
    CHECK(tabela_processos[0].quadro[REG_PT] != tabela_processos[1].quadro[REG_PT]);
}

static void t_cria_proc_erros(void) {
    printf("[T3: erros na criação não vazam quadros nem pids]\n");
    int invalidos[4] = { -1, NUM_PROGRAMAS, NUM_PROGRAMAS + 5, 32767 };
    for (int k = 0; k < 4; k++) {
        reset();
        CHECK(kernel_cria_proc(invalidos[k]) == -1);
        CHECK(quadros_alocados == 0 && next_pid == 1 && num_processos_criados == 0 && disco_leituras == 0);
    }
    /* sem memória no meio da carga: tudo que já tinha sido alocado volta */
    for (int limite = 0; limite < quadros_do_programa(2); limite++) {
        reset();
        limite_quadros = limite;
        CHECK(kernel_cria_proc(PROG_INIT) == -1);
        CHECK(quadros_alocados == 0);
        CHECK(next_pid == 1 && num_processos_criados == 0);
        CHECK(tabela_processos[0].estado == LIVRE);
    }
    reset();
    limite_quadros = quadros_do_programa(2);                  /* o mínimo que basta */
    CHECK(kernel_cria_proc(PROG_INIT) == 1);
    CHECK(kernel_cria_proc(PROG_CONTADOR) == -1);             /* e agora não sobra nada: só há código a retirar */
    CHECK(next_pid == 2 && num_falhas_memoria >= 1);
    CHECK(quadros_alocados == quadros_do_programa(2) - 1);    /* a única página de código do 1º processo foi cedida na tentativa */
    CHECK(tabela_processos[0].estado == PRONTO && tabela_processos[1].estado == LIVRE);
    /* erro de leitura do disco, na 1ª e na 2ª página */
    for (int falha = 1; falha <= 1; falha++) {      /* na criação só há uma leitura */
        reset();
        disco_falha_na_leitura = falha;
        CHECK(kernel_cria_proc(PROG_INIT) == -1);
        CHECK(quadros_alocados == 0 && next_pid == 1);
    }
    /* cabeçalho inválido: tamanho zero, só o cabeçalho, ou maior que uma trilha */
    int ruins[4] = { 0, IP_INICIAL, 18 * TAM_QUADRO_MEM + 1, -5 };
    for (int k = 0; k < 4; k++) {
        reset();
        disco_tamanho[PROG_INIT] = ruins[k];
        CHECK(kernel_cria_proc(PROG_INIT) == -1);
        CHECK(quadros_alocados == 0 && next_pid == 1);
    }
    /* tabela de processos cheia: não gasta quadro nenhum */
    reset();
    for (int i = 0; i < NUM_PROCESSOS; i++) CHECK(kernel_cria_proc(PROG_CONTADOR) == i + 1);
    int antes = quadros_alocados, lidos = disco_leituras;
    CHECK(kernel_cria_proc(PROG_CONTADOR) == -1);
    CHECK(quadros_alocados == antes && disco_leituras == lidos);
}

static void t_morte_devolve_quadros(void) {
    printf("[T3: a morte do processo devolve todos os quadros]\n");
    /* a. um processo mata outro */
    reset();
    kernel_cria_proc(PROG_INIT); kernel_cria_proc(PROG_CONTADOR); kernel_cria_proc(PROG_ESCRITA_CODIGO);
    int total_3 = quadros_do_programa(2) + quadros_do_programa(1) + quadros_do_programa(2);
    CHECK(quadros_alocados == total_3);
    processo_execucao = -1;
    poe_F();
    so_escalona(F);                                           /* o init (entrada 0) executa */
    CHECK(kernel_mata_proc(2, F) == 2);                       /* mata o contador (pid 2) */
    CHECK(quadros_alocados == total_3 - quadros_do_programa(1));
    CHECK(tabela_processos[1].estado == LIVRE && tabela_processos[1].pt == -1);
    CHECK(kernel_mata_proc(3, F) == 3);
    CHECK(quadros_alocados == quadros_do_programa(2));
    /* b. o processo se mata com mata_proc(0) (ele não conhece o próprio pid) */
    reset();
    kernel_cria_proc(PROG_INIT); kernel_cria_proc(PROG_CONTADOR); kernel_cria_proc(PROG_CONTADOR);
    poe_F();
    so_escalona(F);                                           /* init */
    avanca(T_QUANTUM);                                        /* preempção: o 2º processo executa */
    CHECK(processo_execucao == 1);
    int antes = quadros_alocados;
    kernel_mata_proc(0, F);
    CHECK(tabela_processos[1].estado == LIVRE);
    CHECK(quadros_alocados == antes - quadros_do_programa(1));
    CHECK(processo_execucao != 1 && processo_execucao >= 0);  /* outro foi escolhido */
    /* c. o quadro que sobrou pode ser reaproveitado por um processo novo */
    CHECK(kernel_cria_proc(PROG_CONTADOR) == 4);
    CHECK(quadros_alocados == antes);
    /* d. o sistema inteiro encerra: sobra zero */
    encerra_processos();
    CHECK(quadros_alocados == 0);
    CHECK(halt_chamado == 1);
    for (int q = PRIMEIRO_LIVRE_TESTE; q < MAX_QUADROS; q++) CHECK(quadro_ocupado[q] == 0);
    /* e. criar e matar muitas vezes não vaza */
    reset();
    for (int rodada = 0; rodada < 200; rodada++) {
        int pid = kernel_cria_proc(PROG_INIT);
        CHECK(pid == rodada + 1);
        processo_execucao = 0;
        tabela_processos[0].estado = EXECUCAO;
        fila_processos[0] = -1;
        kernel_mata_proc(pid, F);
    }
    CHECK(quadros_alocados == 0);
}

static void t_excecao_mata_o_processo(void) {
    printf("[T3: interrupções de erro (falta de página etc.)]\n");
    for (int tipo = 1; tipo <= 5; tipo++) {
        reset();
        kernel_cria_proc(PROG_INIT);
        kernel_cria_proc(PROG_CONTADOR);                      /* o culpado */
        kernel_cria_proc(PROG_SEGFAULT);
        poe_F();
        so_escalona(F);
        avanca(T_QUANTUM);                                    /* o 2º processo executa */
        CHECK(processo_execucao == 1);
        F[REG_IP] = 4660;                                     /* ip salvo na exceção */
        int antes = quadros_alocados;
        trata_excecao(tipo, F);
        CHECK(contagem_interrupcoes[tipo] == 1);
        CHECK(tabela_processos[1].estado == LIVRE);           /* o culpado morreu */
        CHECK(quadros_alocados == antes - quadros_do_programa(1));
        CHECK(halt_chamado == 0);                             /* o sistema continua */
        CHECK(processo_execucao != 1 && processo_execucao >= 0);
        char esperado[64];
        snprintf(esperado, sizeof esperado, "EXCECAO %d no processo 2 ip=4660", tipo);
        CHECK(strstr(saida, esperado) != NULL);
        for (int i = 0; i < TAM_QUADRO; i++)                  /* F agora é o quadro do próximo processo */
            CHECK(F[i] == tabela_processos[processo_execucao].quadro[i]);
        CHECK(fila_ok());
    }
    /* quem esperava o culpado acorda com 0 (como numa morte normal) */
    reset();
    kernel_cria_proc(PROG_INIT);
    kernel_cria_proc(PROG_CONTADOR);                          /* pid 2 */
    kernel_cria_proc(PROG_SEGFAULT);                          /* pid 3: espera o pid 2 */
    poe_F();
    so_escalona(F);                                           /* init executa */
    tabela_processos[2].motivo_bloqueio = ESPERA;
    tabela_processos[2].pid_esperado = 2;
    muda_estado(2, BLOQUEADO);
    avanca(T_QUANTUM);                                        /* o processo 2 executa */
    CHECK(processo_execucao == 1);
    trata_excecao(5, F);
    /* acordou (pode já ter sido escolhido para executar, conforme o escalonador) */
    CHECK(tabela_processos[2].estado != BLOQUEADO && tabela_processos[2].motivo_bloqueio == NENHUM);
    CHECK(tabela_processos[2].quadro[0] == 0);
    /* o init com erro derruba o sistema (como mata_proc no init) */
    reset();
    kernel_cria_proc(PROG_INIT); kernel_cria_proc(PROG_CONTADOR);
    poe_F();
    so_escalona(F);
    CHECK(processo_execucao == 0);
    trata_excecao(5, F);
    CHECK(halt_chamado == 1 && quadros_alocados == 0);
    CHECK(strstr(saida, "EXCECAO 5 no processo 1") != NULL);
    CHECK(strstr(saida, "Fim do S.O.") != NULL);
    /* exceção sem nenhum processo de usuário: erro do próprio kernel */
    reset();
    processo_execucao = -1;
    trata_excecao(2, F);
    CHECK(halt_chamado == 1 && strstr(saida, "EXCECAO no kernel") != NULL);
}

static void t_reinicio_com_memoria_suja(void) {
    printf("[T3: reinício com tabelas e quadros do boot anterior]\n");
    reset();
    kernel_cria_proc(PROG_INIT); kernel_cria_proc(PROG_CONTADOR);
    /* simula o R: a memória e a tabela de processos ficam como estão, o resto é reiniciado */
    tabela_processos[1].pt = 3;                               /* aponta para quadro do kernel */
    tabela_processos[0].pt = 99;                              /* quadro "de usuário" de uma execução anterior */
    CHECK(inicializa_processos(F) == 0);
    CHECK(quadros_alocados == quadros_do_programa(2));        /* só o init novo */
    CHECK(tabela_processos[0].pid == PID_INIT && tabela_processos[0].programa == PROG_INIT);
    CHECK(pt_tipo(pt_do_processo(0)[0]) == PAG_LEITURA);
    CHECK(tabela_processos[1].estado == LIVRE && tabela_processos[1].pt == -1);
    CHECK(quadro_ocupado[3] == 1);                            /* o kernel continua protegido */
    CHECK(num_processos_criados == 1 && contagem_interrupcoes[BOOT] == 1);
    CHECK(limite_quadros == mem_total_usuario());             /* o padrão "sem limite" vira exatamente o que existe */
    CHECK(F[REG_SR] == SR_PAGINACAO && F[REG_IP] == IP_INICIAL && F[REG_PT] == tabela_processos[0].pt * TAM_QUADRO_MEM);
    /* se o init não puder ser criado, o boot falha sem deixar quadros presos */
    reset();
    limite_quadros = 2;
    mem_inicializa(PRIMEIRO_LIVRE_TESTE);
    limite_quadros = 2;
    disco_tamanho[PROG_INIT] = 0;
    CHECK(inicializa_processos(F) == -1);
    CHECK(quadros_alocados == 0);
}

static void t_fim_da_imagem_protege_o_kernel(void) {
    printf("[T3: o gerenciador nunca entrega quadros do kernel]\n");
    reset();
    for (int i = 0; i < NUM_PROCESSOS; i++) kernel_cria_proc(PROG_CONTADOR);
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        int *pt = pt_do_processo(i);
        CHECK(tabela_processos[i].pt >= PRIMEIRO_LIVRE_TESTE);
        for (int j = 0; j < PT_ENTRADAS; j++)
            if (pt_tipo(pt[j]) != PAG_AUSENTE) CHECK(pt_quadro(pt[j]) >= PRIMEIRO_LIVRE_TESTE);
    }
}


/* =====================================================================
 * T3 parte II: carga do código por demanda
 * ===================================================================== */

static int paginas_de_codigo_presentes(int idx) {
    int *pt = pt_do_processo(idx);
    int n = 0;
    for (int i = 0; i < PT_DADOS_BASE; i++) if (pt_tipo(pt[i]) != PAG_AUSENTE) n++;
    return n;
}

/* põe o processo de índice @idx para executar (o 1º é o init, o 2º é escolhido pela preempção) */
static void executa_o_processo(int idx) {
    poe_F();
    so_escalona(F);
    if (idx == 1) avanca(T_QUANTUM);
    CHECK(processo_execucao == idx);
}

static void t_falta_de_codigo_legitima(void) {
    printf("[T3 parte II: falta de código legítima carrega a página e retoma]\n");
    reset();
    disco_tamanho[PROG_INIT] = 5 * TAM_QUADRO_MEM;            /* 5 páginas de código */
    kernel_cria_proc(PROG_ESCRITA_CODIGO);                    /* pid 1 (o init do sistema): 2 páginas */
    kernel_cria_proc(PROG_INIT);                              /* pid 2, entrada 1: é quem vai faltar */
    executa_o_processo(1);
    CHECK(paginas_de_codigo_presentes(1) == 1);

    int antes = quadros_alocados, lidas = disco_leituras;
    F[REG_IP] = 3 * TAM_QUADRO_MEM + 7;                       /* tenta executar na página 3 */
    int sp_antes = F[REG_SP], pt_antes = F[REG_PT];
    trata_excecao(AUSENCIA_QUADRO, F);

    CHECK(processo_execucao == 1 && tabela_processos[1].estado == EXECUCAO);   /* continua o mesmo */
    CHECK(paginas_de_codigo_presentes(1) == 2);
    int *pt = pt_do_processo(1);
    CHECK(pt_tipo(pt[3]) == PAG_LEITURA && pt_tipo(pt[1]) == PAG_AUSENTE && pt_tipo(pt[2]) == PAG_AUSENTE);
    CHECK(mem_ptr(pt_quadro(pt[3]))[1] == PROG_INIT * 100 + 3 + 1);           /* veio do setor 3 do programa */
    CHECK(quadros_alocados == antes + 1 && disco_leituras == lidas + 1);
    CHECK(F[REG_IP] == 3 * TAM_QUADRO_MEM + 7);               /* mesmo ip: a instrução é refeita */
    CHECK(F[REG_SP] == sp_antes && F[REG_PT] == pt_antes);
    CHECK(tabela_processos[1].faltas_pagina == 1 && num_faltas_pagina == 1);
    CHECK(contagem_interrupcoes[AUSENCIA_QUADRO] == 1);
    CHECK(strstr(saida, "EXCECAO") == NULL && halt_chamado == 0);             /* sem diagnóstico */
    CHECK(fila_ok());
    /* o outro processo não foi tocado */
    CHECK(paginas_de_codigo_presentes(0) == 1 && tabela_processos[0].faltas_pagina == 0);

    /* qualquer ordem de páginas serve; cada uma vem do seu setor */
    int ordem[3] = { 1, 4, 2 };
    for (int k = 0; k < 3; k++) {
        F[REG_IP] = ordem[k] * TAM_QUADRO_MEM + 100;
        trata_excecao(AUSENCIA_QUADRO, F);
        CHECK(mem_ptr(pt_quadro(pt[ordem[k]]))[1] == PROG_INIT * 100 + ordem[k] + 1);
    }
    CHECK(paginas_de_codigo_presentes(1) == 5 && tabela_processos[1].faltas_pagina == 4);
    CHECK(quadros_alocados == antes + 4);
    /* o quadro de cada página é diferente */
    for (int i = 0; i < 5; i++) for (int j = i + 1; j < 5; j++) CHECK(pt_quadro(pt[i]) != pt_quadro(pt[j]));

    /* ao morrer (mata_proc(0)), devolve tudo, e o histórico guarda as faltas */
    kernel_mata_proc(0, F);
    CHECK(tabela_processos[1].estado == LIVRE);
    CHECK(historico_metricas[1].faltas_pagina == 4);
    CHECK(quadros_alocados == quadros_do_programa(2));        /* só o outro processo ficou */
}

static void t_falta_de_codigo_isolada(void) {
    printf("[T3 parte II: dois processos do mesmo programa faltam cada um por si]\n");
    reset();
    disco_tamanho[PROG_INIT] = 3 * TAM_QUADRO_MEM;
    kernel_cria_proc(PROG_INIT);
    kernel_cria_proc(PROG_INIT);
    executa_o_processo(0);
    F[REG_IP] = 1 * TAM_QUADRO_MEM;
    trata_excecao(AUSENCIA_QUADRO, F);                        /* o 1º processo carrega a página 1 */
    CHECK(paginas_de_codigo_presentes(0) == 2 && paginas_de_codigo_presentes(1) == 1);
    CHECK(tabela_processos[0].faltas_pagina == 1 && tabela_processos[1].faltas_pagina == 0);
    CHECK(pt_tipo(pt_do_processo(1)[1]) == PAG_AUSENTE);      /* o 2º continua sem a página 1 */
    avanca(T_QUANTUM);
    CHECK(processo_execucao == 1);
    F[REG_IP] = 1 * TAM_QUADRO_MEM;
    trata_excecao(AUSENCIA_QUADRO, F);
    CHECK(paginas_de_codigo_presentes(1) == 2);
    CHECK(pt_quadro(pt_do_processo(0)[1]) != pt_quadro(pt_do_processo(1)[1]));   /* cópias separadas */
    CHECK(num_faltas_pagina == 2);
}

static void t_falta_de_codigo_ilegal(void) {
    printf("[T3 parte II: acessos ilegais continuam matando o processo]\n");
    /* ip numa página além do programa, ip numa página já mapeada (falta de DADO), ip "negativo" */
    int ips[5] = { 2 * TAM_QUADRO_MEM + 5,      /* o programa (700 bytes) só tem as páginas 0 e 1 */
                   100,                         /* página 0: a instrução foi buscada, o que faltou foi dado */
                   -TAM_QUADRO_MEM,             /* página 127 vista como inteiro de 16 bits negativo */
                   32767,                       /* página 63 */
                   127 * TAM_QUADRO_MEM };
    for (int k = 0; k < 5; k++) {
        reset();
        kernel_cria_proc(PROG_INIT);
        kernel_cria_proc(PROG_ESCRITA_CODIGO);                /* 700 bytes = 2 páginas; é o culpado */
        executa_o_processo(1);
        int lidas = disco_leituras;
        int outros = quadros_do_programa(2);                  /* o init */
        F[REG_IP] = ips[k];
        trata_excecao(AUSENCIA_QUADRO, F);
        CHECK(tabela_processos[1].estado == LIVRE);
        CHECK(disco_leituras == lidas);                       /* nada foi lido do disco */
        CHECK(quadros_alocados == outros);                    /* e nada ficou alocado */
        CHECK(strstr(saida, "EXCECAO 5 no processo 2") != NULL);
        CHECK(num_faltas_pagina == 0 && halt_chamado == 0);
        CHECK(contagem_interrupcoes[AUSENCIA_QUADRO] == 1);
        CHECK(historico_metricas[1].faltas_pagina == 0);
    }

    /* a falta seria legítima, mas não há quadro livre: o processo morre, sem vazar nada */
    reset();
    kernel_cria_proc(PROG_INIT);
    kernel_cria_proc(PROG_ESCRITA_CODIGO);
    executa_o_processo(1);
    for (int q = 0; q < MAX_QUADROS; q++) if (dono_codigo[q] >= 0) desmapeia_codigo(q);   /* nada de código a retirar */
    limite_quadros = quadros_alocados;                        /* e nenhum quadro livre além do que já está em uso */
    int lidas = disco_leituras;
    F[REG_IP] = 1 * TAM_QUADRO_MEM;
    trata_excecao(AUSENCIA_QUADRO, F);
    CHECK(tabela_processos[1].estado == LIVRE && disco_leituras == lidas);
    CHECK(quadros_alocados == quadros_do_programa(2) - 1);    /* o init ficou sem a página 0, que já tinha sido retirada */
    CHECK(strstr(saida, "EXCECAO 5 no processo 2") != NULL);
    CHECK(num_falhas_memoria == 1);

    /* erro de leitura do disco no meio da falta: o quadro recém-alocado volta */
    reset();
    kernel_cria_proc(PROG_INIT);
    kernel_cria_proc(PROG_ESCRITA_CODIGO);
    executa_o_processo(1);
    disco_falha_na_leitura = disco_leituras + 1;
    F[REG_IP] = 1 * TAM_QUADRO_MEM;
    trata_excecao(AUSENCIA_QUADRO, F);
    CHECK(tabela_processos[1].estado == LIVRE);
    CHECK(quadros_alocados == quadros_do_programa(2));
    CHECK(num_faltas_pagina == 0);
}

static void t_falta_no_init(void) {
    printf("[T3 parte II: falta ilegal no init encerra o sistema, com o relatório]\n");
    reset();
    kernel_cria_proc(PROG_INIT);
    executa_o_processo(0);
    F[REG_IP] = 9 * TAM_QUADRO_MEM;
    trata_excecao(AUSENCIA_QUADRO, F);
    CHECK(halt_chamado == 1 && quadros_alocados == 0);
    char livres[64];
    snprintf(livres, sizeof livres, "Memoria -> Quadros livres:%d de %d", MAX_QUADROS - PRIMEIRO_LIVRE_TESTE, MAX_QUADROS - PRIMEIRO_LIVRE_TESTE);
    CHECK(strstr(saida, livres) != NULL);   /* nada vazou */
    CHECK(strstr(saida, "Excecoes -> Seg:0 Priv:0 Div0:0 Ileg:0 Pag:1") != NULL);
}


/* =====================================================================
 * T3 parte II: instrução de duas palavras na fronteira entre páginas
 * ===================================================================== */

#define OPCODE_ST_ABS 0x0428        /* st r0, (endereço): a palavra que estava em 4094 no grande.bin */

static void t_palavra_pede_extensao(void) {
    printf("[T3 parte II: quais palavras podem ser o início de uma instrução de 2 palavras]\n");
    /* formato registrador (00): só os modos 4 (imediato), 5 (absoluto) e 6 (deslocamento) */
    for (int mod = 0; mod < 8; mod++) {
        for (int codop = 0; codop < 16; codop++) {
            int w = (0 << 14) | (codop << 10) | (0 << 6) | (mod << 3) | 3;
            CHECK(palavra_pede_extensao(w) == (mod >= 4 && mod <= 6));
        }
    }
    CHECK(palavra_pede_extensao(OPCODE_ST_ABS) == 1);          /* a palavra real do grande.bin */
    CHECK(palavra_pede_extensao(0x1638) == 0);                 /* o operando que a CPU leu errado: mod 7, não é opcode */
    CHECK(palavra_pede_extensao(0x0016) == 0 && palavra_pede_extensao(0x0801) == 0);
    /* formato especial (01): conservador; condicional (10) e rápido (11): nunca */
    for (int baixo = 0; baixo < 0x4000; baixo += 0x155) {
        CHECK(palavra_pede_extensao(0x4000 | baixo) == 1);
        CHECK(palavra_pede_extensao(0x8000 | baixo) == 0);
        CHECK(palavra_pede_extensao(0xC000 | baixo) == 0);
    }
    /* o mcc tem int de 16 bits com sinal: as mesmas palavras vistas como negativas dão o mesmo resultado */
    CHECK(palavra_pede_extensao((short)0x8428) == 0);
    CHECK(palavra_pede_extensao((short)0xC428) == 0);
    CHECK(palavra_pede_extensao((short)0x4428) == 1);
}

static void t_precarga_na_criacao(void) {
    printf("[T3 parte II: página 0 termina num opcode de 2 palavras]\n");
    reset();
    disco_tamanho[PROG_INIT] = 5 * TAM_QUADRO_MEM;
    disco_ultima[PROG_INIT][0] = OPCODE_ST_ABS;                /* última palavra do setor 0 */
    CHECK(kernel_cria_proc(PROG_INIT) == 1);
    int *pt = pt_do_processo(0);
    CHECK(pt_tipo(pt[0]) == PAG_LEITURA && pt_tipo(pt[1]) == PAG_LEITURA);   /* a 1 veio junto */
    CHECK(pt_tipo(pt[2]) == PAG_AUSENTE);                      /* e parou: a última palavra da 1 é 0 */
    CHECK(num_precargas == 1 && num_faltas_pagina == 0 && tabela_processos[0].faltas_pagina == 0);
    CHECK(disco_leituras == 2 && quadros_alocados == quadros_do_programa(5) + 1);

    /* em cascata: cada página que termina em opcode puxa a seguinte */
    reset();
    disco_tamanho[PROG_INIT] = 5 * TAM_QUADRO_MEM;
    disco_ultima[PROG_INIT][0] = OPCODE_ST_ABS;
    disco_ultima[PROG_INIT][1] = OPCODE_ST_ABS;
    disco_ultima[PROG_INIT][2] = OPCODE_ST_ABS;
    CHECK(kernel_cria_proc(PROG_INIT) == 1);
    pt = pt_do_processo(0);
    for (int i = 0; i < 4; i++) CHECK(pt_tipo(pt[i]) == PAG_LEITURA);
    CHECK(pt_tipo(pt[4]) == PAG_AUSENTE && num_precargas == 3);

    /* não passa do fim do programa */
    reset();
    disco_tamanho[PROG_INIT] = 2 * TAM_QUADRO_MEM;
    disco_ultima[PROG_INIT][0] = OPCODE_ST_ABS;
    disco_ultima[PROG_INIT][1] = OPCODE_ST_ABS;                /* a última página do programa também "pede" */
    CHECK(kernel_cria_proc(PROG_INIT) == 1);
    pt = pt_do_processo(0);
    CHECK(pt_tipo(pt[1]) == PAG_LEITURA && pt_tipo(pt[2]) == PAG_AUSENTE && num_precargas == 1);

    /* falta de quadro ou erro de disco na precarga: a criação falha sem vazar nada */
    reset();
    disco_tamanho[PROG_INIT] = 3 * TAM_QUADRO_MEM;
    disco_ultima[PROG_INIT][0] = OPCODE_ST_ABS;
    limite_quadros = 2;                                        /* só cabem a tabela e a página 0 */
    CHECK(kernel_cria_proc(PROG_INIT) == -1);
    CHECK(quadros_alocados == 0 && next_pid == 1);
    reset();
    disco_tamanho[PROG_INIT] = 3 * TAM_QUADRO_MEM;
    disco_ultima[PROG_INIT][0] = OPCODE_ST_ABS;
    disco_falha_na_leitura = 2;                                /* falha justamente na precarga */
    CHECK(kernel_cria_proc(PROG_INIT) == -1);
    CHECK(quadros_alocados == 0 && next_pid == 1);
}

static void t_precarga_na_falta(void) {
    printf("[T3 parte II: a página carregada por falta também puxa a seguinte]\n");
    reset();
    disco_tamanho[PROG_INIT] = 6 * TAM_QUADRO_MEM;
    disco_ultima[PROG_INIT][3] = OPCODE_ST_ABS;                /* a página 3 termina num opcode */
    kernel_cria_proc(PROG_ESCRITA_CODIGO);
    kernel_cria_proc(PROG_INIT);
    executa_o_processo(1);
    int *pt = pt_do_processo(1);
    int antes = quadros_alocados;
    F[REG_IP] = 3 * TAM_QUADRO_MEM + 10;                       /* o processo salta para a página 3 */
    trata_excecao(AUSENCIA_QUADRO, F);
    CHECK(pt_tipo(pt[3]) == PAG_LEITURA && pt_tipo(pt[4]) == PAG_LEITURA);   /* e a 4 veio junto */
    CHECK(pt_tipo(pt[5]) == PAG_AUSENTE);
    CHECK(quadros_alocados == antes + 2);
    CHECK(tabela_processos[1].faltas_pagina == 1 && num_faltas_pagina == 1 && num_precargas == 1);
    CHECK(tabela_processos[1].estado == EXECUCAO && F[REG_IP] == 3 * TAM_QUADRO_MEM + 10);

    /* se a página seguinte já está carregada, não carrega de novo */
    disco_ultima[PROG_INIT][2] = OPCODE_ST_ABS;
    int leituras = disco_leituras;
    antes = quadros_alocados;
    F[REG_IP] = 2 * TAM_QUADRO_MEM;                            /* a 2 termina em opcode; a 3 já está lá */
    trata_excecao(AUSENCIA_QUADRO, F);
    CHECK(disco_leituras == leituras + 1 && quadros_alocados == antes + 1 && num_precargas == 1);

    /* sem quadro para a precarga: o processo morre, sem deixar nada preso */
    reset();
    disco_tamanho[PROG_INIT] = 6 * TAM_QUADRO_MEM;
    disco_ultima[PROG_INIT][3] = OPCODE_ST_ABS;
    kernel_cria_proc(PROG_ESCRITA_CODIGO);
    kernel_cria_proc(PROG_INIT);
    executa_o_processo(1);
    for (int q = 0; q < MAX_QUADROS; q++) if (dono_codigo[q] >= 0) desmapeia_codigo(q);   /* nenhuma outra página para retirar */
    limite_quadros = quadros_alocados + 1;                     /* cabe a página 3, não a 4 */
    F[REG_IP] = 3 * TAM_QUADRO_MEM;
    trata_excecao(AUSENCIA_QUADRO, F);                         /* a 3 entra; para trazer a 4, a única candidata é a própria 3 (âncora) */
    CHECK(tabela_processos[1].estado == LIVRE);
    CHECK(quadros_alocados == quadros_do_programa(2) - 1);
    CHECK(num_falhas_memoria == 1);
}


/* =====================================================================
 * T3 parte III: substituição de páginas (FIFO e LRU)
 * ===================================================================== */

static int quadro_da_pagina(int idx, int pagina) {
    int *pt = pt_do_processo(idx);
    return pt_tipo(pt[pagina]) == PAG_AUSENTE ? -1 : pt_quadro(pt[pagina]);
}


static int codigo_na_memoria(void) {
    int n = 0;
    for (int q = 0; q < MAX_QUADROS; q++) if (dono_codigo[q] >= 0) n++;
    return n;
}

/* faz o processo @idx "tocar" a página de código @pagina: se ausente, uma falta; senão liga o bit de acesso */
static void toca_pagina(int idx, int pagina) {
    int *pt = pt_do_processo(idx);
    if (pt_tipo(pt[pagina]) == PAG_AUSENTE) {
        F[REG_IP] = pagina * TAM_QUADRO_MEM + 4;
        trata_excecao(AUSENCIA_QUADRO, F);
    } else {
        pt[pagina] |= 0x2000;                                  /* o que a CPU faz ao buscar uma instrução */
    }
}

/* um único processo (o init do sistema), com um programa grande, executando */
static void prepara_programa_grande(int paginas, int limite_de_quadros_de_codigo) {
    reset();
    disco_tamanho[PROG_INIT] = paginas * TAM_QUADRO_MEM;
    kernel_cria_proc(PROG_INIT);
    executa_o_processo(0);
    /* o limite deixa só limite_de_quadros_de_codigo quadros de código além do que já está em uso */
    limite_quadros = quadros_alocados - codigo_na_memoria() + limite_de_quadros_de_codigo;
}

static void t_metadados_do_codigo(void) {
    printf("[T3 parte III: o gerenciador sabe quem é dono de cada página de código]\n");
    reset();
    disco_tamanho[PROG_INIT] = 3 * TAM_QUADRO_MEM;
    kernel_cria_proc(PROG_INIT);
    kernel_cria_proc(PROG_CONTADOR);
    int q0 = quadro_da_pagina(0, 0), q1 = quadro_da_pagina(1, 0);
    CHECK(dono_codigo[q0] == 0 && pagina_codigo[q0] == 0);
    CHECK(dono_codigo[q1] == 1 && pagina_codigo[q1] == 0);
    CHECK(chegada_codigo[q0] < chegada_codigo[q1]);
    CHECK(codigo_na_memoria() == 2);
    executa_o_processo(0);
    toca_pagina(0, 2);
    int q2 = quadro_da_pagina(0, 2);
    CHECK(dono_codigo[q2] == 0 && pagina_codigo[q2] == 2 && chegada_codigo[q2] > chegada_codigo[q1]);
    /* dados, tabelas e o quadro do kernel nunca aparecem como código */
    for (int q = 0; q < MAX_QUADROS; q++) if (q != q0 && q != q1 && q != q2) CHECK(dono_codigo[q] == -1);
    /* quando o processo morre, os metadados somem junto */
    kernel_mata_proc(2, F);
    CHECK(dono_codigo[q1] == -1 && dono_codigo[q0] == 0 && codigo_na_memoria() == 2);
    encerra_processos();
    CHECK(codigo_na_memoria() == 0);
}

static void t_fifo_retira_o_mais_antigo(void) {
    printf("[T3 parte III: FIFO retira a página que chegou há mais tempo]\n");
    politica_substituicao = SUBST_FIFO;
    prepara_programa_grande(8, 3);                             /* cabem 3 páginas de código */
    CHECK(codigo_na_memoria() == 1);                           /* a página 0, da criação */
    toca_pagina(0, 1);
    toca_pagina(0, 2);
    CHECK(codigo_na_memoria() == 3 && num_substituicoes == 0);
    toca_pagina(0, 3);                                         /* cheia: sai a 0, a mais antiga */
    CHECK(quadro_da_pagina(0, 0) == -1 && quadro_da_pagina(0, 1) >= 0);
    CHECK(num_substituicoes == 1 && codigo_na_memoria() == 3);
    /* o alias só leitura da página 0 sumiu junto */
    CHECK(pt_tipo(pt_do_processo(0)[PT_DADOS_BASE + PAGINA_SO_LEITURA]) == PAG_AUSENTE);
    toca_pagina(0, 4);                                         /* agora sai a 1 */
    CHECK(quadro_da_pagina(0, 1) == -1 && quadro_da_pagina(0, 2) >= 0);
    /* FIFO ignora o uso: tocar muito a 2 não a salva */
    for (int i = 0; i < 10; i++) toca_pagina(0, 2);
    toca_pagina(0, 5);
    CHECK(quadro_da_pagina(0, 2) == -1);                       /* a mais antiga que sobrou */
    CHECK(num_substituicoes == 3);
    /* voltar a uma página retirada é uma falta nova, e ela vem do disco de novo */
    int faltas = tabela_processos[0].faltas_pagina, lidas = disco_leituras;
    toca_pagina(0, 0);
    CHECK(quadro_da_pagina(0, 0) >= 0 && tabela_processos[0].faltas_pagina == faltas + 1 && disco_leituras == lidas + 1);
    CHECK(pt_tipo(pt_do_processo(0)[PT_DADOS_BASE + PAGINA_SO_LEITURA]) == PAG_LEITURA);   /* o alias voltou */
    CHECK(pt_quadro(pt_do_processo(0)[PT_DADOS_BASE + PAGINA_SO_LEITURA]) == quadro_da_pagina(0, 0));
    CHECK(mem_ptr(quadro_da_pagina(0, 0))[1] == PROG_INIT * 100 + 0 + 1);      /* e o conteúdo é o da página 0 */
    CHECK(codigo_na_memoria() == 3 && fila_ok());
}

static void t_lru_retira_a_menos_usada(void) {
    printf("[T3 parte III: LRU (envelhecimento) poupa a página usada recentemente]\n");
    politica_substituicao = SUBST_LRU;
    prepara_programa_grande(8, 3);
    toca_pagina(0, 1);
    toca_pagina(0, 2);                                         /* na memória: 0, 1, 2 */
    /* o relógio dispara: o kernel lê e zera os bits de acesso. Só a página 0 foi usada neste tique. */
    toca_pagina(0, 0);
    avanca(1);
    int *pt = pt_do_processo(0);
    CHECK((pt[0] & 0x2000) == 0);                              /* o bit foi zerado */
    CHECK(idade_codigo[quadro_da_pagina(0, 0)] > idade_codigo[quadro_da_pagina(0, 1)]);
    /* outro tique em que só a 0 é usada: as outras envelhecem mais */
    toca_pagina(0, 0);
    avanca(1);
    toca_pagina(0, 3);                                         /* cheia: sai uma das menos usadas, não a 0 */
    CHECK(quadro_da_pagina(0, 0) >= 0);
    CHECK(quadro_da_pagina(0, 1) == -1 || quadro_da_pagina(0, 2) == -1);
    CHECK(quadro_da_pagina(0, 1) == -1);                       /* empate de idade: a que chegou antes */
    CHECK(num_substituicoes == 1);
    /* o contador nunca passa de 15 bits, mesmo com a página usada a cada tique */
    for (int i = 0; i < 40; i++) { toca_pagina(0, 0); avanca(1); }
    CHECK(idade_codigo[quadro_da_pagina(0, 0)] > 0 && idade_codigo[quadro_da_pagina(0, 0)] <= 32767);
    /* envelhecimento: contador novo = (contador >> 1) + (acessada ? 0x4000 : 0) */
    int q = quadro_da_pagina(0, 0);
    idade_codigo[q] = 0x1234;
    pt = pt_do_processo(0);
    pt[0] |= 0x2000;
    avanca(1);
    CHECK(idade_codigo[q] == (0x1234 >> 1) + 0x4000);
    avanca(1);
    CHECK(idade_codigo[q] == ((0x1234 >> 1) + 0x4000) >> 1);   /* sem uso: só desloca */
}

static void t_fifo_e_lru_diferem(void) {
    printf("[T3 parte III: a mesma sequência de acessos, políticas diferentes]\n");
    /* página 0 é a "quente"; as outras rodam. Memória: 3 páginas de código. */
    int faltas[2];
    int pol[2] = { SUBST_FIFO, SUBST_LRU };
    for (int k = 0; k < 2; k++) {
        politica_substituicao = pol[k];
        prepara_programa_grande(8, 3);
        int base = tabela_processos[0].faltas_pagina;
        for (int rodada = 0; rodada < 12; rodada++) {
            toca_pagina(0, 0);                                 /* a quente é usada em todo tique */
            avanca(1);
            toca_pagina(0, 1 + rodada % 5);                    /* uma fria diferente de cada vez */
            avanca(1);
        }
        faltas[k] = tabela_processos[0].faltas_pagina - base;
        CHECK(fila_ok());
        CHECK(codigo_na_memoria() <= 3);
    }
    CHECK(faltas[SUBST_LRU] < faltas[SUBST_FIFO]);              /* LRU guarda a página quente; FIFO a joga fora */
    printf("    (informativo) faltas em 24 acessos: FIFO=%d, LRU=%d\n", faltas[SUBST_FIFO], faltas[SUBST_LRU]);
    politica_substituicao = SUBST_LRU;
}

static void t_substituicao_entre_processos(void) {
    printf("[T3 parte III: a vítima pode ser de outro processo]\n");
    for (int k = 0; k < 2; k++) {
        politica_substituicao = k == 0 ? SUBST_FIFO : SUBST_LRU;
        reset();
        disco_tamanho[PROG_INIT] = 4 * TAM_QUADRO_MEM;
        kernel_cria_proc(PROG_ESCRITA_CODIGO);                 /* pid 1 */
        kernel_cria_proc(PROG_INIT);                           /* pid 2 */
        executa_o_processo(1);
        int cod = codigo_na_memoria();                         /* 2: a página 0 de cada um */
        limite_quadros = quadros_alocados + 1;                 /* só mais 1 quadro */
        toca_pagina(1, 1);                                     /* usa o quadro que sobrava */
        CHECK(codigo_na_memoria() == cod + 1 && num_substituicoes == 0);
        int dados_do_1 = 0;
        for (int i = 0; i < PT_DADOS_BASE; i++) if (i != PAGINA_SO_LEITURA) dados_do_1 += (pt_tipo(pt_do_processo(0)[PT_DADOS_BASE + i]) != PAG_AUSENTE);
        toca_pagina(1, 2);                                     /* falta quadro: sai a página mais antiga (a 0 do pid 1) */
        CHECK(num_substituicoes == 1 && quadro_da_pagina(0, 0) == -1);
        CHECK(tabela_processos[0].estado != LIVRE);            /* o dono da página retirada continua vivo */
        for (int i = 0; i < PT_DADOS_BASE; i++) if (i != PAGINA_SO_LEITURA) dados_do_1 -= (pt_tipo(pt_do_processo(0)[PT_DADOS_BASE + i]) != PAG_AUSENTE);
        CHECK(dados_do_1 == 0);                                /* os dados e a tabela dele não foram tocados */
        /* quando ele voltar a executar, a falta traz a página de novo */
        avanca(T_QUANTUM);
        CHECK(processo_execucao == 0);
        F[REG_IP] = 4;
        trata_excecao(AUSENCIA_QUADRO, F);
        CHECK(quadro_da_pagina(0, 0) >= 0 && tabela_processos[0].faltas_pagina == 1);
        CHECK(fila_ok());
    }
    politica_substituicao = SUBST_LRU;
}

static void t_pagina_fixa_e_ancora(void) {
    printf("[T3 parte III: páginas que não podem sair]\n");
    /* a página 1 depende da 0 (que termina num opcode de 2 palavras). Com a 0 na memória, a 1 não pode sair,
     * mesmo que seja a menos usada: senão a CPU leria o operando como se fosse um opcode. */
    for (int k = 0; k < 2; k++) {
        politica_substituicao = k == 0 ? SUBST_LRU : SUBST_FIFO;
        reset();
        disco_tamanho[PROG_INIT] = 6 * TAM_QUADRO_MEM;
        disco_ultima[PROG_INIT][0] = OPCODE_ST_ABS;
        kernel_cria_proc(PROG_INIT);                           /* a 0 e, por precarga, a 1 */
        executa_o_processo(0);
        CHECK(quadro_da_pagina(0, 0) >= 0 && quadro_da_pagina(0, 1) >= 0);
        CHECK(pagina_fixa(quadro_da_pagina(0, 1)) == 1);       /* a 1 depende da 0 */
        CHECK(pagina_fixa(quadro_da_pagina(0, 0)) == 0);
        limite_quadros = quadros_alocados + 1;                 /* uma vaga a mais: cabem 3 páginas */
        toca_pagina(0, 2);                                     /* 0, 1, 2 na memória */
        toca_pagina(0, 0);                                     /* a 0 é usada neste tique */
        avanca(1);
        toca_pagina(0, 3);                                     /* cheia: alguém sai */
        if (politica_substituicao == SUBST_LRU) {
            /* as menos usadas são a 1 (a mais antiga) e a 2; a 1 está fixa, então sai a 2 */
            CHECK(quadro_da_pagina(0, 1) >= 0 && quadro_da_pagina(0, 2) == -1);
        } else {
            /* FIFO tira a mais antiga, a 0; a 1 fica sem a dependência e deixa de ser fixa */
            CHECK(quadro_da_pagina(0, 0) == -1 && quadro_da_pagina(0, 1) >= 0);
            CHECK(pagina_fixa(quadro_da_pagina(0, 1)) == 0);
        }
        /* o par nunca fica quebrado: 0 na memória e a 1 fora */
        for (int p = 4; p <= 5; p++) {
            toca_pagina(0, p);
            CHECK(!(quadro_da_pagina(0, 0) >= 0 && quadro_da_pagina(0, 1) == -1));
        }
    }
    /* a âncora: ao trazer a continuação de uma página, ela mesma não pode ser a vítima */
    politica_substituicao = SUBST_LRU;
    reset();
    disco_tamanho[PROG_INIT] = 5 * TAM_QUADRO_MEM;
    disco_ultima[PROG_INIT][3] = OPCODE_ST_ABS;
    kernel_cria_proc(PROG_INIT);
    executa_o_processo(0);
    for (int q = 0; q < MAX_QUADROS; q++) if (dono_codigo[q] >= 0) desmapeia_codigo(q);
    limite_quadros = quadros_alocados + 2;                     /* cabem exatamente 2 páginas */
    toca_pagina(0, 3);                                         /* a 3 e, por precarga, a 4 */
    CHECK(quadro_da_pagina(0, 3) >= 0 && quadro_da_pagina(0, 4) >= 0);
    CHECK(tabela_processos[0].estado == EXECUCAO);
}

static void t_criacao_retira_codigo_de_outros(void) {
    printf("[T3 parte III: criar um processo com a memória cheia retira código dos outros, nunca o dele]\n");
    politica_substituicao = SUBST_FIFO;
    reset();
    int precisa = 1 + 1 + 1 + PAGINAS_PILHA;                   /* tabela + código + 1 de globais + a pilha */
    disco_tamanho[PROG_INIT] = (precisa + 1) * TAM_QUADRO_MEM; /* páginas de código suficientes para ceder */
    kernel_cria_proc(PROG_INIT);
    executa_o_processo(0);
    for (int p = 1; p < precisa; p++) toca_pagina(0, p);       /* precisa páginas de código residentes */
    int cod = codigo_na_memoria();
    CHECK(cod == precisa);
    limite_quadros = quadros_alocados;                         /* memória "cheia" */
    CHECK(kernel_cria_proc(PROG_CONTADOR) == 2);
    CHECK(num_substituicoes == precisa);                       /* cada quadro novo tirou uma página de código do init */
    CHECK(quadro_da_pagina(1, 0) >= 0);                        /* o novo tem a página 0 dele */
    CHECK(dono_codigo[quadro_da_pagina(1, 0)] == 1);
    CHECK(tabela_processos[1].estado == PRONTO);
    CHECK(codigo_na_memoria() == 1);                           /* o init ficou sem nenhuma página de código na memória */
    politica_substituicao = SUBST_LRU;
}

static void t_limite_de_quadros(void) {
    printf("[T3 parte III: limite artificial e o mínimo que ainda funciona]\n");
    politica_substituicao = SUBST_LRU;
    /* um processo de 6 páginas, executando em sequência as páginas 0 a 5, duas vezes */
    int faltas_por_limite[8];
    int termina[8];
    for (int extra = 1; extra <= 6; extra++) {
        prepara_programa_grande(6, extra);
        int antes = tabela_processos[0].faltas_pagina;
        int morreu = 0;
        for (int volta = 0; volta < 2 && !morreu; volta++) {
            for (int p = 0; p < 6 && !morreu; p++) {
                toca_pagina(0, p);
                if (tabela_processos[0].estado == LIVRE) morreu = 1;
            }
        }
        faltas_por_limite[extra] = tabela_processos[0].faltas_pagina - antes;
        termina[extra] = !morreu;
    }
    for (int extra = 1; extra <= 6; extra++) CHECK(termina[extra]);          /* com 1 página só, ainda termina (devagar) */
    /* quanto menos quadros, mais faltas (ou o mesmo): nunca menos */
    for (int extra = 1; extra < 6; extra++) CHECK(faltas_por_limite[extra] >= faltas_por_limite[extra + 1]);
    CHECK(faltas_por_limite[6] == 5);                          /* cabe tudo: só as páginas 1 a 5 faltam (a 0 veio da criação) */
    CHECK(faltas_por_limite[1] > faltas_por_limite[6]);
    /* limite abaixo do que os dados e as tabelas exigem: o processo nem nasce */
    reset();
    limite_quadros = 3;
    CHECK(kernel_cria_proc(PROG_INIT) == -1 && num_falhas_memoria >= 1 && quadros_alocados == 0);
}

static void t_renormaliza_chegadas(void) {
    printf("[T3 parte III: a numeração de chegada não estoura o int de 16 bits]\n");
    politica_substituicao = SUBST_FIFO;
    prepara_programa_grande(6, 3);
    toca_pagina(0, 1);
    toca_pagina(0, 2);
    int q0 = quadro_da_pagina(0, 0), q1 = quadro_da_pagina(0, 1), q2 = quadro_da_pagina(0, 2);
    CHECK(chegada_codigo[q0] < chegada_codigo[q1] && chegada_codigo[q1] < chegada_codigo[q2]);
    proxima_chegada = 30000;                                   /* perto do estouro */
    chegada_codigo[q0] = 29990; chegada_codigo[q1] = 29995; chegada_codigo[q2] = 29999;
    toca_pagina(0, 3);                                         /* registra: renumera antes */
    CHECK(proxima_chegada < 100);
    CHECK(quadro_da_pagina(0, 0) == -1);                       /* a ordem se manteve: a 0 ainda era a mais antiga */
    int q3 = quadro_da_pagina(0, 3);
    CHECK(chegada_codigo[q3] > chegada_codigo[q1] && chegada_codigo[q1] < chegada_codigo[q2]);
    toca_pagina(0, 4);
    CHECK(quadro_da_pagina(0, 1) == -1);                       /* e a seguinte também respeitou a ordem */
    politica_substituicao = SUBST_LRU;
}

static void t_substituicao_no_relatorio(void) {
    printf("[T3 parte III: o relatório mostra política, limite e substituições]\n");
    for (int k = 0; k < 2; k++) {
        politica_substituicao = k == 0 ? SUBST_FIFO : SUBST_LRU;
        prepara_programa_grande(6, 2);
        for (int p = 1; p < 6; p++) toca_pagina(0, p);
        int subs = num_substituicoes, faltas = num_faltas_pagina, lim = limite_quadros;
        CHECK(subs >= 3);
        encerra_processos();
        char esperado[96];
        snprintf(esperado, sizeof esperado, "| Limite:%d | Politica:%s\n", lim, k == 0 ? "FIFO" : "LRU");
        CHECK(strstr(saida, esperado) != NULL);
        snprintf(esperado, sizeof esperado, "Paginas -> Faltas:%d Precargas:0 Substituicoes:%d Falhas de memoria:0\n", faltas, subs);
        CHECK(strstr(saida, esperado) != NULL);
        snprintf(esperado, sizeof esperado, "Quadros livres:%d de %d", MAX_QUADROS - PRIMEIRO_LIVRE_TESTE, MAX_QUADROS - PRIMEIRO_LIVRE_TESTE);
        CHECK(strstr(saida, esperado) != NULL);                         /* mesmo com substituições, nada vaza */
    }
    politica_substituicao = SUBST_LRU;
}


/* =====================================================================
 * Achados da revisão (um agente de IA leu o código e o simulador)
 * ===================================================================== */

static void t_programa_definido_antes_da_precarga(void) {
    printf("[revisão: a precarga da criação lê o programa certo, não o que estava naquela entrada]\n");
    reset();
    /* a entrada 0 já foi usada por outro programa (o init, número 0); agora a ocupa o escrita_codigo (número 3) */
    kernel_cria_proc(PROG_INIT);
    kernel_mata_proc(1, F);                                    /* mata o init de teste: a entrada 0 fica livre */
    tabela_processos[0].programa = PROG_INIT;                  /* resto do dono anterior da entrada */
    disco_tamanho[PROG_ESCRITA_CODIGO] = 3 * TAM_QUADRO_MEM;
    disco_ultima[PROG_ESCRITA_CODIGO][0] = OPCODE_ST_ABS;      /* a página 0 pede a 1 (precarga na criação) */
    CHECK(kernel_cria_proc(PROG_ESCRITA_CODIGO) >= 1);
    int idx = 0;
    for (int i = 0; i < NUM_PROCESSOS; i++) if (tabela_processos[i].estado != LIVRE && tabela_processos[i].programa == PROG_ESCRITA_CODIGO) idx = i;
    int q1 = quadro_da_pagina(idx, 1);
    CHECK(q1 >= 0);
    CHECK(mem_ptr(q1)[1] == PROG_ESCRITA_CODIGO * 100 + 1 + 1);     /* veio da trilha do programa certo */
    CHECK(mem_ptr(q1)[1] != PROG_INIT * 100 + 1 + 1);
}

static void t_alias_nao_vaza_quadro(void) {
    printf("[revisão: o alias só leitura nunca devolve um quadro que já é de outro]\n");
    politica_substituicao = SUBST_FIFO;
    reset();
    disco_tamanho[PROG_INIT] = 3 * TAM_QUADRO_MEM;
    kernel_cria_proc(PROG_ESCRITA_CODIGO);                     /* pid 1 */
    kernel_cria_proc(PROG_INIT);                               /* pid 2 */
    executa_o_processo(1);
    int q_antigo = quadro_da_pagina(1, 0);
    CHECK(q_antigo >= 0);
    CHECK(pt_do_processo(1)[PT_DADOS_BASE + PAGINA_SO_LEITURA] != 0);
    /* retira a página 0 do pid 2 e entrega o quadro a outro processo */
    desmapeia_codigo(q_antigo);
    CHECK(pt_do_processo(1)[PT_DADOS_BASE + PAGINA_SO_LEITURA] == 0);       /* o alias sumiu com a página */
    int q_novo = mem_aloca();
    CHECK(q_novo == q_antigo);                                 /* o quadro foi reaproveitado */
    pt_mapeia_codigo(pt_do_processo(0), 2, q_novo);
    registra_codigo(q_novo, 0, 2, pt_do_processo(0));
    int antes = quadros_alocados;
    /* agora o pid 2 morre: não pode liberar o quadro que mudou de dono */
    kernel_mata_proc(0, F);
    CHECK(tabela_processos[1].estado == LIVRE);
    CHECK(quadro_ocupado[q_novo] == 1 && dono_codigo[q_novo] == 0);
    CHECK(quadros_alocados == antes - quadros_do_programa(3) + 1);         /* só o que era do pid 2 */
    politica_substituicao = SUBST_LRU;
}

static void t_memoria_nao_invade_as_pilhas_da_bios(void) {
    printf("[revisão: os quadros de usuário ficam abaixo das pilhas da BIOS]\n");
    /* bios.asm: pilha_nucleo = 0xE000 (cresce para baixo) e pilha_sistema = 0xF000. Deixamos 4 KB de folga. */
    CHECK(MAX_QUADROS * TAM_QUADRO_MEM <= 0xE000 - 0x1000);
    CHECK(mem_total_usuario() == MAX_QUADROS - PRIMEIRO_LIVRE_TESTE);
}


/* =====================================================================
 * A lista de páginas de código (para o envelhecimento ser barato)
 * ===================================================================== */

/* invariantes: a lista, as posições e os metadados concordam; cada entrada guardada aponta para a entrada certa */
static int lista_ok(void) {
    int n = 0;
    for (int q = 0; q < MAX_QUADROS; q++) if (dono_codigo[q] >= 0) n++;
    if (n != codigo_n) return 0;
    for (int i = 0; i < codigo_n; i++) {
        int q = codigo_lista[i];
        if (dono_codigo[q] < 0 || codigo_pos[q] != i) return 0;
        for (int j = i + 1; j < codigo_n; j++) if (codigo_lista[j] == q) return 0;
        int *pt = pt_do_processo(dono_codigo[q]);
        if (entrada_pt[q] != &pt[pagina_codigo[q]]) return 0;
        if (pt_tipo(*entrada_pt[q]) != PAG_LEITURA || pt_quadro(*entrada_pt[q]) != q) return 0;
    }
    return 1;
}

static void t_lista_de_codigo(void) {
    printf("[T3 parte III: a lista de páginas de código acompanha cada carga, retirada e morte]\n");
    for (int k = 0; k < 2; k++) {
        politica_substituicao = k == 0 ? SUBST_FIFO : SUBST_LRU;
        reset();
        disco_tamanho[PROG_INIT] = 7 * TAM_QUADRO_MEM;
        kernel_cria_proc(PROG_INIT);
        kernel_cria_proc(PROG_CONTADOR);
        kernel_cria_proc(PROG_ESCRITA_CODIGO);
        CHECK(lista_ok() && codigo_n == 3);
        executa_o_processo(0);
        limite_quadros = quadros_alocados + 3;                 /* só 3 quadros além dos atuais */
        /* sequência fixa de acessos a páginas de dois processos; a lista tem que continuar coerente sempre */
        int seq[40] = { 1,2,3,4,1,5,6,1,2,3,6,5,1,1,4,2,6,3,5,1, 2,2,3,6,4,5,1,3,2,6,1,4,5,3,2,1,6,5,4,3 };
        for (int i = 0; i < 40; i++) {
            toca_pagina(0, seq[i]);
            if (i % 3 == 0) avanca(1);
            CHECK(lista_ok());
            CHECK(codigo_n <= 3 + 3);                          /* nunca passa do que o limite permite */
        }
        kernel_mata_proc(2, F);                                /* morte de um processo no meio do uso */
        CHECK(lista_ok());
        kernel_mata_proc(3, F);
        CHECK(lista_ok());
        encerra_processos();
        CHECK(codigo_n == 0 && lista_ok());
    }
    politica_substituicao = SUBST_LRU;
}

static void t_envelhecimento_so_visita_o_que_existe(void) {
    printf("[T3 parte III: o envelhecimento percorre só as páginas na memória]\n");
    politica_substituicao = SUBST_LRU;
    reset();
    disco_tamanho[PROG_INIT] = 4 * TAM_QUADRO_MEM;
    kernel_cria_proc(PROG_INIT);
    executa_o_processo(0);
    toca_pagina(0, 1); toca_pagina(0, 2);
    CHECK(codigo_n == 3);
    /* uma página "fantasma": quadro com lixo nos metadados, fora da lista, não pode ser tocado */
    int q_fantasma = MAX_QUADROS - 1;
    idade_codigo[q_fantasma] = 777;
    avanca(1);
    CHECK(idade_codigo[q_fantasma] == 777);
    /* o período do envelhecimento: a cada PERIODO_ENVELHECIMENTO tiques */
    int q = quadro_da_pagina(0, 1);
    idade_codigo[q] = 0x1000;
    pt_do_processo(0)[1] |= 0x2000;
    contador_envelhecimento = 0;
    for (int i = 0; i < PERIODO_ENVELHECIMENTO; i++) avanca(1);
    CHECK(idade_codigo[q] == (0x1000 >> 1) + 0x4000);
}


static void t_limite_inicial_configurado(void) {
    printf("[T3 parte III: o limite configurado vale a partir do boot]\n");
    reset();
    int salvo = limite_inicial;
    limite_inicial = 12;                                       /* só 12 quadros para todos os processos */
    CHECK(inicializa_processos(F) == 0);
    CHECK(limite_quadros == 12 && quadros_alocados <= 12);
    limite_inicial = 9999;                                     /* maior que o que existe: vira "sem limite" */
    CHECK(inicializa_processos(F) == 0);
    CHECK(limite_quadros == mem_total_usuario());
    limite_inicial = salvo;
}


/* o console do simulador mostra no máximo 5 linhas: nenhuma "tela" do relatório pode passar disso, senão
 * as primeiras linhas rolam para fora antes de alguém ler (foi o que aconteceu com o título e a linha de processos) */
static void t_relatorio_cabe_no_console(void) {
    printf("[relatório: cada tela tem no máximo 5 linhas, contando a pausa]\n");
    for (int n = 0; n <= 16; n++) {
        reset();
        for (int pid = 1; pid <= n; pid++) preenche_hist(pid, pid, 0, 0, 1, 1, 0, 0, pid, 0);
        print_metricas();
        int linhas = 0, telas = 0, maior = 0;
        for (const char *c = saida; *c; c++) {
            if (*c != '\n') continue;
            linhas++;
            /* a linha que acabou de fechar é uma pausa? (começa com "-- ") */
            const char *ini = c;
            while (ini > saida && ini[-1] != '\n') ini--;
            if (strncmp(ini, "-- ", 3) == 0) {
                if (linhas > maior) maior = linhas;
                telas++;
                linhas = 0;
            }
        }
        if (linhas > maior) maior = linhas;                 /* a tela final (sem pausa depois) */
        CHECK(maior <= 5);
        CHECK(telas == pausas);
    }
}


static void t_relatorio_resumido_dos_experimentos(void) {
    printf("[relatório resumido para os experimentos]\n");
    reset();
    relatorio_resumido = 1;
    limite_quadros = 20;
    politica_substituicao = SUBST_FIFO;
    tempo_total_exec = 237; num_faltas_pagina = 14; num_precargas = 6; num_substituicoes = 3; num_falhas_memoria = 0;
    preenche_hist(1, 237, 0, 0, 7, 7, 6, 0, 27, 210);
    historico_metricas[0].faltas_pagina = 1;
    preenche_hist(2, 38, 2, 0, 3, 3, 0, 2, 36, 0);
    historico_metricas[1].faltas_pagina = 6;
    print_metricas();
    CHECK(strcmp(saida,
        "EXP FIFO lim=20 t=237 falt=14 prec=6 subst=3 fmem=0\n"
        "P1 r=237 f=1\n"
        "P2 r=38 f=6\n") == 0);
    CHECK(pausas == 0);                                        /* nada de esperar tecla: roda sem ninguém */
    /* o relatório completo continua intacto quando o modo está desligado */
    reset();
    relatorio_resumido = 0;
    print_metricas();
    CHECK(strstr(saida, "=== METRICAS DO S.O. ===") != NULL && strstr(saida, "EXP ") == NULL);
    /* mais de 3 processos: nunca passa de 5 linhas */
    reset();
    relatorio_resumido = 1;
    for (int pid = 1; pid <= 6; pid++) preenche_hist(pid, pid, 0, 0, 1, 1, 0, 0, pid, 0);
    print_metricas();
    int linhas = 0;
    for (const char *c = saida; *c; c++) if (*c == '\n') linhas++;
    CHECK(linhas <= 5);
    /* e vindo de encerra_processos, com os dados reais */
    reset();
    relatorio_resumido = 1;
    politica_substituicao = SUBST_LRU;
    kernel_cria_proc(PROG_INIT);
    kernel_cria_proc(PROG_CONTADOR);
    executa_o_processo(0);
    avanca(5);
    encerra_processos();
    CHECK(halt_chamado == 1);
    CHECK(strstr(saida, "EXP LRU lim=") == saida);
    CHECK(strstr(saida, " t=5 falt=0 prec=0 subst=0 fmem=0\n") != NULL);
    CHECK(strstr(saida, "P1 r=5 f=0\n") != NULL && strstr(saida, "P2 r=5 f=0\n") != NULL);
    relatorio_resumido = 0;
}


/* =====================================================================
 * A pilha no topo do espaço virtual
 * ===================================================================== */

/* "executa" n pushes de 2 bytes, como a CPU: sp = sp - 2, depois grava em sp. Devolve quantos deram certo
 * antes de achar uma página de dados ausente, ou -1 se passou por uma página não gravável. */
static int pushes_que_cabem(int idx, int n) {
    int *pt = pt_do_processo(idx);
    int sp = tabela_processos[idx].quadro[REG_SP] & 0xFFFF;
    for (int i = 0; i < n; i++) {
        sp = (sp - 2) & 0xFFFF;                                /* o sp tem 16 bits: 0 - 2 = 0xFFFE */
        int pagina = sp >> 9;
        int tipo = pt_tipo(pt[PT_DADOS_BASE + pagina]);
        if (tipo == PAG_AUSENTE) return i;
        if (tipo != PAG_ESCRITA_MOD) return -1;
    }
    return n;
}

static void t_pilha_no_topo(void) {
    printf("[pilha: começa no último endereço da última página e desce de página em página]\n");
    reset();
    disco_tamanho[PROG_INIT] = 600;                            /* C = 2 */
    kernel_cria_proc(PROG_INIT);
    int *pt = pt_do_processo(0);
    CHECK((tabela_processos[0].quadro[REG_SP] & 0xFFFF) == 0);   /* 65536 vira 0 em 16 bits */
    CHECK(pt_tipo(pt[255]) == PAG_ESCRITA_MOD);                /* a última entrada da tabela: página de dados 127 */
    CHECK(PT_DADOS_BASE + PAGINA_TOPO == 255);
    /* o 1º push cai em 0xFFFE, na última página; a pilha cabe PAGINAS_PILHA * 256 palavras */
    int palavras = PAGINAS_PILHA * (TAM_QUADRO_MEM / 2);
    CHECK(pushes_que_cabem(0, 1) == 1);
    CHECK(pushes_que_cabem(0, palavras) == palavras);          /* desce por todas as páginas da pilha */
    CHECK(pushes_que_cabem(0, palavras + 1) == palavras);      /* o seguinte cai numa página ausente: interrupção 5 */
    /* cada página da pilha é um quadro diferente, zerado */
    for (int i = 0; i < PAGINAS_PILHA; i++)
        for (int j = i + 1; j < PAGINAS_PILHA; j++)
            CHECK(pt_quadro(pt[255 - i]) != pt_quadro(pt[255 - j]));
    /* a pilha nunca encosta nas globais: entre as duas regiões há páginas ausentes */
    int ultima_global = 1, primeira_da_pilha = PAGINA_TOPO - PAGINAS_PILHA + 1;
    CHECK(primeira_da_pilha - ultima_global > 1);
    for (int pag = ultima_global + 1; pag < primeira_da_pilha; pag++) {
        if (pag == PAGINA_SO_LEITURA) continue;                /* o alias só leitura mora aqui no meio, por escolha */
        CHECK(pt_tipo(pt[PT_DADOS_BASE + pag]) == PAG_AUSENTE);
    }
    /* o maior programa (18 páginas) ainda cabe: globais e pilha não se sobrepõem nem passam da tabela */
    reset();
    disco_tamanho[PROG_INIT] = 18 * TAM_QUADRO_MEM;
    CHECK(kernel_cria_proc(PROG_INIT) == 1);
    pt = pt_do_processo(0);
    CHECK(18 + PAGINAS_PILHA <= PAGINA_TOPO + 1);
    for (int i = 0; i < 18; i++) CHECK(pt_tipo(pt[PT_DADOS_BASE + i]) == PAG_ESCRITA_MOD);
    CHECK(pushes_que_cabem(0, palavras) == palavras);
    /* a morte devolve todos os quadros, inclusive os da pilha */
    encerra_processos();
    CHECK(quadros_alocados == 0);
}

static void t_estouro_da_pilha_mata_o_processo(void) {
    printf("[pilha: estourar a pilha vira interrupção 5 e mata só o processo culpado]\n");
    reset();
    kernel_cria_proc(PROG_ESCRITA_CODIGO);
    kernel_cria_proc(PROG_CONTADOR);                           /* pid 2: o que estoura a pilha */
    executa_o_processo(1);
    int antes = quadros_alocados;
    /* a pilha cheia: o próximo push iria para uma página ausente (ver t_pilha_no_topo). O kernel recebe a
     * interrupção 5 com um ip numa página de código mapeada: é acesso ilegal, e o processo morre. */
    F[REG_IP] = 20;
    trata_excecao(AUSENCIA_QUADRO, F);
    CHECK(tabela_processos[1].estado == LIVRE);
    CHECK(strstr(saida, "EXCECAO 5 no processo 2") != NULL);
    CHECK(quadros_alocados == antes - quadros_do_programa(1));
    CHECK(halt_chamado == 0 && tabela_processos[0].estado != LIVRE);   /* o resto do sistema continua */
}

static void suite_legada(void) {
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
}

int main(void) {
    /* a lógica de processos/estados/fila vale para QUALQUER escalonador:
     * roda a suíte antiga nos dois (com prioridades iguais, PRIO desempata pela fila) */
    int esc[2] = { ESCALONADOR_RR, ESCALONADOR_PRIO };
    for (int k = 0; k < 2; k++) {
        escalonador = esc[k];
        printf("\n===== suíte base com %s =====\n", k == 0 ? "ROUND-ROBIN" : "PRIORIDADE");
        suite_legada();
    }

    printf("\n===== quantum, prioridade e métricas =====\n");
    t_overflow_da_prioridade();
    t_atualiza_prio();
    t_escolhe_por_prioridade();
    t_so_tick_quantum();
    t_so_tick_fila_vazia();
    t_so_tick_acordado_e_preemptado();
    t_so_tick_idle();
    t_prioridade_io_vs_cpu();
    t_metricas_muda_estado();
    t_metricas_sem_resposta();
    t_metricas_entrada_reaproveitada();
    t_metricas_invariantes();
    t_contagem_syscalls();
    t_reinicio_limpa_metricas();
    t_historico_limite();
    t_print_metricas_formato();
    t_print_metricas_paginacao();
    t_print_metricas_pelo_encerra();
    t_print_metricas_sem_paginacao();
    t_relatorio_cabe_no_console();
    t_relatorio_resumido_dos_experimentos();

    printf("\n===== T3: paginação =====\n");
    t_cria_proc_paginado();
    t_programas_diferentes();
    t_mesmo_binario_dados_isolados();
    t_cria_proc_erros();
    t_morte_devolve_quadros();
    t_excecao_mata_o_processo();
    t_reinicio_com_memoria_suja();
    t_fim_da_imagem_protege_o_kernel();

    printf("\n===== T3 parte II: código por demanda =====\n");
    t_falta_de_codigo_legitima();
    t_falta_de_codigo_isolada();
    t_falta_de_codigo_ilegal();
    t_falta_no_init();
    t_palavra_pede_extensao();
    t_precarga_na_criacao();
    t_precarga_na_falta();

    printf("\n===== T3 parte III: substituição de páginas =====\n");
    t_metadados_do_codigo();
    t_fifo_retira_o_mais_antigo();
    t_lru_retira_a_menos_usada();
    t_fifo_e_lru_diferem();
    t_substituicao_entre_processos();
    t_pagina_fixa_e_ancora();
    t_criacao_retira_codigo_de_outros();
    t_limite_de_quadros();
    t_renormaliza_chegadas();
    t_substituicao_no_relatorio();

    printf("\n===== achados da revisão =====\n");
    t_programa_definido_antes_da_precarga();
    t_alias_nao_vaza_quadro();
    t_memoria_nao_invade_as_pilhas_da_bios();
    t_limite_inicial_configurado();
    t_pilha_no_topo();
    t_estouro_da_pilha_mata_o_processo();
    t_lista_de_codigo();
    t_envelhecimento_so_visita_o_que_existe();

    printf("\n%d verificacoes, %d falha(s)\n", total, falhas);
    return falhas ? 1 : 0;
}