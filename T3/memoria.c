#define TAM_QUADRO_MEM    512   // bytes por quadro físico (fixo no hardware)
#define MAX_QUADROS       104   // quadros que o gerenciador conhece: 0 a 103 = endereços 0 a 0xCFFF
#define PT_ENTRADAS       256   // entradas de uma tabela de páginas (0-127 código, 128-255 dados)
#define PT_DADOS_BASE     128

// tipo da entrada (bits 15-14)
#define PAG_AUSENTE       0
#define PAG_LEITURA       1
#define PAG_ESCRITA_LIMPA 2
#define PAG_ESCRITA_MOD   3

// dois limites de MAX_QUADROS.
//  1. O disco recebe o endereço de destino por duas portas de 8 bits: só alcança 64 KB (quadros 0 a 127).
//  2. A BIOS usa duas pilhas que não fazem parte da imagem: pilha_nucleo = 0xE000 e pilha_sistema = 0xF000.
//     Ambas crescem para baixo, então os quadros logo abaixo delas NÃO podem ser entregues a processos.

int quadro_ocupado[MAX_QUADROS];   // 1 = ocupado (kernel ou processo), 0 = livre
int primeiro_quadro_usuario = 0;   // quadros abaixo deste são do kernel e nunca são entregues
int limite_quadros = MAX_QUADROS;  // máximo de quadros de usuário alocados ao mesmo tempo (parte III)
int quadros_alocados = 0;          // quadros de usuário atualmente alocados

// implementada pelo kernel: endereço físico do quadro q, como ponteiro
int *mem_ptr(int q);

// zera os 512 bytes do quadro q
void mem_zera_quadro(int q) {
    int *p = mem_ptr(q);
    for (int i = 0; i < TAM_QUADRO_MEM / 2; i++) { p[i] = 0; }
}

// primeiro_livre = primeiro quadro depois da imagem do kernel
void mem_inicializa(int primeiro_livre) {
    if (primeiro_livre < 0) { primeiro_livre = 0; }
    if (primeiro_livre > MAX_QUADROS) { primeiro_livre = MAX_QUADROS; }
    for (int i = 0; i < MAX_QUADROS; i++) {
        if (i < primeiro_livre) { quadro_ocupado[i] = 1; } else { quadro_ocupado[i] = 0; }
    }
    primeiro_quadro_usuario = primeiro_livre;
    limite_quadros = MAX_QUADROS;
    quadros_alocados = 0;
}

// devolve o número de um quadro livre, já zerado, ou -1 se não há (ou se o limite foi atingido)
int mem_aloca(void) {
    if (quadros_alocados >= limite_quadros) { return -1; }
    for (int i = primeiro_quadro_usuario; i < MAX_QUADROS; i++) {
        if (quadro_ocupado[i] == 0) {
            quadro_ocupado[i] = 1;
            quadros_alocados++;
            mem_zera_quadro(i);
            return i;
        }
    }
    return -1;
}

// devolve 0 em sucesso, -1 se o quadro é inválido, do kernel ou já estava livre
int mem_libera(int q) {
    if (q < primeiro_quadro_usuario || q >= MAX_QUADROS) { return -1; }
    if (quadro_ocupado[q] == 0) { return -1; }
    quadro_ocupado[q] = 0;
    quadros_alocados--;
    return 0;
}

// quantos quadros de usuário existem no total e quantos estão livres (sem considerar o limite artificial)
int mem_total_usuario(void) { return MAX_QUADROS - primeiro_quadro_usuario; }

int mem_livres(void) {
    int livres = 0;
    for (int i = primeiro_quadro_usuario; i < MAX_QUADROS; i++) {
        if (quadro_ocupado[i] == 0) { livres++; }
    }
    return livres;
}

// quantos quadros ainda podem ser alocados agora (respeitando o limite)
int mem_disponiveis(void) {
    int livres = 0;
    for (int i = primeiro_quadro_usuario; i < MAX_QUADROS; i++) {
        if (quadro_ocupado[i] == 0) { livres++; }
    }
    int folga = limite_quadros - quadros_alocados;
    if (folga < 0) { folga = 0; }
    if (folga < livres) { return folga; }
    return livres;
}

// ---------- entradas da tabela de páginas: (tipo << 14) | (acesso << 13) | quadro ----------

int pt_entrada(int tipo, int quadro) { return (tipo << 14) | (quadro & 0x1FFF); }
int pt_tipo(int entrada)   { return (entrada >> 14) & 3; }
int pt_quadro(int entrada) { return entrada & 0x1FFF; }

void pt_limpa(int *pt) {
    for (int i = 0; i < PT_ENTRADAS; i++) { pt[i] = 0; }
}

// página de código (somente leitura)
void pt_mapeia_codigo(int *pt, int pagina, int quadro) {
    pt[pagina] = pt_entrada(PAG_LEITURA, quadro);
}

// página de dados (leitura/escrita)
void pt_mapeia_dados(int *pt, int pagina, int quadro) {
    pt[PT_DADOS_BASE + pagina] = pt_entrada(PAG_ESCRITA_MOD, quadro);
}

void pt_desmapeia(int *pt, int indice) {
    pt[indice] = 0;
}