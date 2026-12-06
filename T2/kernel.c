#define NUM_PROCESSOS 8
#define TAM_QUADRO   16

#define PID_INIT 1

// ESTADOS
#define LIVRE       0
#define EXECUCAO    1
#define PRONTO      2
#define BLOQUEADO   3

// ÍNDICES DOS REGISTRADORES NO QUADRO
#define REG_SP 6
#define REG_IP 7
#define REG_SR 8

// MOTIVOS DE BLOQUEIO DE PROCESSOS
#define NENHUM  0
#define ESCRITA 1
#define LEITURA 2
#define ESPERA  3

#define STACK_SIZE 128

// TEMPO DE QUANTUM EM TICKS E
// ESCALA DE PRECISÃO DA PRIORIDADE
#define T_QUANTUM 16
#define ESCALA_PRIO 1000

// PERMITE ESCOLHER O ESCALONADOR
// POR MEIO DE UMA VARIÁVEL GLOBAL
#define ESCALONADOR_RR 0
#define ESCALONADOR_PRIO 1

// INT_MAX DO MANCHA
#define M_INT_MAX 32767

struct Processo {
// parte 1
    int pid; //
    int estado; // PRONTO, EXECUCAO, BLOQUEADO, LIVRE (se a entrada da tabela está livre)
    int quadro[TAM_QUADRO]; // U: r0-r4, bp, sp, ip; S: sr, s1-s3, cs, cl, ds, dl
// parte 2
    int motivo_bloqueio; //
    int pid_esperado; // quem ele está esperando quando chama espera_proc
    int c_escrita; // salva o caractere a ser escrito quando ocorre um bloqueio de escrita
// parte 3
    int prioridade; // usada pelo escalonador de prioridade
};

int processo_execucao = -1; // -1 significa nenhum em execução
struct Processo tabela_processos[NUM_PROCESSOS];
int pilhas[NUM_PROCESSOS][STACK_SIZE]; // cada processo tem 256 bytes pra trabalhar
int next_pid = PID_INIT;
int fila_processos[NUM_PROCESSOS];
int quantum_restante = 0;

int escalonador = ESCALONADOR_PRIO; // controla o escalonador utilizado

// "Processo" idle
int idle_pilha[TAM_QUADRO];
void idle_loop(void) { for (;;) {} }

int idx_livre_tabela(void);
int idx_por_pid(int pid);
int pid_gen(void);
void muda_estado(int idx_tabela, int estado_novo);

int monta_quadro_inicial(int idx_tabela, int pid, int sp, int ip);
void salva_contexto(int idx_tabela, int *quadro);
void restaura_contexto(int idx_tabela, int *quadro);
void so_escalona(int *quadro);
void so_tick(int *quadro); // trata o quantum e chama so_escalona

int inicializa_processos(int *quadro);
void encerra_processos(void);
void cpu_halt(void);

// chamadas
int kernel_cria_proc(void (*entry)(void));
int kernel_mata_proc(int pid, int *quadro);
int kernel_escreve(int c, int *quadro);
int kernel_le(int *quadro);
int kernel_espera_proc(int pid, int *quadro);

// por enquanto, todo código da pasta programas/ tem que ter um init
// essa declaração serve pra poder compilar e linkar os arquivos .asm
void init(void);

// auxiliares definidas em ponte.asm
int escreve_caractere(int c); // escreve um caractere usando a bios
int console_disponivel(void); // retorna o número de caracteres no console
int le_console(void); // le o primeiro caractere do console
int console_estado(void); // retorna o valor da porta de estado do console

// trata o retorno de console_estado()
int console_pronto_escrita(void);

// auxiliar pra escrever strings
void kernel_puts(char *s);

int bloqueia_processo_atual(int *quadro);
void acorda_esperando(int pid);
void trata_pendencias_leitura(void);
void trata_pendencias_escrita(void);

// retorna o primeiro índice [0, NUM_PROCESSOS) livre da tabela de processos
// se nenhum estiver livre retorna -1
int idx_livre_tabela(void) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (tabela_processos[i].estado == LIVRE) {
            return i;
        }
    }

    return -1;
}

// retorna o idx da tabela de processos que tem o pid do argumento,
// se não existir retorna -1
int idx_por_pid(int pid) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (tabela_processos[i].pid == pid) {
            return i;
        }
    }

    return -1;
}

// gera um pid para um processo
// sempre começa em 1
int pid_gen(void) {
    int prev_pid = next_pid;
    next_pid++;
    return prev_pid;
}

int busca_processo_fila(int idx_tabela) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (fila_processos[i] == idx_tabela) {
            return i;
        }
    }
    return -1;
}

int idx_livre_fila(void) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (fila_processos[i] == -1) { return i; }
    }

    return -1;
}

void muda_estado(int idx_tabela, int estado_novo) {
    if (idx_tabela < 0 || idx_tabela >= NUM_PROCESSOS) { return; }
    if (estado_novo == tabela_processos[idx_tabela].estado) { return; }
    int estado_antigo = tabela_processos[idx_tabela].estado;
    if (estado_antigo == PRONTO) {
        int i;
        for (i = busca_processo_fila(idx_tabela); i >= 0 && i < NUM_PROCESSOS-1; i++) {
            fila_processos[i] = fila_processos[i+1];
        }
        if (i >= 0) { fila_processos[NUM_PROCESSOS-1] = -1; }
    } else if (estado_novo == PRONTO) {
        int idx_livre = idx_livre_fila();
        if (idx_livre < 0) { return; }
        fila_processos[idx_livre] = idx_tabela;
    }
    tabela_processos[idx_tabela].estado = estado_novo;
}

// limpa o quadro anterior e monta o do processo @pid na entrada @idx_tabela
int monta_quadro_inicial(int idx_tabela, int pid, int sp, int ip) {
    if (pid < 1 || idx_tabela < 0 || idx_tabela >= NUM_PROCESSOS) { return -1; }
    tabela_processos[idx_tabela].pid = pid;
    for (int i = 0; i < TAM_QUADRO; i++) { tabela_processos[idx_tabela].quadro[i] = 0; } // limpa o quadro do processo antes de alocar um novo processo
    muda_estado(idx_tabela, PRONTO);
    tabela_processos[idx_tabela].prioridade = ESCALA_PRIO/2;
    tabela_processos[idx_tabela].pid_esperado = 0;
    tabela_processos[idx_tabela].motivo_bloqueio = NENHUM;
    tabela_processos[idx_tabela].quadro[REG_SP] = sp;
    tabela_processos[idx_tabela].quadro[REG_IP] = ip;
    tabela_processos[idx_tabela].quadro[REG_SR] = 0x0000; // já habilita as interrupções

    return 0;
}

// cria um processo a partir de uma entrada
// retorna o pid do processo criado em sucesso
// retorna -1 em caso de falha
int kernel_cria_proc(void (*entry)(void)) {
    int idx_tabela = idx_livre_tabela();
    if (idx_tabela < 0) { return -1; }
    int pid = pid_gen();
    if (pid < 1) { return -1; }
    if (monta_quadro_inicial(idx_tabela, pid, (int)&pilhas[idx_tabela][STACK_SIZE], (int)entry) < 0) { return -1; }
    return pid;
}

// marca uma entrada da tabela de processos como livre
int libera_entrada(int idx_morto) {
    int pid_morto = tabela_processos[idx_morto].pid;
    tabela_processos[idx_morto].pid = 0;
    muda_estado(idx_morto, LIVRE);
    return pid_morto;
}

// quando um processo faz a chamada de matar o processo nele mesmo
int proc_morre(int *quadro) {
    int idx_morto = processo_execucao;
    processo_execucao = -1;
    libera_entrada(idx_morto);
    so_escalona(quadro);
    return quadro[0];
}

// quando um processo faz a chamada de matar processo em um outro
int proc_mata(int pid) {
    int idx_morto = idx_por_pid(pid);
    if (idx_morto < 0) { return -1; }
    int pid_morto = libera_entrada(idx_morto);
    return pid_morto;
}

// TODO: cuidar a parte de encerrar o sistema quando ocorrer exceção
int kernel_mata_proc(int pid, int *quadro) {
    if (pid < 1) { return -1; }
    if (idx_por_pid(pid) == -1) { return -1; }
    if (pid == PID_INIT) { encerra_processos(); return PID_INIT; } // encerra e execução se tentar matar o init
    int ret = 0;
    acorda_esperando(pid);
    // o handler assume que processo_execucao >= 0
    // pois algum processo precisa estar exeutando pra fazer uma chamada
    if (processo_execucao >= 0 && pid == tabela_processos[processo_execucao].pid) {
        ret = proc_morre(quadro);
    } else {
        ret = proc_mata(pid);
    }
    return ret;
}

// salva o contexto do processo em execução em uma entrada da tabela
void salva_contexto(int idx_tabela, int *quadro) {
    if (idx_tabela < 0) { return; }
    for (int i = 0; i < TAM_QUADRO; i++) {
        tabela_processos[idx_tabela].quadro[i] = quadro[i];
    }
}

// restaura o contexto de uma entrada da tabela pra ser executado novamentes
void restaura_contexto(int idx_tabela, int *quadro) {
    if (idx_tabela < 0) {
        for (int i = 0; i < TAM_QUADRO; i++) { quadro[i] = 0; }
        quadro[REG_IP] = (int)idle_loop;
        quadro[REG_SP] = (int)&idle_pilha[TAM_QUADRO];
        quadro[REG_SR] = 0x000;
    } else {
        for (int i = 0; i < TAM_QUADRO; i++) {
            quadro[i] = tabela_processos[idx_tabela].quadro[i];
        }
    }
}

// TODO: tratar o caso do idle
void escolhe_proximo(void) {
    if (processo_execucao >= 0 && tabela_processos[processo_execucao].estado == EXECUCAO) { return; }
    processo_execucao = -1;
    if (escalonador == ESCALONADOR_RR) {
        processo_execucao = fila_processos[0];
    } else if (escalonador == ESCALONADOR_PRIO) {
        int menor_prio = M_INT_MAX;
        for (int i = 0; i < NUM_PROCESSOS && fila_processos[i] != -1; i++) {
            if (tabela_processos[fila_processos[i]].prioridade < menor_prio) {
                menor_prio = tabela_processos[fila_processos[i]].prioridade;
                processo_execucao = fila_processos[i];
            }
        }
    }
    if (processo_execucao >= 0) { quantum_restante = T_QUANTUM; }
    muda_estado(processo_execucao, EXECUCAO);
}

void so_escalona(int *quadro) {
    salva_contexto(processo_execucao, quadro); // tem verificação para o proc_exe == -1
    trata_pendencias_escrita();
    trata_pendencias_leitura();
    escolhe_proximo();
    restaura_contexto(processo_execucao, quadro);  // tem verificação para o proc_exe == -1
}

void atualiza_prio(int idx_tabela) {
    if (idx_tabela < 0 || idx_tabela >= NUM_PROCESSOS) { return; }
    int t_exec = T_QUANTUM - quantum_restante;
    int uso = (t_exec * ESCALA_PRIO) / T_QUANTUM;
    tabela_processos[idx_tabela].prioridade = (tabela_processos[idx_tabela].prioridade + uso) / 2;
}

void so_tick(int *quadro) {
    if (processo_execucao >= 0 && tabela_processos[processo_execucao].estado == EXECUCAO) {
        quantum_restante--;
        if (quantum_restante <= 0) {
            // os tratamentos de pendencias são chamados em so_escalona, mas
            // estão sendo chamadas aqui também para que os processos que já
            // poderiam estar prontos entrem na fila antes do atual que zerou o quantum
            trata_pendencias_escrita();
            trata_pendencias_leitura();
            muda_estado(processo_execucao, PRONTO);
            atualiza_prio(processo_execucao);
        }
    }
    so_escalona(quadro);
}

int inicializa_processos(int *quadro) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        libera_entrada(i);
    }
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        fila_processos[i] = -1;
    }
    next_pid = 1;
    processo_execucao = -1;
    quantum_restante = 0;
    int pid = kernel_cria_proc(init);
    if (pid != PID_INIT) { return -1; }
    so_escalona(quadro);
    return 0;
}

// ainda não tem metricas reais
void print_metricas(void) {
    escreve_caractere('\n');
    kernel_puts("Fim do S.O.");
    escreve_caractere('\n');
}

// mata todos os processos e para a cpu
void encerra_processos(void) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (tabela_processos[i].estado != LIVRE) {
            libera_entrada(i);
        }
    }
    print_metricas();
    cpu_halt();
}

int kernel_escreve(int c, int *quadro) {
    if (c == '\0') { return 0; }
    if (!console_pronto_escrita()) {
        if (processo_execucao < 0) { return -1; }
        tabela_processos[processo_execucao].motivo_bloqueio = ESCRITA;
        tabela_processos[processo_execucao].c_escrita = c;
        return bloqueia_processo_atual(quadro);
    }
    else {
        escreve_caractere(c);
        return 1;
    }
}

void kernel_puts(char *s) {
    char *p = s;
    while (*p != '\0') {
        escreve_caractere(*p++);
    }
}

int kernel_le(int *quadro) {
    int contagem = console_disponivel();
    if (contagem < 1) {
        if (processo_execucao < 0) { return -1; }
        tabela_processos[processo_execucao].motivo_bloqueio = LEITURA;
        return bloqueia_processo_atual(quadro);
    } else {
        return le_console();
    }
}

void erro_inicializacao(void) {
    kernel_puts("Erro na inicializacao do S.O.");
    cpu_halt();
}

int bloqueia_processo_atual(int *quadro) {
    if (processo_execucao < 0) { return -1; }
    atualiza_prio(processo_execucao);
    muda_estado(processo_execucao, BLOQUEADO);
    so_escalona(quadro);
    return quadro[0];
}

int kernel_espera_proc(int pid, int *quadro) {
    if (processo_execucao < 0 || pid == tabela_processos[processo_execucao].pid ||  pid < 1 || idx_por_pid(pid) < 0) { return -1; }
    tabela_processos[processo_execucao].pid_esperado = pid;
    tabela_processos[processo_execucao].motivo_bloqueio = ESPERA;
    return bloqueia_processo_atual(quadro);
}

// acorda quem estava esperando a morte do processo identificado por pid
void acorda_esperando(int pid) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (tabela_processos[i].estado == BLOQUEADO && tabela_processos[i].motivo_bloqueio == ESPERA && tabela_processos[i].pid_esperado == pid) {
            muda_estado(i, PRONTO);
            tabela_processos[i].pid_esperado = 0;
            tabela_processos[i].motivo_bloqueio = NENHUM;
            // 0 representa que o processo esperado morreu
            // é escrito no r0 do processo, seguindo a convenção
            tabela_processos[i].quadro[0] = 0;
        }
    }
}

void trata_pendencias_leitura(void) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (tabela_processos[i].estado == BLOQUEADO && tabela_processos[i].motivo_bloqueio == LEITURA && console_disponivel() >= 1) {
            tabela_processos[i].quadro[0] = le_console();
            muda_estado(i, PRONTO);
            tabela_processos[i].motivo_bloqueio = NENHUM;
        }
    }
}

int console_pronto_escrita(void) {
    return (console_estado() & 1);
}

void trata_pendencias_escrita(void) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (tabela_processos[i].estado == BLOQUEADO && tabela_processos[i].motivo_bloqueio == ESCRITA && console_pronto_escrita()) {
            escreve_caractere(tabela_processos[i].c_escrita);
            tabela_processos[i].quadro[0] = 1;
            muda_estado(i, PRONTO);
            tabela_processos[i].motivo_bloqueio = NENHUM;
        }
    }
}