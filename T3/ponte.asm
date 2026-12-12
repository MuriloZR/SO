; cada programa e montado sozinho, com o proprio ulib.asm. Aqui ficam so os trampolins do KERNEL.

        .equ    TICKS_POR_FATIA = 4000
        .equ    KERNEL_CRIA_PROC    = 0 ; Código Syscall KERNEL_CRIA_PROC
        .equ    KERNEL_MATA_PROC    = 1 ; Código da Syscall KERNEL_MATA_PROC
        .equ    KERNEL_ESCREVE      = 2 ; Código da Syscall KERNEL_ESCREVE
        .equ    KERNEL_LE           = 3 ; Código da Syscall KERNEL_LE
        .equ    KERNEL_ESPERA_PROC  = 4 ; Código da Syscall KERNEL_ESPERA_PROC

_kernel_inicio:
        ; programa o relógio (só dá pra fazer com "outb", que C não tem)
        ld      r0, TICKS_POR_FATIA ; carrega o valor máximo do clock para r0
        ld      r1, r0              ; copia r0 pra r1
        shr     r1, 8               ; shift para a direita de 8 bits, agora r1 vale os 8 MSBs de TICKS_POR_FATIA
        outb    r1, (0x22)          ; carrega os 8 MSBs de TICKS_POR_FATIA na porta 0x22
        outb    r0, (0x23)          ; carrega os 8 LSBs de TICKS_POR_FATIA na porta 0x23

        ; habilita interrupções de console (bit0) e relógio (bit2)
        ld      r0, 5               ; 5 = 0b0101 -> bit 0 e bit 2 são 1
        outb    r0, (0x30)          ; escreve os bits na porta 0x30

        ld      r0, _trampolim_cria_proc   ; carrega o endereço da chamada cria_proc em r0
        st      r0, (tabela_syscalls)      ; põe o endereço da chamada no "idx" 0 da tabela de chamadas

        ld      r0, _trampolim_mata_proc   ; carrega o endereço da chamada mata_proc em r0
        st      r0, (tabela_syscalls+2)    ; põe o endereço da chamada no "idx" 1 da tabela de chamadas

        ld      r0, _trampolim_escreve     ; carrega o endereço da chamada escreve em r0
        st      r0, (tabela_syscalls+4)    ; põe o endereço da chamada no "idx" 2 da tabela de chamadas

        ld      r0, _trampolim_le          ; carrega o endereço da chamada le em r0
        st      r0, (tabela_syscalls+6)    ; põe o endereço da chamada no "idx" 3 da tabela de chamadas

        ld      r0, _trampolim_espera_proc ; carrega o endereço da chamada espera_proc em r0
        st      r0, (tabela_syscalls+8)    ; põe o endereço da chamada no "idx" 4 da tabela de chamadas

        ld      r0, so_escalona_trampolim  ; carrega o endereço de so_escalona_trampolim em r0
        st      r0, (retomada_escalonador) ; põe o endereço de so_escalona_trampolim em retomada_escalonador

        ld      r0, _contabiliza_interrupcao_8 ; como a interrupção 8 não passa pelo kernel, precisa de um helper pra contabilizar
        st      r0, (64) ; endereço onde fica o ip do quadro 8

        ld      r0, _contabiliza_interrupcao_9 ; como a interrupção 9 não passa pelo kernel, precisa de um helper pra contabilizar
        st      r0, (72) ; endereço onde fica o ip do quadro 9

        ; T3: erros da CPU (1 a 5) matam o processo culpado em vez de parar a maquina como a BIOS faz
        ld      r0, _trata_excecao_1       ; violação de segmento (escrita em página só de leitura, etc.)
        st      r0, (8)                    ; endereço onde fica o ip do quadro 1
        ld      r0, _trata_excecao_2       ; instrução privilegiada
        st      r0, (16)
        ld      r0, _trata_excecao_3       ; divisão por zero
        st      r0, (24)
        ld      r0, _trata_excecao_4       ; instrução ilegal
        st      r0, (32)
        ld      r0, _trata_excecao_5       ; ausência de quadro (página não mapeada)
        st      r0, (40)

        ld      r0, pilha_sistema
        add     r0, -32
        push    r0
        call    _f_inicializa_processos
        cmp     r0, 0
        jmpc    ne, _erro_inicializacao
        add     sp, 2

        ld      sp, pilha_sistema      ; carrega o endereço da pilha do sistema para sp
        add     sp, -32                ; sp agora aponta para o começo do quadro de 16 palavras
        rete                           ; desempilha o quadro que começa em pilha_sistema para iniciar o primeiro processo

; ============================
; Chamada 0: KERNEL_CRIA_PROC (o parametro agora e o numero do programa)
; ============================
_trampolim_cria_proc:
        push    r1
        call    _f_kernel_cria_proc
        add     sp, 2
        ret

; ============================
; Chamada 1: KERNEL_MATA_PROC
; ============================
_trampolim_mata_proc:
        ld      bp, sp
        add     bp, 2
        push    bp    ; quadro
        push    r1    ; pid
        call    _f_kernel_mata_proc
        add     sp, 4
        ret

; ============================
; Chamada 2: KERNEL_ESCREVE
; ============================
_trampolim_escreve:
        ld      bp, sp
        add     bp, 2
        push    bp    ; quadro
        push    r1    ; dado
        call    _f_kernel_escreve
        add     sp, 4
        ret

; um auxiliar de escrita chamado pelo kernel
_f_escreve_inteiro:
        push    bp
        ld      bp, sp
        ld      r0, (bp+4) ; adapta às convenções de argumentos, da pilha(mcc) para os registradores (bios)
        call    bios_imprime_dec
        ld      sp, bp
        pop     bp
        ret

; um auxiliar de escrita chamado pelo kernel
_f_escreve_caractere:
        push    bp
        ld      bp, sp
        ld      r0, (bp+4) ; adapta às convenções de argumentos, da pilha(mcc) para os registradores (bios)
        call    bios_putc
        ld      sp, bp
        pop     bp
        ret

_f_console_estado:
        inb     r0, (2)
        ret

; ============================
; Chamada 3: KERNEL_LE
; ============================
_trampolim_le:
        ld      bp, sp
        add     bp, 2
        push    bp ; quadro
        call     _f_kernel_le
        add     sp, 2
        ret

; auxiliar que retorna quantos caracteres tem no console
_f_console_disponivel:
        call    bios_console_disponivel
        ret

; auxiliar que lê o primeiro caractere disponível no console
_f_le_console:
        call    bios_console_le
        ret

; ============================
; Chamada 4: KERNEL_ESPERA_PROC
; ============================
_trampolim_espera_proc:
        ld      bp, sp
        add     bp, 2
        push    bp    ; quadro
        push    r1    ; pid
        call    _f_kernel_espera_proc
        add     sp, 4
        ret

; ============================
; TRAMPOLIM DO ESCALONADOR
; ============================
so_escalona_trampolim:
        ld      r1, sp
        push    r1
        call    _f_so_tick
        add     sp, 2
        rete

; ============================
; PARADA DO SISTEMA
; ============================
_f_cpu_halt:
        halt

; escreve 'X' e encerra o sistema
_erro_inicializacao:
        call    _f_erro_inicializacao
        call    _f_cpu_halt

; ============================
; CONTAGEM DE INTERUPÇÕES
; ============================
_contabiliza_interrupcao_8:
        push    r0
        ld      r0, (_g_contagem_interrupcoes+16)
        add     r0, 1
        st      r0, (_g_contagem_interrupcoes+16)
        pop     r0
        jmp     _bios_trata_console

_contabiliza_interrupcao_9:
        push    r0
        ld      r0, (_g_contagem_interrupcoes+18)
        add     r0, 1
        st      r0, (_g_contagem_interrupcoes+18)
        pop     r0
        jmp     _bios_trata_disco

; helper pra exibição de métricas
_f_espera_tecla:
        inb     r0, (2)
        and     r0, 2
        cmp     r0, 0
        jmpc    eq, _f_espera_tecla
        inb     r0, (1)
        and     r0, 255
        ret

; ============================
; DISCO: lê um setor para a memória física
; int disco_le_setor(int face, int trilha, int setor, int endereco)  ->  0 se ok, diferente de 0 se erro
; ============================
_f_disco_le_setor:
        push    bp
        ld      bp, sp
        ld      r0, (bp+4)          ; face
        ld      r1, (bp+6)          ; trilha
        ld      r2, (bp+8)          ; setor
        ld      r3, (bp+10)         ; endereço físico de destino (16 bits)
        call    bios_disco_le_setor ; síncrona: só volta quando a leitura terminou
        call    bios_disco_erro     ; r0 = 0 se ok
        ld      sp, bp
        pop     bp
        ret

; ============================
; ERROS DA CPU
; Entrada de interrupção: o quadro de 16 palavras acaba de ser empilhado e sp aponta para ele
; (como em so_escalona_trampolim). void trata_excecao(int numero, int *quadro)
; Quem retorna daqui devolve o quadro (já trocado, se o processo morreu) com rete.
; ============================
_trata_excecao_1:
        ld      r1, sp
        push    r1                  ; quadro
        ld      r0, 1
        push    r0                  ; numero
        call    _f_trata_excecao
        add     sp, 4
        rete

_trata_excecao_2:
        ld      r1, sp
        push    r1
        ld      r0, 2
        push    r0
        call    _f_trata_excecao
        add     sp, 4
        rete

_trata_excecao_3:
        ld      r1, sp
        push    r1
        ld      r0, 3
        push    r0
        call    _f_trata_excecao
        add     sp, 4
        rete

_trata_excecao_4:
        ld      r1, sp
        push    r1
        ld      r0, 4
        push    r0
        call    _f_trata_excecao
        add     sp, 4
        rete

_trata_excecao_5:
        ld      r1, sp
        push    r1
        ld      r0, 5
        push    r0
        call    _f_trata_excecao
        add     sp, 4
        rete