\ T4 (design/pmod-i2s2.md): the rate without instruments. Pairs taken from the input FIFO in 10 s of
\ the ms timer: about 488281 at 48.828 kHz and 976562 at 97.656 kHz (the timer's 1 ms is about 50 or
\ 100 pairs). .line afterwards: no lost flag means line@ kept up.
: settled ( -- ) begin line-status 256 and until ;
variable n
: count10 ( -- n )
  0 n ! ms@ 10000 + begin line@ 2drop 1 n +! dup ms@ - 0< until drop n @ ;
line-open settled 100 ms line-open count10 . .line
1 line-rate! settled 100 ms line-open count10 . .line
0 line-rate! settled line-close
