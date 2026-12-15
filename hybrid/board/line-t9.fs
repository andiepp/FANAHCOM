\ T8 and T9 (design/pmod-i2s2.md), with the loopback cable and the patch line-gen.acpatch: the
\ patch's generator G1 (Fs/48 at 0.25) plays on line out L, Forth plays its sine at 0.5 on R only
\ (L in the FIFO is ignored while the patch has LO0). Expected back: L about 0.25 times the gain, R
\ 0.5 times the gain. The IDE's peaks of LI0 and LI1 afterwards: the same amplitudes (line in into
\ the patch). Then JA to the pattern generator and back: the codec stops and runs again.
op
: settled ( -- ) begin line-status 256 and until ;
fvariable a1  fvariable a2  fvariable a3  fvariable a4
fvariable gl  fvariable gr
: acc+ ( a -- ) ( F: x -- ) dup f@ f+ f! ;
: sq ( F: x -- x*x ) fdup f* ;
: clear ( -- ) 0e a1 f! 0e a2 f! 0e a3 f! 0e a4 f! ;
: fresh ( -- ) line-open settled 100 ms line-open ;
create st 48 floats allot
: mk ( -- )
  48 0 do i s>f 6.283185307179586e f* 48e f/ fsin st i floats + f! loop ;
mk
: s@ ( i -- ) ( F: -- s ) 48 mod floats st + f@ ;
: out ( i -- ) s@ fdup gl f@ f* fswap gr f@ f* fline! ;
: amp ( F: c s -- a ) sq fswap sq f+ fsqrt 48000e f/ 2e f* ;
: t9 ( -- ) clear fresh
  32 0 do i out loop
  48000 0 do i 32 + out
    fline@ fdup i s@ f* a3 acc+ i 12 + s@ f* a4 acc+
    fdup i s@ f* a1 acc+ i 12 + s@ f* a2 acc+
  loop
  a1 f@ a2 f@ amp ." L " f. a3 f@ a4 f@ amp ."  R " f. cr .line ;
0.5e gl f! 0.5e gr f!
t9
ja-pg 10 ms .line
ja-line settled .line
line-close
