// T3: processos paginados, programas carregados do disco
#include "programas.h"   // PROG_<NOME>, NUM_PROGRAMAS
#include "memoria.c"     // gerenciador de quadros e tabelas de páginas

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
#define REG_PT 12   // s4: sob paginação (P=1) é o endereço físico da tabela de páginas

// sr inicial de um processo: S=0 (usuário), P=1 (paginação), I=0, D=0 (interrupções ligadas)
#define SR_PAGINACAO 0x4000
// o módulo de cada programa começa com uma palavra (seu tamanho); o código vem logo depois
#define IP_INICIAL 2

// A pilha fica no TOPO do espaço virtual, as páginas de dados 127, 126, ... (as últimas
// entradas da tabela) e o sp começa no último endereço da última página. Como a pilha cresce para baixo, ela
// "desce" de página em página até o limite de PAGINAS_PILHA; abaixo disso a página não existe (tipo 0) e o
// estouro vira a interrupção 5 em vez de pisar nas variáveis globais, que ficam nas páginas de dados baixas.
#define PAGINAS_PILHA 2
#define PAGINA_TOPO 127

// SP_INICIAL é o primeiro endereço DEPOIS da última página do espaço virtual: (127 + 1) * 512 = 65536.
// Num inteiro de 16 bits isso dá a volta e vale 0, mas é o FIM do espaço de endereçamento, não o endereço 0:
// o push decrementa o sp ANTES de gravar, então o primeiro push (e o call do crt0) escreve em 65534 = 0xFFFE,
// a última palavra da última página. O programa pilha_funda imprime o endereço de uma variável local
// (algo como FFFA) para mostrar isso.
#define SP_INICIAL ((PAGINA_TOPO + 1) * TAM_QUADRO_MEM)
#define PAGINAS_POR_TRILHA 18  // um programa ocupa no máximo uma trilha do disco

// Substituição de páginas de código quando faltam quadros
#define SUBST_FIFO 0   // retira a página que está há mais tempo na memória
#define SUBST_LRU  1   // retira a menos usada recentemente (envelhecimento com o bit de acesso)
#define POLITICA_SUBSTITUICAO SUBST_LRU   // SUBST_FIFO ou SUBST_LRU (para os experimentos do relatório)
#define PERIODO_ENVELHECIMENTO 1   // envelhece as páginas a cada tantos tiques (1 = a cada interrupção do relógio)
#define RELATORIO_RESUMIDO 0   // 1 = o relatório vira 3 ou 4 linhas com os números dos experimentos (cabe no console)
#define LIMITE_QUADROS_USUARIO 128   // quadros que os processos podem ocupar ao mesmo tempo (128 = sem limite)

// MOTIVOS DE BLOQUEIO DE PROCESSOS
#define NENHUM  0
#define ESCRITA 1
#define LEITURA 2
#define ESPERA  3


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

#define NUM_INTERRUPCOES 16

// MÁXIMO DE PROCESSOS NO HISTÓRICO
#define MAX_HISTORICO 16

#define TRUE 1
#define FALSE 0

// DEFINES DE INTERRUPÇÕES, PRA USAR COMO ÍNDICE NO VETOR DE CONTAGEM
#define BOOT 0
#define VIOLACAO_SEGMENTO 1
#define PRIVILEGIADA 2
#define DIVISAO_ZERO 3
#define ILEGAL 4
#define AUSENCIA_QUADRO 5
#define SYSCALL 7
#define CONSOLE 8
#define DISCO 9
#define RELOGIO 10

struct Processo {
// T2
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
    // Métricas.
    // Quando o processo morre, são colocadas na struct MetricasProcessos
    int data_criacao; // tick no qual foi criado
    int num_preempcoes;
    int num_vezes_estado[4]; // usar os defines de estados pra acessar as posições
    int tempo_total_estado[4]; // usar os defines de estados pra acessar as posições
    int tick_ultimo_estado;
    int esperando_resposta;
    int tempo_resposta_total;
    int num_respostas;
// T3
// parte 1
    int pt; // número do quadro físico onde está a tabela de páginas; -1 se não tem
    int programa; // qual programa do disco este processo executa
// parte 2
    int paginas_codigo; // tamanho do programa em páginas (vem do cabeçalho); só as usadas estão carregadas
    int faltas_pagina; // faltas de página de código atendidas para este processo
};

struct MetricasProcessos {
    int pid; // processo que a métrica referencia
    int tempo_retorno; // tempo de vida do processo
    int num_preempcoes;
    int num_vezes_estado[4]; // usar os defines pra acessar as posições
    int tempo_total_estado[4]; // usar os defines pra acessar as posições
    int tempo_medio_resposta;
    int faltas_pagina;
};

int processo_execucao = -1; // -1 significa nenhum em execução
struct Processo tabela_processos[NUM_PROCESSOS];
int next_pid = PID_INIT;
int fila_processos[NUM_PROCESSOS];
int quantum_restante = 0;

int paginas_metricas = TRUE; // pausa o relatório esperando uma tecla; desligue para execuções sem ninguém no teclado
int escalonador = ESCALONADOR_PRIO; // controla o escalonador utilizado

// métricas
int num_processos_criados = 0;
int tempo_total_exec = 0;
int tempo_total_ocioso = 0;
int contagem_interrupcoes[NUM_INTERRUPCOES];
int num_preempcoes = 0;
int num_faltas_pagina = 0; // faltas de página de código atendidas (todas as que não mataram o processo)
int num_precargas = 0; // páginas de código carregadas ANTES de serem pedidas (ver garante_continuacao)
int num_substituicoes = 0; // páginas de código retiradas da memória para dar lugar a outras
int num_falhas_memoria = 0; // vezes em que não houve quadro nem página que pudesse ser retirada

// configuração da substituição (variáveis, para os testes e os experimentos poderem trocar)
int politica_substituicao = POLITICA_SUBSTITUICAO;
int limite_inicial = LIMITE_QUADROS_USUARIO;
int relatorio_resumido = RELATORIO_RESUMIDO;

// uma linha por quadro físico: só vale para quadros que guardam uma página de CÓDIGO.
// páginas de dados e tabelas de páginas nunca são retiradas (uma falta de dado não é tratável).
int dono_codigo[MAX_QUADROS];    // entrada da tabela de processos dona da página; -1 = o quadro não guarda código
int pagina_codigo[MAX_QUADROS];  // número da página virtual de código que está no quadro
int chegada_codigo[MAX_QUADROS]; // ordem de chegada na memória (FIFO)
int idade_codigo[MAX_QUADROS];   // contador de envelhecimento, 15 bits (LRU)
int proxima_chegada = 0;
int processo_em_criacao = -1;

// Lista das páginas de código que estão na memória (quadros). O tratador do relógio chama
// envelhece_codigo() a cada tique; percorrer só as páginas que existem (e não todos os quadros) é o que
// mantém esse tratador barato: ele roda dentro do tique de TICKS_POR_FATIA instruções e, se passar disso,
// os processos de usuário quase não executam.
int codigo_lista[MAX_QUADROS];   // quadros que guardam código, em qualquer ordem
int codigo_pos[MAX_QUADROS];     // posição de cada quadro em codigo_lista
int codigo_n = 0;
int *entrada_pt[MAX_QUADROS];    // endereço da entrada da tabela de páginas do dono (para ler/zerar o bit de acesso)
int contador_envelhecimento = 0;    // entrada cujas páginas ainda não podem ser retiradas (criação em andamento)
struct MetricasProcessos historico_metricas[MAX_HISTORICO];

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
void atualiza_prio(int idx_tabela);
void so_tick(int *quadro); // trata o quantum e chama so_escalona

int inicializa_processos(int *quadro);
void encerra_processos(void);
void cpu_halt(void);

// chamadas
int kernel_cria_proc(int programa);
int kernel_mata_proc(int pid, int *quadro);
int kernel_escreve(int c, int *quadro);
int kernel_le(int *quadro);
int kernel_espera_proc(int pid, int *quadro);
void trata_excecao(int numero, int *quadro);

// auxiliares definidas em ponte.asm
int escreve_inteiro(int c); // escreve um inteiro usando a bios
int escreve_caractere(int c); // escreve um caractere usando a bios
int console_disponivel(void); // retorna o número de caracteres no console
int le_console(void); // le o primeiro caractere do console
int console_estado(void); // retorna o valor da porta de estado do console
void espera_tecla(void);
int disco_le_setor(int face, int trilha, int setor, int endereco); // lê um setor para a memória física; devolve 0 se ok
int fim_imagem(void); // primeiro endereço depois de toda a imagem do kernel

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
    struct Processo *target = &tabela_processos[idx_tabela];
    if (estado_novo == target->estado) { return; }
    int estado_antigo = target->estado;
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
    if (estado_antigo != LIVRE) {
        int delta = tempo_total_exec - target->tick_ultimo_estado;
        target->tempo_total_estado[estado_antigo] += delta;
        if (estado_antigo == PRONTO && estado_novo == EXECUCAO && tabela_processos[idx_tabela].esperando_resposta) {
            target->tempo_resposta_total += delta;
            target->num_respostas++;
            target->esperando_resposta = FALSE;
        }
    }
    if (estado_antigo == BLOQUEADO && estado_novo == PRONTO) {
        target->esperando_resposta = TRUE;
    }
    target->tick_ultimo_estado = tempo_total_exec;
    if (estado_novo != LIVRE) {
        target->num_vezes_estado[estado_novo]++;
    }
    tabela_processos[idx_tabela].estado = estado_novo;
}

// limpa o quadro anterior e monta o do processo @pid na entrada @idx_tabela
int monta_quadro_inicial(int idx_tabela, int pid, int sp, int ip) {
    if (pid < 1 || idx_tabela < 0 || idx_tabela >= NUM_PROCESSOS) { return -1; }
    tabela_processos[idx_tabela].pid = pid;
    for (int i = 0; i < TAM_QUADRO; i++) { tabela_processos[idx_tabela].quadro[i] = 0; } // limpa o quadro do processo antes de alocar um novo processo
    struct Processo *target = &tabela_processos[idx_tabela]; // cansei de escrever tabela_processos[idx_tabela]
    target->prioridade = ESCALA_PRIO/2;
    target->pid_esperado = 0;
    target->motivo_bloqueio = NENHUM;
    target->quadro[REG_SP] = sp;
    target->quadro[REG_IP] = ip;
    target->quadro[REG_SR] = SR_PAGINACAO; // usuário, paginação ligada, interrupções habilitadas
    // métricas
    target->data_criacao = tempo_total_exec;
    target->num_preempcoes = 0;
    for (int i = 0; i < 4; i++) {
        target->num_vezes_estado[i] = 0;
        target->tempo_total_estado[i] = 0;
    }
    target->tick_ultimo_estado = tempo_total_exec;
    target->esperando_resposta = FALSE;
    target->tempo_resposta_total = 0;
    target->num_respostas = 0;
    target->faltas_pagina = 0;
    muda_estado(idx_tabela, PRONTO);
    return 0;
}

// acesso à memória física por número de quadro (o kernel roda com P=0: endereço virtual = físico)
#ifndef TESTE   // nos testes (no computador) esta função é um dublê sobre uma memória simulada
int *mem_ptr(int q) {
    return (int *)(q * TAM_QUADRO_MEM);
}
#endif

// lê a página @pagina do programa @programa (face 0, trilha = número do programa, setor = página)
// para o quadro físico @q. Devolve 0 se ok.
int carrega_pagina(int programa, int pagina, int q) {
    return disco_le_setor(0, programa, pagina, q * TAM_QUADRO_MEM);
}

// a página de código que estava no quadro @q deixou de existir (retirada ou dono morto)
void esquece_codigo(int q) {
    if (dono_codigo[q] < 0) { return; }
    int pos = codigo_pos[q];
    int ultimo = codigo_lista[codigo_n - 1];
    codigo_lista[pos] = ultimo; // o último ocupa o buraco
    codigo_pos[ultimo] = pos;
    codigo_n--;
    dono_codigo[q] = -1;
}

// devolve ao gerenciador todos os quadros que a tabela de páginas do quadro @q_pt mapeia
// (código e dados) e o próprio quadro da tabela
void libera_frames_pt(int q_pt) {
    if (q_pt < primeiro_quadro_usuario || q_pt >= MAX_QUADROS) { return; }
    int *pt = mem_ptr(q_pt);
    for (int i = 0; i < PT_ENTRADAS; i++) {
        if (i == PT_DADOS_BASE + PAGINA_SO_LEITURA) { continue; } // alias do quadro da página 0 de código: não é dono
        if (pt_tipo(pt[i]) != PAG_AUSENTE) {
            int q = pt_quadro(pt[i]);
            if (i < PT_DADOS_BASE && q < MAX_QUADROS) { esquece_codigo(q); } // a página de código deixa de existir
            mem_libera(q);
        }
    }
    mem_libera(q_pt);
}

// libera tudo que o processo da entrada @idx_tabela ocupa na memória
void libera_espaco(int idx_tabela) {
    libera_frames_pt(tabela_processos[idx_tabela].pt);
    tabela_processos[idx_tabela].pt = -1;
}

// Uma instrução tem 1 palavra, ou 2 se usa o modo imediato, absoluto ou deslocamento. A CPU
// busca o opcode (e avança o ip) ANTES de buscar a segunda palavra. Se o opcode é a última palavra de
// uma página e a página seguinte não está na memória, a falta de página acontece com o ip já PASSADO
// do opcode: carregar a página e retomar nesse ip faria a CPU ler o operando como se fosse um opcode.
// Por isso, ao carregar uma página, olhamos a sua última palavra e, se ela pode ser um opcode que pede
// uma segunda palavra, carregamos também a página seguinte.
// A regra imita instrucao_requer_imediato() do simulador. Formato (2 bits altos): 00 registrador
// (MOD nos bits 5 a 3: 4 = imediato, 5 = absoluto, 6 = deslocamento), 01 especial, 10 e 11 nunca têm
// segunda palavra. O formato especial é tratado de forma conservadora (sempre "pode"): errar para
// este lado só custa uma página carregada a mais, nunca uma instrução quebrada.
int palavra_pede_extensao(int w) {
    int formato = (w >> 14) & 3;
    if (formato == 0) {
        int mod = (w >> 3) & 7;
        return mod >= 4 && mod <= 6;
    }
    return formato == 1;
}

void repl_inicializa(void) {
    for (int q = 0; q < MAX_QUADROS; q++) {
        dono_codigo[q] = -1;
        pagina_codigo[q] = 0;
        chegada_codigo[q] = 0;
        idade_codigo[q] = 0;
    }
    proxima_chegada = 0;
    processo_em_criacao = -1;
    codigo_n = 0;
    contador_envelhecimento = 0;
}

// o contador de chegada é um int de 16 bits: antes que estoure, renumera 0, 1, 2... na mesma ordem
void renormaliza_chegadas(void) {
    int n = 0;
    int ultimo = -1;
    for (;;) {
        int melhor = -1;
        for (int q = 0; q < MAX_QUADROS; q++) {
            if (dono_codigo[q] >= 0 && chegada_codigo[q] > ultimo) {
                if (melhor < 0 || chegada_codigo[q] < chegada_codigo[melhor]) { melhor = q; }
            }
        }
        if (melhor < 0) { break; }
        ultimo = chegada_codigo[melhor];
        chegada_codigo[melhor] = n;
        n++;
    }
    proxima_chegada = n;
}

// uma página de código passou a estar no quadro @q
void registra_codigo(int q, int idx_tabela, int pagina, int *pt) {
    if (proxima_chegada >= 30000) { renormaliza_chegadas(); }
    codigo_pos[q] = codigo_n;
    codigo_lista[codigo_n] = q;
    codigo_n++;
    entrada_pt[q] = &pt[pagina];
    dono_codigo[q] = idx_tabela;
    pagina_codigo[q] = pagina;
    chegada_codigo[q] = proxima_chegada;
    proxima_chegada++;
    idade_codigo[q] = 16384; // acabou de chegar: conta como recentemente usada
}

// mapeia a página de código @pagina no quadro @q. A página 0 também aparece como dado somente leitura
// em PAGINA_SO_LEITURA (o mesmo quadro): se o quadro for trocado, esse alias tem que sumir junto.
void mapeia_codigo_pagina(int *pt, int pagina, int q) {
    pt_mapeia_codigo(pt, pagina, q);
    if (pagina == 0) { pt[PT_DADOS_BASE + PAGINA_SO_LEITURA] = pt_entrada(PAG_LEITURA, q); }
}

// LRU por envelhecimento: a cada tique, desloca o contador de cada página uma casa para a direita e soma o
// bit mais alto se a página foi usada desde o último tique (bit de acesso, que a CPU liga sozinha e o SO zera).
// O contador tem 15 bits para não depender do sinal do int de 16 bits.
void envelhece_codigo(void) {
    for (int i = 0; i < codigo_n; i++) {
        int q = codigo_lista[i];
        int *entrada = entrada_pt[q];
        int acessada = (*entrada >> 13) & 1;
        idade_codigo[q] = (idade_codigo[q] >> 1) + acessada * 16384;
        if (acessada) { *entrada = *entrada - 8192; } // zera o bit de acesso
    }
}

// A página que está no quadro @q não pode ser retirada agora? Sim se a página anterior do mesmo programa
// está na memória e termina num opcode de 2 palavras: sem a seguinte, a CPU leria o operando como opcode.
int pagina_fixa(int q) {
    int pagina = pagina_codigo[q];
    if (pagina == 0) { return 0; }
    int *pt = mem_ptr(tabela_processos[dono_codigo[q]].pt);
    if (pt_tipo(pt[pagina - 1]) == PAG_AUSENTE) { return 0; }
    int *anterior = mem_ptr(pt_quadro(pt[pagina - 1]));
    return palavra_pede_extensao(anterior[TAM_QUADRO_MEM / 2 - 1]);
}

// a página do quadro @a deve ser retirada antes da do quadro @b?
int retira_antes(int a, int b) {
    if (politica_substituicao == SUBST_LRU && idade_codigo[a] != idade_codigo[b]) {
        return idade_codigo[a] < idade_codigo[b]; // a usada há mais tempo: contador menor
    }
    return chegada_codigo[a] < chegada_codigo[b]; // FIFO (e desempate do LRU): chegou antes
}

// escolhe, entre as páginas de código na memória, a que sai. Não entram: páginas de um processo ainda
// em criação, o quadro @proibido (a página cuja continuação está sendo carregada) e as páginas fixas.
// Devolve o quadro, ou -1 se não há candidata.
int escolhe_vitima(int proibido) {
    int melhor = -1;
    for (int i = 0; i < codigo_n; i++) {
        int q = codigo_lista[i];
        if (dono_codigo[q] == processo_em_criacao) { continue; }
        if (q == proibido) { continue; }
        if (pagina_fixa(q)) { continue; }
        if (melhor < 0 || retira_antes(q, melhor)) { melhor = q; }
    }
    return melhor;
}

// tira a página de código do quadro @q da memória. Ela é de tipo 1 (só leitura) e continua intacta no
// disco, então basta descartar: nunca há escrita de volta. (O enunciado prevê escrever de volta as páginas de
// tipo 3, mas o nosso desenho só retira código; dados e tabelas nunca saem.)
void desmapeia_codigo(int q) {
    int *pt = mem_ptr(tabela_processos[dono_codigo[q]].pt);
    int pagina = pagina_codigo[q];
    pt[pagina] = 0;
    if (pagina == 0) { pt[PT_DADOS_BASE + PAGINA_SO_LEITURA] = 0; }
    esquece_codigo(q);
    mem_libera(q);
    num_substituicoes++;
}

// um quadro livre (e zerado) para o que for preciso. Se não há (ou o limite foi atingido), retira páginas
// de código, uma de cada vez, até conseguir. Devolve -1 se acabarem as candidatas.
int obtem_quadro(int proibido) {
    for (;;) {
        int q = mem_aloca();
        if (q >= 0) { return q; }
        int vitima = escolhe_vitima(proibido);
        if (vitima < 0) {
            num_falhas_memoria++;
            return -1;
        }
        desmapeia_codigo(vitima); // com o limite abaixo do que já está em uso, uma só página pode não bastar
    }
}

// depois de mapear a página @pagina de código (no quadro @q) do processo @idx_tabela, carrega as páginas
// seguintes enquanto a última palavra da página anterior puder ser um opcode com segunda palavra.
// Devolve 0 se ok, -1 se faltou quadro ou o disco falhou (o que já foi mapeado fica mapeado).
int garante_continuacao(int idx_tabela, int *pt, int pagina, int q) {
    for (;;) {
        int *conteudo = mem_ptr(q);
        if (!palavra_pede_extensao(conteudo[TAM_QUADRO_MEM / 2 - 1])) { return 0; }
        pagina++;
        if (pagina >= tabela_processos[idx_tabela].paginas_codigo) { return 0; } // acabou o programa
        if (pt_tipo(pt[pagina]) != PAG_AUSENTE) { return 0; }                    // já está lá
        int ancora = q; // a página anterior não pode sair enquanto carregamos a continuação dela
        q = obtem_quadro(ancora);
        if (q < 0) { return -1; }
        if (carrega_pagina(tabela_processos[idx_tabela].programa, pagina, q) != 0) {
            mem_libera(q);
            return -1;
        }
        mapeia_codigo_pagina(pt, pagina, q);
        registra_codigo(q, idx_tabela, pagina, pt);
        num_precargas++;
    }
}

// monta o espaço de endereçamento do programa na tabela de páginas do quadro @q_pt:
//   código: SÓ a página 0 é carregada agora (ela traz o cabeçalho com o tamanho do programa). As outras
//           ficam ausentes (tipo 0) e vêm do disco quando o processo tentar executá-las: ver
//           trata_falta_codigo. O tamanho fica em paginas_codigo, na tabela de processos.
//   dados:  uma página por página de código (é onde ficam as variáveis globais, que o
//           programa lê pelo mesmo número de página virtual: páginas 0 a C-1) mais PAGINAS_PILHA páginas de
//           pilha NO TOPO do espaço virtual (páginas 127, 126...); entre as duas regiões nada é mapeado; todas já
//           alocadas, como no T3 parte I (falta de dados não é tratável: a CPU não guarda o endereço)
//           e a página 0 do código, repetida como dado somente leitura em PAGINA_SO_LEITURA
// devolve o sp inicial (topo da pilha) ou -1 se faltou memória ou o programa é inválido.
// Em caso de erro, o que já foi alocado fica mapeado na tabela e quem chamou libera.
int monta_espaco(int programa, int q_pt, int idx_tabela) {
    int *pt = mem_ptr(q_pt);
    pt_limpa(pt);
    int q = obtem_quadro(-1);
    if (q < 0) { return -1; }
    mapeia_codigo_pagina(pt, 0, q);
    if (carrega_pagina(programa, 0, q) != 0) { return -1; }
    int *cabecalho = mem_ptr(q);
    int tamanho = cabecalho[0]; // primeira palavra do módulo: tamanho em bytes
    if (tamanho <= IP_INICIAL) { return -1; }
    int paginas = (tamanho + TAM_QUADRO_MEM - 1) / TAM_QUADRO_MEM;
    if (paginas > PAGINAS_POR_TRILHA) { return -1; }
    tabela_processos[idx_tabela].paginas_codigo = paginas;
    registra_codigo(q, idx_tabela, 0, pt);
    if (garante_continuacao(idx_tabela, pt, 0, q) != 0) { return -1; }
    for (int i = 0; i < paginas; i++) { // dados: onde ficam as globais
        q = obtem_quadro(-1);
        if (q < 0) { return -1; }
        pt_mapeia_dados(pt, i, q);
    }
    for (int i = 0; i < PAGINAS_PILHA; i++) { // pilha: no topo do espaço virtual, de cima para baixo
        q = obtem_quadro(-1);
        if (q < 0) { return -1; }
        pt_mapeia_dados(pt, PAGINA_TOPO - i, q);
    }
    // (o alias da página 0 como dado somente leitura foi mapeado junto com a página: mapeia_codigo_pagina)
    return SP_INICIAL;
}

// cria um processo que executa o programa de número @programa (PROG_<NOME>, programas.h)
// retorna o pid do processo criado em sucesso
// retorna -1 em caso de falha
int kernel_cria_proc(int programa) {
    contagem_interrupcoes[SYSCALL]++;
    if (programa < 0 || programa >= NUM_PROGRAMAS) { return -1; }
    int idx_tabela = idx_livre_tabela();
    if (idx_tabela < 0) { return -1; }
    if (next_pid < 1) { return -1; }
    // enquanto o processo é montado, as páginas de código dele não podem ser escolhidas como vítimas
    processo_em_criacao = idx_tabela;
    tabela_processos[idx_tabela].programa = programa; // garante_continuacao lê este campo durante a montagem
    int q_pt = obtem_quadro(-1); // a própria tabela de páginas ocupa um quadro (256 entradas de 2 bytes)
    if (q_pt < 0) {
        processo_em_criacao = -1;
        return -1;
    }
    int sp_inicial = monta_espaco(programa, q_pt, idx_tabela);
    if (sp_inicial < 0) {
        libera_frames_pt(q_pt);
        processo_em_criacao = -1;
        return -1;
    }
    int pid = pid_gen();
    if (monta_quadro_inicial(idx_tabela, pid, sp_inicial, IP_INICIAL) < 0) {
        libera_frames_pt(q_pt);
        processo_em_criacao = -1;
        return -1;
    }
    tabela_processos[idx_tabela].quadro[REG_PT] = q_pt * TAM_QUADRO_MEM;
    tabela_processos[idx_tabela].pt = q_pt;
    num_processos_criados++;
    processo_em_criacao = -1;
    return pid;
}

// marca uma entrada da tabela de processos como livre
int libera_entrada(int idx_morto) {
    muda_estado(idx_morto, LIVRE);
    int pid_morto = tabela_processos[idx_morto].pid;
    if (pid_morto > 0 && pid_morto <= MAX_HISTORICO) {
        struct Processo *p = &tabela_processos[idx_morto];
        struct MetricasProcessos *m = &historico_metricas[pid_morto-1];
        m->pid = p->pid;
        m->tempo_retorno = tempo_total_exec - p->data_criacao;
        m->num_preempcoes = p->num_preempcoes;
        m->faltas_pagina = p->faltas_pagina;
        for (int i = 0; i < 4; i++) {
            m->num_vezes_estado[i] = p->num_vezes_estado[i];
            m->tempo_total_estado[i] = p->tempo_total_estado[i];
        }
        if (p->num_respostas > 0) {
            m->tempo_medio_resposta = p->tempo_resposta_total/p->num_respostas;
        } else {
            m->tempo_medio_resposta = 0;
        }
    }
    tabela_processos[idx_morto].pid = 0;
    return pid_morto;
}

void limpa_metricas() {
    num_processos_criados = 0;
    tempo_total_exec = 0;
    tempo_total_ocioso = 0;
    for (int i = 0; i < 16; i++) {
        contagem_interrupcoes[i] = 0;
    }
    num_preempcoes = 0;
    num_faltas_pagina = 0;
    num_precargas = 0;
    num_substituicoes = 0;
    num_falhas_memoria = 0;
    // zera o histórico de processos
    for (int i = 0; i < MAX_HISTORICO; i++) {
        historico_metricas[i].pid = 0;
        historico_metricas[i].tempo_retorno = 0;
        historico_metricas[i].num_preempcoes = 0;
        for (int j = 0; j < 4; j++) {
            historico_metricas[i].num_vezes_estado[j] = 0;
            historico_metricas[i].tempo_total_estado[j] = 0;
        }
        historico_metricas[i].tempo_medio_resposta = 0;
        historico_metricas[i].faltas_pagina = 0;
    }
}

// quando um processo faz a chamada de matar o processo nele mesmo
int proc_morre(int *quadro) {
    int idx_morto = processo_execucao;
    processo_execucao = -1;
    libera_espaco(idx_morto);
    libera_entrada(idx_morto);
    so_escalona(quadro);
    return quadro[0];
}

// quando um processo faz a chamada de matar processo em um outro
int proc_mata(int pid) {
    int idx_morto = idx_por_pid(pid);
    if (idx_morto < 0) { return -1; }
    libera_espaco(idx_morto);
    int pid_morto = libera_entrada(idx_morto);
    return pid_morto;
}

// TODO: cuidar a parte de encerrar o sistema quando ocorrer exceção
int kernel_mata_proc(int pid, int *quadro) {
    contagem_interrupcoes[SYSCALL]++;
    // mata_proc(0): o processo se mata (ele não sabe o próprio pid: os dados dele são só dele)
    if (pid == 0 && processo_execucao >= 0) { pid = tabela_processos[processo_execucao].pid; }
    if (pid < 1) { return -1; }
    if (idx_por_pid(pid) == -1) { return -1; }
    if (pid == PID_INIT) { encerra_processos(); return PID_INIT; } // encerra a execução se tentar matar o init
    int ret = 0;
    acorda_esperando(pid);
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
    tempo_total_exec++;
    contagem_interrupcoes[RELOGIO]++;
    if (politica_substituicao == SUBST_LRU) {
        contador_envelhecimento++;
        if (contador_envelhecimento >= PERIODO_ENVELHECIMENTO) {
            contador_envelhecimento = 0;
            envelhece_codigo();
        }
    }
    if (processo_execucao < 0) { tempo_total_ocioso++; }
    if (processo_execucao >= 0 && tabela_processos[processo_execucao].estado == EXECUCAO) {
        quantum_restante--;
        if (quantum_restante <= 0) {
            // os tratamentos de pendencias são chamados em so_escalona, mas
            // estão sendo chamados aqui também para que os processos que já
            // poderiam estar prontos entrem na fila antes do atual que zerou o quantum
            trata_pendencias_escrita();
            trata_pendencias_leitura();
            num_preempcoes++;
            tabela_processos[processo_execucao].num_preempcoes++;
            muda_estado(processo_execucao, PRONTO);
            atualiza_prio(processo_execucao);
        }
    }
    so_escalona(quadro);
}

// Falta de página (interrupção 5) de um processo: devolve 1 se foi uma falta de CÓDIGO legítima, já
// resolvida (a página foi lida do disco e mapeada: a execução retoma na mesma instrução), ou 0 se o
// processo fez um acesso ilegal (ou não há como atendê-lo) e precisa morrer.
// A CPU não guarda o endereço que faltou. O ip salvo permite distinguir:
//   - página de código do ip JÁ mapeada: a busca da instrução funcionou, então o que faltou foi um
//     DADO. Todos os dados estão mapeados desde a criação, então é um acesso ilegal.
//   - página de código do ip ausente: foi a busca da instrução e o endereço da falta é o próprio ip.
//     Legítima se a página existe no programa; ilegal se está além do tamanho dele.
// Limitação: uma instrução de dado que é a última da sua página, com a página seguinte ainda não
// carregada, deixa no quadro um ip na página seguinte e é confundida com falta de código.
int trata_falta_codigo(int *quadro) {
    int idx = processo_execucao;
    int pagina = (quadro[REG_IP] >> 9) & 127; // 7 bits altos do endereço (o ip pode estar "negativo")
    int *pt = mem_ptr(tabela_processos[idx].pt);
    if (pt_tipo(pt[pagina]) != PAG_AUSENTE) { return 0; }
    if (pagina >= tabela_processos[idx].paginas_codigo) { return 0; }
    int q = obtem_quadro(-1); // se não há quadro livre, outra página de código sai (FIFO ou LRU)
    if (q < 0) { return 0; }
    if (carrega_pagina(tabela_processos[idx].programa, pagina, q) != 0) {
        mem_libera(q);
        return 0;
    }
    mapeia_codigo_pagina(pt, pagina, q);
    registra_codigo(q, idx, pagina, pt);
    tabela_processos[idx].faltas_pagina++;
    num_faltas_pagina++;
    if (garante_continuacao(idx, pt, pagina, q) != 0) { return 0; }
    return 1;
}

// interrupções de erro da CPU (1 a 5: violação de segmento, instrução privilegiada, divisão por zero,
// instrução ilegal, falta de página). Vêm de um processo de usuário: o kernel roda sem paginação e
// sem interrupções. O processo é terminado e o sistema continua; se for o init, o sistema encerra.
// No quadro, o ip salvo é o da instrução que falhou (falta de código) ou o da seguinte (falta de dados).
void trata_excecao(int numero, int *quadro) {
    contagem_interrupcoes[numero]++;
    if (processo_execucao < 0) { // não há processo de usuário: foi um erro do próprio kernel
        kernel_puts("EXCECAO no kernel: ");
        escreve_inteiro(numero);
        escreve_caractere('\n');
        cpu_halt();
        return;
    }
    // falta de código legítima: carrega a página e retoma o processo, sem diagnóstico
    if (numero == AUSENCIA_QUADRO && trata_falta_codigo(quadro)) { return; }
    int pid = tabela_processos[processo_execucao].pid;
    kernel_puts("\nEXCECAO ");
    escreve_inteiro(numero);
    kernel_puts(" no processo ");
    escreve_inteiro(pid);
    kernel_puts(" ip=");
    escreve_inteiro(quadro[REG_IP]);
    escreve_caractere('\n');
    if (pid == PID_INIT) { encerra_processos(); return; }
    acorda_esperando(pid);
    proc_morre(quadro);
}

int inicializa_processos(int *quadro) {
    // a memória não é zerada no reinício: tudo que o boot anterior deixou nos quadros é lixo
    mem_inicializa((fim_imagem() + TAM_QUADRO_MEM - 1) / TAM_QUADRO_MEM);
    limite_quadros = limite_inicial;
    if (limite_quadros > mem_total_usuario()) { limite_quadros = mem_total_usuario(); } // 128 = "sem limite"
    repl_inicializa();
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        tabela_processos[i].pt = -1;
        libera_entrada(i);
    }
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        fila_processos[i] = -1;
    }
    next_pid = PID_INIT;
    processo_execucao = -1;
    quantum_restante = 0;
    limpa_metricas();
    contagem_interrupcoes[BOOT] = 1;
    int pid = kernel_cria_proc(PROG_INIT);
    if (pid != PID_INIT) { return -1; }
    so_escalona(quadro);
    return 0;
}

// o console do simulador mostra no máximo 5 linhas: cada "página" do relatório tem até 4 linhas e a pausa
void pausa_relatorio(char *mensagem) {
    if (paginas_metricas) {
        kernel_puts(mensagem);
        espera_tecla();
        escreve_caractere('\n');
    }
}

// versão para os experimentos: tudo que o relatório de FIFO x LRU precisa, numa tela só (até 5 linhas)
//   EXP <política> lim=<limite> t=<ticks> falt=<faltas> prec=<precargas> subst=<substituições> fmem=<falhas de memória>
//   P<pid> r=<retorno em ticks> f=<faltas> s=<vezes em que perdeu uma página>   (uma linha por processo, até 3)
//   Fim do S.O.
void print_resumo_experimento(void) {
    kernel_puts("EXP ");
    if (politica_substituicao == SUBST_LRU) { kernel_puts("LRU"); } else { kernel_puts("FIFO"); }
    kernel_puts(" lim=");
    escreve_inteiro(limite_quadros);
    kernel_puts(" t=");
    escreve_inteiro(tempo_total_exec);
    kernel_puts(" falt=");
    escreve_inteiro(num_faltas_pagina);
    kernel_puts(" prec=");
    escreve_inteiro(num_precargas);
    kernel_puts(" subst=");
    escreve_inteiro(num_substituicoes);
    kernel_puts(" fmem=");
    escreve_inteiro(num_falhas_memoria);
    escreve_caractere('\n');
    int linhas = 0;
    for (int i = 0; i < MAX_HISTORICO; i++) {
        if (historico_metricas[i].pid <= 0) { continue; }
        if (linhas >= 3) { break; } // o console só mostra 5 linhas
        kernel_puts("P");
        escreve_inteiro(historico_metricas[i].pid);
        kernel_puts(" r=");
        escreve_inteiro(historico_metricas[i].tempo_retorno);
        kernel_puts(" f=");
        escreve_inteiro(historico_metricas[i].faltas_pagina);
        escreve_caractere('\n');
        linhas++;
    }
}

void print_metricas(void) {
    if (relatorio_resumido) {
        print_resumo_experimento();
        return;
    }
    int processos_por_pagina = 4; // o máximo que cabe no console é 5
    // Página 1: 4 linhas (título, processos, tempos, interrupções) + pausa
    kernel_puts("=== METRICAS DO S.O. ===\n");

    kernel_puts("Processos criados: ");
    escreve_inteiro(num_processos_criados);
    kernel_puts("  |  Preempcoes: ");
    escreve_inteiro(num_preempcoes);
    escreve_caractere('\n');

    kernel_puts("Tempo execucao (ticks): ");
    escreve_inteiro(tempo_total_exec);
    kernel_puts("  |  Tempo ocioso: ");
    escreve_inteiro(tempo_total_ocioso);
    escreve_caractere('\n');

    kernel_puts("Interrupcoes -> Boot:");
    escreve_inteiro(contagem_interrupcoes[BOOT]);
    kernel_puts(" Sys:");
    escreve_inteiro(contagem_interrupcoes[SYSCALL]);
    kernel_puts(" Con:");
    escreve_inteiro(contagem_interrupcoes[CONSOLE]);
    kernel_puts(" Dsk:");
    escreve_inteiro(contagem_interrupcoes[DISCO]);
    kernel_puts(" Rel:");
    escreve_inteiro(contagem_interrupcoes[RELOGIO]);
    escreve_caractere('\n');
    pausa_relatorio("-- Pressione E+<Enter> para continuar --");

    // Página 2: 3 linhas (exceções, memória, páginas) + pausa
    kernel_puts("Excecoes -> Seg:");
    escreve_inteiro(contagem_interrupcoes[VIOLACAO_SEGMENTO]);
    kernel_puts(" Priv:");
    escreve_inteiro(contagem_interrupcoes[PRIVILEGIADA]);
    kernel_puts(" Div0:");
    escreve_inteiro(contagem_interrupcoes[DIVISAO_ZERO]);
    kernel_puts(" Ileg:");
    escreve_inteiro(contagem_interrupcoes[ILEGAL]);
    kernel_puts(" Pag:");
    escreve_inteiro(contagem_interrupcoes[AUSENCIA_QUADRO]);
    escreve_caractere('\n');

    // se nada vazou, os quadros livres aqui são todos os de usuário (os processos já foram liberados)
    kernel_puts("Memoria -> Quadros livres:");
    escreve_inteiro(mem_livres());
    kernel_puts(" de ");
    escreve_inteiro(mem_total_usuario());
    kernel_puts(" | Limite:");
    escreve_inteiro(limite_quadros);
    kernel_puts(" | Politica:");
    if (politica_substituicao == SUBST_LRU) { kernel_puts("LRU"); } else { kernel_puts("FIFO"); }
    escreve_caractere('\n');

    kernel_puts("Paginas -> Faltas:");
    escreve_inteiro(num_faltas_pagina);
    kernel_puts(" Precargas:");
    escreve_inteiro(num_precargas);
    kernel_puts(" Substituicoes:");
    escreve_inteiro(num_substituicoes);
    kernel_puts(" Falhas de memoria:");
    escreve_inteiro(num_falhas_memoria);
    escreve_caractere('\n');

    pausa_relatorio("-- Pressione E+<Enter> para ver processos --");

    // Etapa 2: Métricas por processo (até 4 por tela + 1 linha de rodapé)
    int total_procs = 0;
    for (int i = 0; i < MAX_HISTORICO; i++) {
        if (historico_metricas[i].pid > 0) {
            total_procs++;
        }
    }

    int impressos = 0;
    int na_pagina = 0;
    for (int i = 0; i < MAX_HISTORICO; i++) {
        if (historico_metricas[i].pid <= 0) { continue; }
        struct MetricasProcessos *m = &historico_metricas[i];

        kernel_puts("PID ");
        escreve_inteiro(m->pid);
        kernel_puts(" | Retorno:");
        escreve_inteiro(m->tempo_retorno);
        kernel_puts(" | Preemp:");
        escreve_inteiro(m->num_preempcoes);
        // Reposta média de um processo que nunca bloqueou e
        // de um que escalonou direto serão 0
        kernel_puts(" | Resp.Med:");
        escreve_inteiro(m->tempo_medio_resposta);
        kernel_puts(" | Vezes(P/E/B):");
        escreve_inteiro(m->num_vezes_estado[PRONTO]);
        escreve_caractere('/');
        escreve_inteiro(m->num_vezes_estado[EXECUCAO]);
        escreve_caractere('/');
        escreve_inteiro(m->num_vezes_estado[BLOQUEADO]);
        kernel_puts(" | Tempo(P/E/B):");
        escreve_inteiro(m->tempo_total_estado[PRONTO]);
        escreve_caractere('/');
        escreve_inteiro(m->tempo_total_estado[EXECUCAO]);
        escreve_caractere('/');
        escreve_inteiro(m->tempo_total_estado[BLOQUEADO]);
        kernel_puts(" | Faltas:");
        escreve_inteiro(m->faltas_pagina);
        escreve_caractere('\n');

        impressos++;
        na_pagina++;

        if (paginas_metricas) {
            if ((na_pagina == processos_por_pagina || na_pagina >= 5) && impressos < total_procs) {
                kernel_puts("-- Mais processos: E+<Enter> para continuar --");
                espera_tecla();
                escreve_caractere('\n');
                na_pagina = 0;
            }
        }
    }

    kernel_puts("=== Fim do S.O. (fim da lista de processos) ===");
}

// mata todos os processos e para a cpu
void encerra_processos(void) {
    for (int i = 0; i < NUM_PROCESSOS; i++) {
        if (tabela_processos[i].estado != LIVRE) {
            libera_espaco(i);
            libera_entrada(i);
        }
    }
    print_metricas();
    cpu_halt();
}

int kernel_escreve(int c, int *quadro) {
    contagem_interrupcoes[SYSCALL]++;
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
    contagem_interrupcoes[SYSCALL]++;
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
    contagem_interrupcoes[SYSCALL]++;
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