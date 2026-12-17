\ T8 and T9 (design/pmod-ad1-da2.md) with pmod-loop.acpatch: G1 (10 Hz,
\ 0.8) plays on DA0, wires DA2 A -> AD1 A0, B -> A1.
\ T8: in OP the lowest and highest AD0 code over 0.3 s: about 410, 3686.
variable lo  variable hi
: lh ( c -- ) dup lo @ min lo ! hi @ max hi ! ;
: range ( -- ) 4096 lo ! 0 hi ! ms@ 300 +
  begin 0 ad@ lh dup ms@ - 0< until drop
  cr ." AD0 from " lo @ . ." to " hi @ . ;
op 100 ms range ic 100 ms
\ T9: the patch has DA0, so da! to channel 0 does not reach it;
\ DA1 is Forth's
1000 0 da! 3000 1 da! 10 ms .ad
\ the headers: jb-pg stops the D/A (its outputs keep their voltage),
\ ja-pg the A/D; -1 = the count stands still
: still? ( -- f ) ad-count 1 ms ad-count = ;
jb-pg 10 ms .ad jb-da2 10 ms
ja-pg 10 ms still? . .ad
ja-ad1 10 ms still? . .ad
