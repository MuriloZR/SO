; ponto de entrada de todo programa de usuário.
; Endereço 0: uma palavra de cabeçalho com o tamanho do módulo inteiro, em bytes (código +
; variáveis globais). _fim_programa é um rótulo no fim de ulib.asm, então o montador calcula o
; valor. O kernel lê essa palavra da página 0 para saber quantas páginas carregar do disco.
; O código começa logo depois: o ip inicial do processo é 2 (IP_INICIAL, em kernel.c).

_cabecalho:
        .dw     _fim_programa

_inicio:
        call    _f_init
; a função de entrada retornou: o processo termina (mata_proc(0) = "me mate"; o processo
; não sabe o próprio pid, os dados dele são só dele)
        ld      r0, 0
        push    r0
        call    _f_mata_proc
        add     sp, 2
_parado:
        jmp     _parado             ; só chega aqui se a chamada falhar