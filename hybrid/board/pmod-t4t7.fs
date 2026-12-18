\ T4 to T7 (design/pmod-ad1-da2.md) with pmod-free.acpatch (no A/D or D/A
\ element: Forth has both converters). Wires DA2 A -> AD1 A0, B -> A1.
\ Keep lines short: the console takes about 80 characters a line.
\ T4, rate: conversions in 10 s of the ms timer, 10000000 (+- 1000);
\ 5000000 at rate 1.
: wait10 ( -- ) ms@ 10000 + begin dup ms@ - 0< until drop ;
: rate10 ( -- n ) ad-count wait10 ad-count swap - ;
.ad ad-errors . .
rate10 .
1 ad-rate! 10 ms rate10 . 0 ad-rate! 10 ms
\ T5, sampling point: per point the worst |AD - DA| of both channels
\ over four bit patterns, 200 reads each (the error counters stop at
\ 65535, so they are read once before the scan, at the default point)
variable worst
: d1 ( code ch -- ) ad@ - abs worst @ max worst ! ;
: dev ( code -- ) dup 0 da! dup 1 da! 5 ms
  200 0 do dup 0 d1 dup 1 d1 loop drop ;
: probe ( p -- ) ad-point! 5 ms 0 worst !
  $555 dev $AAA dev $0F0 dev $F0F dev ;
: scan ( -- ) 32 0 do cr ." point " i . i probe
  ." worst " worst @ . loop 10 ad-point! 5 ms ;
scan
1 ad-rate! 10 ms scan 0 ad-rate! 10 ms
\ T6, DC transfer: both channels through 65 codes, the sums of 64 reads
variable s0  variable s1
: avg ( -- ) 0 s0 ! 0 s1 !
  64 0 do 0 ad@ s0 +! 1 ad@ s1 +! loop ;
: dc1 ( code -- ) cr dup . dup 0 da! 1 da! 5 ms avg s0 @ . s1 @ . ;
: dc ( -- ) 4096 0 do i dc1 64 +loop 4095 dc1 ;
dc
\ T7, noise: mid-scale, 20000 reads: sums and squares of (AD - mean)
variable q0  variable q1  variable m0  variable m1
: mean ( -- ) avg s0 @ 32 + 64 / m0 ! s1 @ 32 + 64 / m1 ! ;
: acc ( v s q -- ) >r over swap +! dup * r> +! ;
: one ( -- ) 0 ad@ m0 @ - s0 q0 acc 1 ad@ m1 @ - s1 q1 acc ;
: clr ( -- ) 0 s0 ! 0 s1 ! 0 q0 ! 0 q1 ! ;
: noise ( -- ) 2048 0 da! 2048 1 da! 10 ms mean clr
  20000 0 do one loop cr ." mean " m0 @ . m1 @ .
  ." sums " s0 @ . s1 @ . ." squares " q0 @ . q1 @ . ;
noise
.ad
