\ T5 and T6 (design/pmod-i2s2.md), with the loopback cable from line out to line in.
\ T5: line out silent; line in's mean and RMS per channel (dBFS, over one second).
\ T6: Forth plays a sine of Fs/48 (1017.25 Hz) at 0.5 (-6 dBFS) on L, silence on R; the amplitude
\ that comes back on L (the loop's gain) and on R (crosstalk), then the 2nd and 3rd harmonics on L,
\ then the latency from a single click.
: settled ( -- ) begin line-status 256 and until ;
fvariable a1  fvariable a2  fvariable a3  fvariable a4
fvariable gl  fvariable gr
variable h
: acc+ ( a -- ) ( F: x -- ) dup f@ f+ f! ;
: sq ( F: x -- x*x ) fdup f* ;
: dbfs ( F: ms -- ) fsqrt flog 20e f* f. ;
: clear ( -- ) 0e a1 f! 0e a2 f! 0e a3 f! 0e a4 f! ;
: fresh ( -- ) line-open settled 100 ms line-open ;
: t5 ( n -- ) clear fresh
  dup 0 do fline@ fdup a3 acc+ sq a4 acc+ fdup a1 acc+ sq a2 acc+ loop
  s>f fdup a1 f@ fswap f/ ." mean L " f. fdup a3 f@ fswap f/ ." R " f.
  fdup a2 f@ fswap f/ ." rms L dBFS " dbfs
  a4 f@ fswap f/ ."  R " dbfs cr .line ;
create st 48 floats allot
: mk ( -- )
  48 0 do i s>f 6.283185307179586e f* 48e f/ fsin st i floats + f! loop ;
mk
: s@ ( i -- ) ( F: -- s ) 48 mod floats st + f@ ;
: out ( i -- ) s@ fdup gl f@ f* fswap gr f@ f* fline! ;
: amp ( F: c s -- a ) sq fswap sq f+ fsqrt 48000e f/ 2e f* ;
: t6 ( h -- ) h ! clear fresh
  32 0 do i out loop
  48000 0 do i 32 + out
    fline@ fdup i h @ * s@ f* a3 acc+ i h @ * 12 + s@ f* a4 acc+
    fdup i h @ * s@ f* a1 acc+ i h @ * 12 + s@ f* a2 acc+
  loop
  a1 f@ a2 f@ amp ." L " f. a3 f@ a4 f@ amp ."  R " f. cr .line ;
create buf 256 cells allot
: click ( -- ) fresh 4194304 0 line!
  256 0 do 0 0 line! line@ drop buf i cells + ! loop
  256 0 do buf i cells + @ dup abs 1000000 >
    if ." at " i . . else drop then loop cr ;
48828 t5
0.5e gl f! 0e gr f!
1 t6
2 t6
3 t6
click
1 line-rate! settled
97656 t5
1 t6
click
0 line-rate! settled line-close
