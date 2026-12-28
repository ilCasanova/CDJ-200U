/* firmware del CDJ (CDJ_200.HEX, testo Intel HEX) dentro l'uf2 dell'RP */
/* Spazio fisso (1 336 000 byte): i dati che seguono non si spostano quando cambia la patch.
 * Con la 2.64 (HEX piu' corto) il resto della flash si era spostato e l'USB-A non partiva piu'. */
    .section .rodata.cdj_hex, "a"
    .global cdj_hex
    .global cdj_hex_end
    .balign 4
cdj_hex:
    .incbin CDJ_HEX_PATH
cdj_hex_end:
    .byte 0
    .org cdj_hex + 1336000
