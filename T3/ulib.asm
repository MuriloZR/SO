; ulim.asm -> user lib: implementa as funções fornecidas por mstdlib.h
; Convenção: número da chamada em r0, argumentos em r1.., resultado em r0

        .equ    KERNEL_CRIA_PROC    = 0 ; Código Syscall KERNEL_CRIA_PROC
        .equ    KERNEL_MATA_PROC    = 1 ; Código da Syscall KERNEL_MATA_PROC
        .equ    KERNEL_ESCREVE      = 2 ; Código da Syscall KERNEL_ESCREVE
        .equ    KERNEL_LE           = 3 ; Código da Syscall KERNEL_LE
        .equ    KERNEL_ESPERA_PROC  = 4 ; Código da Syscall KERNEL_ESPERA_PROC

; ============================
; Chamada 0: KERNEL_CRIA_PROC
; ============================
_f_cria_proc:
        push    bp
        ld      bp, sp
        ld      r0, KERNEL_CRIA_PROC    ; carrega o valor da Syscall pra bios chamar
        ld      r1, (bp+4)              ; Parâmetro: ponteiro do programa
        trap    7
        ld      sp, bp
        pop     bp
        ret

; ============================
; Chamada 1: KERNEL_MATA_PROC
; ============================
_f_mata_proc:
        push    bp
        ld      bp, sp
        ld      r0, KERNEL_MATA_PROC    ; carrega o valor da Syscall pra bios chamar
        ld      r1, (bp+4)              ; Parâmetro: pid do processo a ser morto
        trap    7
        ld      sp, bp
        pop     bp
        ret

; ============================
; Chamada 2: KERNEL_ESCREVE
; ============================
_f_escreve:
        push    bp
        ld      bp, sp
        ld      r0, KERNEL_ESCREVE     ; carrega o valor da Syscall pra bios chamar
        ld      r1, (bp+4)             ; Parâmetro: dado a ser escrito
        trap    7
        ld      sp, bp
        pop     bp
        ret

; ============================
; Chamada 3: KERNEL_LE
; ============================
_f_le:
        push    bp
        ld      bp, sp
        ld      r0, KERNEL_LE     ; carrega o valor da Syscall pra bios chamar
        trap    7                 ; não recebe nenhum parâmetro
        ld      sp, bp
        pop     bp
        ret

; ============================
; Chamada 4: KERNEL_ESPERA_PROC
; ============================
_f_espera_proc:
        push    bp
        ld      bp, sp
        ld      r0, KERNEL_ESPERA_PROC  ; carrega o valor da Syscall pra bios chamar
        ld      r1, (bp+4)              ; Parâmetro: pid do processo a ser esperado
        trap    7
        ld      sp, bp
        pop     bp
        ret

; fim do módulo: o valor deste rótulo é o tamanho gravado no cabeçalho (crt0.asm)
_fim_programa: