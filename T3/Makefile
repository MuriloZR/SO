# Makefile do T3 -- kernel paginado + programas de usuario isolados, carregados do disco
#
# Estrutura (a partir da pasta onde este Makefile esta):
#   kernel.c ponte.asm fim.asm memoria.c *.h   o SO (fim.asm tem que ser o ULTIMO a ser montado)
#   programas.h                                numero de cada programa (igual a ordem de PROGRAMAS, abaixo)
#   crt0.asm ulib.asm                          entrada e chamadas de sistema de CADA programa
#   programas/<nome>.c                         um programa por arquivo, cada um com void init(void)
#   build/                                     tudo que e gerado
#
# Fluxo:
#   programas/X.c -> mcc -> X.asm
#   crt0.asm + X.asm + ulib.asm -> montador (SOZINHOS, sem .org) -> X.mob -> mob2bin -> X.bin
#   cada X.bin ocupa uma trilha inteira (18 setores); o programa de numero k fica na trilha k
#   BIOS + ponte + kernel + fim -> montador -> build/so.mob
#
# Uso:
#   make            monta o SO (build/so.mob) e o disco (build/disco.img)
#   make run        roda o SO no simulador com o disco
#   make tamanhos   mostra quantos bytes/paginas cada programa ocupa (para a tabela do kernel)
#   make ids        mostra o numero de cada programa (tem que bater com programas.h)
#   make test       testes no computador (gcc)
#   make clean      apaga build/

CC        = ../compilador_c/bin/mcc
MONTADOR  = ../simulador_completo/bin/montador
SIMULADOR = ../simulador_completo/bin/simulador
MOB2BIN   = ../simulador_completo/bin/mob2bin
BIOS      = ../bios_mancha/src/bios.asm

# a ordem desta lista e o numero de cada programa (0, 1, 2, ...) = a trilha no disco
PROGRAMAS = init contador segfault escrita_codigo grande localidade pilha_funda pilha_estouro

INC       = .
PROG_DIR  = programas
OUT       = build
TAM_TRILHA = 9216            # 18 setores de 512 bytes: um programa por trilha

HEADERS    = $(wildcard *.h)
PROG_ASM   = $(addprefix $(OUT)/$(PROG_DIR)/,$(addsuffix .asm,$(PROGRAMAS)))
PROG_BINS  = $(addprefix $(OUT)/$(PROG_DIR)/,$(addsuffix .bin,$(PROGRAMAS)))
KERNEL_ASM = $(OUT)/kernel.asm
SO_MOB     = $(OUT)/so.mob
DISCO      = $(OUT)/disco.img

all: $(SO_MOB) $(DISCO)

# ---- .c -> .asm (kernel e programas). Editar um .h recompila tudo. ----
$(OUT)/%.asm: %.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) -I$(INC) $< -o $@

$(KERNEL_ASM): memoria.c

# ---- cada programa e montado SOZINHO (sem BIOS, sem .org: endereco 0 = endereco virtual 0) ----
# ordem importa: crt0 primeiro (so assim _inicio fica no endereco 0), ulib por ultimo
$(OUT)/$(PROG_DIR)/%.mob: crt0.asm $(OUT)/$(PROG_DIR)/%.asm ulib.asm
	$(MONTADOR) crt0.asm $(OUT)/$(PROG_DIR)/$*.asm ulib.asm -o $@

# o mob2bin completa com zeros ate o tamanho pedido: uma trilha por programa
$(OUT)/$(PROG_DIR)/%.bin: $(OUT)/$(PROG_DIR)/%.mob
	$(MOB2BIN) $< $(TAM_TRILHA) $@

# disco: os programas lado a lado, na ordem de PROGRAMAS
$(DISCO): $(PROG_BINS)
	cat $(PROG_BINS) > $@

# ---- o SO: BIOS (traz o vetor de interrupcoes) primeiro; fim.asm por ultimo ----
$(SO_MOB): $(BIOS) ponte.asm $(KERNEL_ASM) fim.asm
	$(MONTADOR) $(BIOS) ponte.asm $(KERNEL_ASM) fim.asm -o $@

run: $(SO_MOB) $(DISCO)
	$(SIMULADOR) $(SO_MOB) -D $(DISCO)

# ---- experimentos de substituicao de paginas ----
#   make exp POL=LRU LIM=20      roda uma vez com a politica (FIFO ou LRU) e o limite de quadros dados
# Gera uma copia do kernel em build/exp/ com os valores trocados (o kernel.c nao e alterado) e mostra o
# relatorio resumido (3 a 5 linhas). Para o resultado ser o do "localidade", ponha MODO_EXPERIMENTO em 1
# em programas/init.c antes (e rode 'make' uma vez para regerar o disco).
POL ?= LRU
LIM ?= 128
exp: $(DISCO) ponte.asm fim.asm memoria.c kernel.c $(HEADERS)
	@mkdir -p $(OUT)/exp
	sed -e 's/^#define POLITICA_SUBSTITUICAO .*/#define POLITICA_SUBSTITUICAO SUBST_$(POL)/' \
	    -e 's/^#define LIMITE_QUADROS_USUARIO .*/#define LIMITE_QUADROS_USUARIO $(LIM)/' \
	    -e 's/^#define RELATORIO_RESUMIDO .*/#define RELATORIO_RESUMIDO 1/' kernel.c > $(OUT)/exp/kernel.c
	$(CC) -I$(INC) $(OUT)/exp/kernel.c -o $(OUT)/exp/kernel.asm
	$(MONTADOR) $(BIOS) ponte.asm $(OUT)/exp/kernel.asm fim.asm -o $(OUT)/exp/so.mob
	$(SIMULADOR) $(OUT)/exp/so.mob -D $(DISCO)

# ---- auxiliares ----
# tamanho real (sem os zeros do final) de cada programa, em bytes e em paginas de 512 bytes
tamanhos: $(PROG_BINS)
	@for b in $(PROG_BINS); do \
	  hex=$$(od -An -v -tx1 $$b | tr -d ' \n' | sed 's/\(00\)*$$//' | wc -c); \
	  bytes=$$(( (hex + 1) / 2 )); pag=$$(( (bytes + 511) / 512 )); \
	  echo "$$(basename $$b .bin): $$bytes bytes = $$pag pagina(s)"; \
	done

ids:
	@i=0; for p in $(PROGRAMAS); do echo "$$p = $$i (trilha $$i)"; i=$$((i+1)); done

# ---- testes da logica pura (rodam no computador, nao no simulador) ----
GCC_TESTE = gcc -g -std=gnu11 -Wall -Wno-pointer-to-int-cast -fsanitize=address,undefined -fno-omit-frame-pointer -ffunction-sections -Wl,--gc-sections

test: $(OUT)/teste $(OUT)/teste_memoria
	./$(OUT)/teste_memoria
	./$(OUT)/teste

$(OUT)/teste: teste.c kernel.c memoria.c $(HEADERS)
	@mkdir -p $(OUT)
	$(GCC_TESTE) -o $@ teste.c

$(OUT)/teste_memoria: teste_memoria.c memoria.c
	@mkdir -p $(OUT)
	$(GCC_TESTE) -o $@ teste_memoria.c

clean:
	rm -rf $(OUT)

# mantem os intermediarios (.asm, .mob)
.SECONDARY:

.PHONY: all run exp tamanhos ids test clean