; ParlorNet: the little string work of net.c on a line, in assembly, since the resident program has no room for it
; in C. Machine-neutral 6502 code, .included by each machine's sys.s where it belongs among its own code. A
; machine that does not include it (and does not define NET_ASM in its machdefs.h) gets the same functions in C
; from net.c. The calls follow cc65's: the last argument in A and X, the result in A (and X).

        .importzp       ptr3
        .import         _w, _wn, _w_sep, _q, _q_room, _rp_names
        .export         _words, _q_cat, _q_add, _q_words, _q_kinds, _rp_find, _err_text

; unsigned char words(char *s): the fields of the line, cut at w_sep in place, in w[]; their number in wn. An
; empty field stays, and an empty line has none.
_words:
        sta     ptr1
        stx     ptr1+1
        lda     #0
        sta     _wn
        tay
        lda     (ptr1),y
        beq     wd_end
wd_f:   lda     _wn
        asl
        tax
        lda     ptr1
        sta     _w,x
        lda     ptr1+1
        sta     _w+1,x
        inc     _wn
        ldy     #0
wd_s:   lda     (ptr1),y
        beq     wd_end
        cmp     _w_sep
        beq     wd_cut
        iny
        bne     wd_s
wd_cut: lda     #0
        sta     (ptr1),y
        tya                     ; the next field starts after the separator
        sec
        adc     ptr1
        sta     ptr1
        bcc     :+
        inc     ptr1+1
:       lda     _wn
        cmp     #40             ; (MAXW)
        bcc     wd_f
wd_end: lda     _wn
        ldx     #0
        rts

; X = the length of q (to its 0).
q_end:  ldx     #0
:       lda     _q,x
        beq     :+
        inx
        bne     :-
:       rts

; void q_cat(const char *s): s onto q, as far as the line has room (127 characters), each TAB in it four spaces.
_q_cat:
        sta     ptr1
        stx     ptr1+1
        jsr     q_end
        ldy     #0
qc_lp:  lda     (ptr1),y
        beq     qc_dn
        cpx     #127
        bcs     qc_dn
        cmp     #9
        bne     qc_st
        cpx     #124
        bcs     qc_dn
        lda     #' '
        sta     _q,x            ; three of the four spaces here, the fourth below
        sta     _q+1,x
        sta     _q+2,x
        inx
        inx
        inx
qc_st:  sta     _q,x
        inx
        iny
        bne     qc_lp
qc_dn:  lda     #0
        sta     _q,x
        rts

; void q_add(const char *s): a TAB, then s as q_cat has it.
_q_add:
        pha
        txa
        pha
        jsr     q_end
        cpx     #127
        bcs     :+
        lda     #9
        sta     _q,x
        lda     #0
        sta     _q+1,x
:       pla
        tax
        pla
        jmp     _q_cat

; void q_words(const char *s): a TAB, then s with each space a TAB.
_q_words:
        sta     ptr1
        stx     ptr1+1
        jsr     q_end
        cpx     #127
        bcs     qw_dn
        lda     #9
        sta     _q,x
        inx
        ldy     #0
qw_lp:  lda     (ptr1),y
        beq     qw_dn
        cpx     #127
        bcs     qw_dn
        cmp     #' '
        bne     :+
        lda     #9
:       sta     _q,x
        inx
        iny
        bne     qw_lp
qw_dn:  lda     #0
        sta     _q,x
        rts

; void q_kinds(const unsigned char *k): the event kinds in the list (offsets in rp_names, ended by 0) onto q,
; with commas between: each one only if q_room more characters still fit the line after it.
_q_kinds:
        sta     ptr1
        stx     ptr1+1
        ldy     #0
qk_lp:  lda     (ptr1),y
        beq     qk_ret
        sty     tmp1            ; where in the list
        tax                     ; X: the name's offset
        pha
        ldy     #0
qk_n:   lda     _rp_names,x     ; Y: the name's length
        beq     qk_nl
        inx
        iny
        bne     qk_n
qk_nl:  jsr     q_end           ; X: the length of q
        stx     tmp2
        tya
        clc
        adc     tmp2
        bcs     qk_no
        adc     _q_room
        cmp     #127            ; the name, a comma and q_room more must fit
        bcs     qk_no
        lda     _q-1,x          ; a comma, unless the list begins (after = or /)
        cmp     #'='
        beq     qk_nc
        cmp     #'/'
        beq     qk_nc
        lda     #','
        sta     _q,x
        inx
qk_nc:  pla
        tay
qk_cp:  lda     _rp_names,y
        sta     _q,x
        beq     qk_dn
        inx
        iny
        bne     qk_cp
qk_dn:  ldy     tmp1
        iny
        bne     qk_lp
qk_no:  pla
qk_ret: rts

; unsigned char rp_find(const char *s): the offset in rp_names of the name that s is, or 255.
_rp_find:
        sta     ptr1
        stx     ptr1+1
        ldx     #0
rf_nx:  stx     tmp1
        ldy     #0
rf_cm:  lda     _rp_names,x
        cmp     (ptr1),y
        bne     rf_sk
        inx
        iny
        cmp     #0
        bne     rf_cm
        lda     tmp1
        ldx     #0
        rts
rf_sk:  lda     _rp_names,x     ; on to the next name
        beq     :+
        inx
        bne     rf_sk
:       inx
        lda     _rp_names,x
        bne     rf_nx
        lda     #255
        ldx     #0
        rts

; char *err_text(char *f): from "ERROR", a TAB, the code, a TAB and the text, the text without the "wait=N "
; it may start with; the code when there is no text; f when it has no TAB (a modem's ERROR).
_err_text:
        sta     ptr1
        stx     ptr1+1
        sta     ptr2
        stx     ptr2+1
        jsr     et_tab
        bcs     et_f
        lda     ptr1
        sta     ptr3
        lda     ptr1+1
        sta     ptr3+1
        jsr     et_tab
        bcs     et_code
        ldy     #0
et_w:   lda     (ptr1),y
        cmp     et_wait,y
        bne     et_ck
        iny
        cpy     #5
        bne     et_w
et_sp:  lda     (ptr1),y        ; "wait=": past the first space
        beq     et_code
        iny
        cmp     #' '
        bne     et_sp
        tya
        clc
        adc     ptr1
        sta     ptr1
        bcc     et_ck
        inc     ptr1+1
et_ck:  ldy     #0
        lda     (ptr1),y
        beq     et_code
        lda     ptr1
        ldx     ptr1+1
        rts
et_code:
        lda     ptr3
        ldx     ptr3+1
        rts
et_f:   lda     ptr2
        ldx     ptr2+1
        rts
et_wait: .byte  "wait="
; ptr1 on past the next TAB, with C clear; C set when there is none.
et_tab: ldy     #0
:       lda     (ptr1),y
        beq     et_no
        cmp     #9
        beq     :+
        iny
        bne     :-
et_no:  sec
        rts
:       tya
        sec
        adc     ptr1
        sta     ptr1
        bcc     :+
        inc     ptr1+1
:       clc
        rts
