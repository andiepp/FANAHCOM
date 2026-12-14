\ FANAHCOM example: the overshoot of a step response against the damping.
\ Patch: sweep.acpatch (or the IDE's example "FANAHCOM: parameter sweep").
\ P2 (digital) = 2*zeta*omega/100 = 0.4*pi*zeta; the step goes to 0.4 MU.
\ Each single run: IC 1 ms, OP 0.2 s; S1's peak is the overshoot.

: wait  begin done? until ;
: run1 ( F: zeta -- F: peak )  0.4e pi f* f* P2 pot!
   0.001e 0.2e single wait  S1 @peak ;
: theory ( F: zeta -- F: r )  fdup fdup f* 1e fswap f- fsqrt f/
   pi f* fnegate fexp 1e f+ ;
: sweep  cr ." zeta  x_max/x_end  theory" cr
   16 1 do  i s>f 0.05e f*  fdup f.  fdup run1 0.4e f/ f.
     theory f. cr  loop ;
sweep
