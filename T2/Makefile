# Makefile do T2 -- kernel + um programa de usuario por arquivo
#
# Estrutura esperada (a partir da pasta onde esta este Makefile):
#   kernel.c, ponte.asm, teste.c, *.h   o SO e o header com a API de usuario
#   programas/*.c                       um programa por arquivo; cada um define
#                                       void init(void) e vira um .mob proprio
#   lib/*.c                             (opcional) bibliotecas de usuario, ligadas
#                                       em TODOS os programas (ex.: escreve_num)
#   build/                              tudo que e gerado (pode apagar a vontade)
#
# Uso:
#   make                  compila e monta todos os programas
#   make run PROG=fib     monta (se preciso) e roda programas/fib.c no simulador
#   make test             testa a logica pura do kernel no computador (gcc)
#   make clean            apaga build/

CC        = ../compilador_c/bin/mcc
MONTADOR  = ../simulador_completo/bin/montador
SIMULADOR = ../simulador_completo/bin/simulador
BIOS      = ../bios_mancha/src/bios.asm

INC      = .
PROG_DIR = programas
LIB_DIR  = lib
OUT      = build

HEADERS    = $(wildcard *.h)
PROGS      = $(wildcard $(PROG_DIR)/*.c)
LIBS       = $(wildcard $(LIB_DIR)/*.c)

KERNEL_ASM = $(OUT)/kernel.asm
LIB_ASM    = $(patsubst %.c,$(OUT)/%.asm,$(LIBS))
MOBS       = $(patsubst %.c,$(OUT)/%.mob,$(PROGS))

ifeq ($(strip $(PROGS)),)
$(warning nenhum programa encontrado em $(PROG_DIR)/)
endif

all: $(MOBS)

# .c -> .asm (kernel, bibliotecas e programas usam a mesma regra).
# Os headers entram como dependencia: editar um .h recompila tudo.
$(OUT)/%.asm: %.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) -I$(INC) $< -o $@

# .asm -> .mob: o simulador monta tudo num unico modulo, entao a ORDEM importa.
# BIOS primeiro (traz o vetor de interrupcoes), depois a ponte, o kernel,
# as bibliotecas e, por ultimo, o programa.
$(OUT)/$(PROG_DIR)/%.mob: $(OUT)/$(PROG_DIR)/%.asm $(KERNEL_ASM) $(LIB_ASM) ponte.asm $(BIOS)
	$(MONTADOR) $(BIOS) ponte.asm $(KERNEL_ASM) $(LIB_ASM) $< -o $@

# make run PROG=fib
ifdef PROG
run: $(OUT)/$(PROG_DIR)/$(PROG).mob
	$(SIMULADOR) $<
else
run:
	@echo "uso: make run PROG=<nome em $(PROG_DIR)/, sem .c>"; exit 1
endif

# testes da logica pura (rodam no computador, nao no simulador)
test: $(OUT)/teste
	./$(OUT)/teste

$(OUT)/teste: teste.c kernel.c $(HEADERS)
	@mkdir -p $(OUT)
	gcc -g -std=gnu11 -Wall -Wno-pointer-to-int-cast -fsanitize=address,undefined -fno-omit-frame-pointer -ffunction-sections -Wl,--gc-sections -o build/teste teste.c

clean:
	rm -rf $(OUT)

# mantem os .asm gerados (sao intermediarios e o make os apagaria)
.SECONDARY:

.PHONY: all run test clean