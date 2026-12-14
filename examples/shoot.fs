\ FANAHCOM example: the shooting method for a boundary value problem.
\ Patch: shooting.acpatch (or the IDE's example "FANAHCOM: shooting method").
\ The pendulum starts at X = 0 with V(0) = D0; which V(0) gives
\ X(0.4 s) = 0.75 (135 degrees)? Bisection on D0 between 0 and 0.38.

fvariable lo  fvariable hi
: wait  begin done? until ;
: shot ( F: v0 -- F: x )  D0 d!  0.001e 0.4e single wait  S1 @value ;
: mid ( F: -- r )  lo f@ hi f@ f+ 0.5e f* ;
: shoot  0e lo f!  0.38e hi f!
   20 0 do  mid fdup shot 0.75e f<  if lo f! else hi f! then  loop
   cr ." V(0) = " mid fdup f.  ." X(0.4 s) = " shot f. cr ;
shoot
