\ FANAHCOM example: a PI controller in Forth for an analog plant.
\ Patch: plant.acpatch (or the IDE's example "FANAHCOM: controlled plant").
\ Plant 1/((s+1)(2s+1)): u = D0, y = I2; D1 shows the set point w.
\ kp = 2, ki = 1 cancel the slow lag: closed loop s^2 + s + 1.
\ Every 10 ms for 10 s: e = w - y, u = kp*e + ki*integral(e), |u| <= 1.

fvariable w  fvariable s
2e fconstant kp  1e fconstant ki  0.01e fconstant dt
: clamp ( F: r -- r' )  1e fmin -1e fmax ;
: step  w f@ I2 @value f-  fdup ki f* dt f* s f@ f+ clamp s f!
   kp f* s f@ f+ clamp D0 d! ;
: control ( n -- )  0 do step 10 ms loop ;
: demo  0e s f!  0e D0 d!  0e D1 d!  ic 200 ms
   0.5e fdup w f! D1 d!  op 1000 control hold
   cr ." y = " I2 @value f.  ." u = " D0 @value f. cr ;
demo
