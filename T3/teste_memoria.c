// teste_memoria.c -- testes no computador de memoria.c (T3). Compilar com:
//   gcc -g -std=gnu11 -Wall -fsanitize=address,undefined -o tm teste_memoria.c && ./tm
#include <stdio.h>
#include <string.h>
#include "memoria.c"

static int total = 0, falhas = 0;
#define CHECK(c) do { total++; if (!(c)) { falhas++; printf("  FALHOU (linha %d): %s\n", __LINE__, #c); } } while (0)

/* memória física simulada: um quadro = 256 palavras */
static int mem_sim[MAX_QUADROS][TAM_QUADRO_MEM / 2];
int *mem_ptr(int q) { return mem_sim[q]; }

static int sujos(int q) {   /* quantas palavras do quadro q não são zero */
    int n = 0;
    for (int i = 0; i < TAM_QUADRO_MEM / 2; i++) if (mem_sim[q][i] != 0) n++;
    return n;
}

static void reset(int primeiro) {
    memset(mem_sim, 0x5A, sizeof mem_sim);       /* lixo em toda a memória: o gerenciador tem que zerar */
    mem_inicializa(primeiro);
}

static void t_inicializa(void) {
    printf("[mem_inicializa]\n");
    reset(10);
    for (int i = 0; i < 10; i++) CHECK(quadro_ocupado[i] == 1);
    for (int i = 10; i < MAX_QUADROS; i++) CHECK(quadro_ocupado[i] == 0);
    CHECK(quadros_alocados == 0 && primeiro_quadro_usuario == 10);
    CHECK(mem_disponiveis() == MAX_QUADROS - 10);
    reset(-5);  CHECK(primeiro_quadro_usuario == 0);               /* valores absurdos são limitados */
    reset(9999); CHECK(primeiro_quadro_usuario == MAX_QUADROS && mem_aloca() == -1);
}

static void t_aloca_libera(void) {
    printf("[mem_aloca / mem_libera]\n");
    reset(10);
    CHECK(mem_aloca() == 10);
    CHECK(mem_aloca() == 11);
    CHECK(mem_aloca() == 12);
    CHECK(quadros_alocados == 3);
    CHECK(sujos(10) == 0 && sujos(11) == 0 && sujos(12) == 0);                /* quadro novo sai zerado */
    CHECK(sujos(13) == TAM_QUADRO_MEM / 2);                                   /* e só os alocados */
    CHECK(mem_libera(11) == 0);
    CHECK(quadro_ocupado[11] == 0 && quadros_alocados == 2);
    mem_sim[11][7] = 1234;                                                    /* o dono antigo deixou lixo */
    CHECK(mem_aloca() == 11);                                                 /* reaproveita o menor livre */
    CHECK(sujos(11) == 0);                                                    /* e zera de novo */
    CHECK(mem_libera(11) == 0);
    CHECK(mem_libera(11) == -1);                                              /* liberar duas vezes */
    CHECK(mem_libera(3) == -1);                                               /* quadro do kernel */
    CHECK(mem_libera(-1) == -1);
    CHECK(mem_libera(MAX_QUADROS) == -1);
    CHECK(quadro_ocupado[3] == 1 && quadros_alocados == 2);                   /* nada disso mexeu no estado */
}

static void t_esgota(void) {
    printf("[esgotar os quadros]\n");
    reset(10);
    for (int i = 0; i < MAX_QUADROS - 10; i++) CHECK(mem_aloca() == 10 + i);
    CHECK(mem_aloca() == -1);
    CHECK(mem_disponiveis() == 0);
    CHECK(mem_libera(50) == 0);
    CHECK(mem_disponiveis() == 1);
    CHECK(mem_aloca() == 50);
    CHECK(mem_aloca() == -1);
}

static void t_limite(void) {
    printf("[limite artificial de quadros (parte III)]\n");
    reset(10);
    limite_quadros = 3;
    CHECK(mem_disponiveis() == 3);
    CHECK(mem_aloca() == 10 && mem_aloca() == 11 && mem_aloca() == 12);
    CHECK(mem_aloca() == -1);                                  /* há quadros livres, mas o limite foi atingido */
    CHECK(mem_disponiveis() == 0);
    CHECK(mem_libera(11) == 0);
    CHECK(mem_disponiveis() == 1);
    CHECK(mem_aloca() == 11);
    limite_quadros = 1;                                        /* baixar o limite com quadros já alocados */
    CHECK(mem_disponiveis() == 0 && mem_aloca() == -1);
    mem_inicializa(10);
    CHECK(limite_quadros == MAX_QUADROS);                       /* o reinício restaura o padrão */
}

static void t_contagens(void) {
    printf("[mem_livres e mem_total_usuario]\n");
    reset(10);
    CHECK(mem_total_usuario() == MAX_QUADROS - 10);
    CHECK(mem_livres() == MAX_QUADROS - 10);
    int a = mem_aloca(), b = mem_aloca();
    CHECK(mem_livres() == MAX_QUADROS - 12 && mem_total_usuario() == MAX_QUADROS - 10);
    limite_quadros = 1;                                   /* o limite artificial não muda o que está livre */
    CHECK(mem_livres() == MAX_QUADROS - 12 && mem_disponiveis() == 0);
    limite_quadros = MAX_QUADROS;
    mem_libera(a); mem_libera(b);
    CHECK(mem_livres() == mem_total_usuario());           /* o que o relatório usa para provar que nada vazou */
}

static void t_reinicio(void) {
    printf("[reinício: nada do boot anterior sobra]\n");
    reset(10);
    for (int i = 0; i < 20; i++) mem_aloca();
    limite_quadros = 5;
    mem_inicializa(12);
    CHECK(quadros_alocados == 0 && limite_quadros == MAX_QUADROS);
    CHECK(mem_aloca() == 12);
}

static void t_entradas(void) {
    printf("[entradas da tabela de páginas]\n");
    CHECK((pt_entrada(PAG_LEITURA, 5) & 0xFFFF) == 0x4005);
    CHECK((pt_entrada(PAG_ESCRITA_LIMPA, 5) & 0xFFFF) == 0x8005);
    CHECK((pt_entrada(PAG_ESCRITA_MOD, 7) & 0xFFFF) == 0xC007);
    CHECK(pt_entrada(PAG_AUSENTE, 0) == 0);
    for (int t = 0; t < 4; t++) {
        int quadros[] = { 0, 1, 127, 128, 2047, 8191 };
        for (int k = 0; k < 6; k++) {
            int e = pt_entrada(t, quadros[k]);
            CHECK(pt_tipo(e) == t);
            CHECK(pt_quadro(e) == quadros[k]);
        }
    }
    /* o mcc tem int de 16 bits: a mesma entrada, vista como inteiro negativo, decodifica igual */
    short e16 = (short)pt_entrada(PAG_ESCRITA_MOD, 100);
    CHECK(e16 < 0 && pt_tipo(e16) == 3 && pt_quadro(e16) == 100);
}

static void t_tabela(void) {
    printf("[tabela de páginas]\n");
    int pt[PT_ENTRADAS];
    for (int i = 0; i < PT_ENTRADAS; i++) pt[i] = 0x7777;
    pt_limpa(pt);
    for (int i = 0; i < PT_ENTRADAS; i++) CHECK(pt[i] == 0);

    pt_mapeia_codigo(pt, 0, 20);
    pt_mapeia_codigo(pt, 1, 21);
    pt_mapeia_dados(pt, 0, 30);
    pt_mapeia_dados(pt, 2, 31);
    CHECK(pt_tipo(pt[0]) == PAG_LEITURA && pt_quadro(pt[0]) == 20);
    CHECK(pt_tipo(pt[1]) == PAG_LEITURA && pt_quadro(pt[1]) == 21);
    CHECK(pt_tipo(pt[PT_DADOS_BASE + 0]) == PAG_ESCRITA_MOD && pt_quadro(pt[PT_DADOS_BASE + 0]) == 30);
    CHECK(pt_tipo(pt[PT_DADOS_BASE + 2]) == PAG_ESCRITA_MOD && pt_quadro(pt[PT_DADOS_BASE + 2]) == 31);
    CHECK(pt[2] == 0 && pt[PT_DADOS_BASE + 1] == 0 && pt[255] == 0);        /* o resto continua ausente */
    pt_desmapeia(pt, 1);
    CHECK(pt[1] == 0);
}

int main(void) {
    t_inicializa(); t_contagens(); t_aloca_libera(); t_esgota(); t_limite(); t_reinicio(); t_entradas(); t_tabela();
    printf("\n%d verificacoes, %d falha(s)\n", total, falhas);
    return falhas ? 1 : 0;
}