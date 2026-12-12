; fim.asm: deve ser o ULTIMO arquivo montado no modulo do SO.
; _fim_imagem e o primeiro endereco depois de tudo (BIOS, ponte, kernel, dados do kernel).
; O gerenciador de quadros usa isso para nunca entregar a um processo um quadro que o
; kernel ainda ocupa:  primeiro quadro livre = (fim_imagem() + 511) / 512

_f_fim_imagem:                  ; int fim_imagem(void)
        ld      r0, _fim_imagem
        ret
_fim_imagem: