; two systems, each setting its own condition; the mediator passes what closes under both
WHOLE W1 "X.bin"              ; the Webster system's definitions
WHOLE W2 "Y.bin"              ; the Wikipedia system's definitions
COND W1 among 1               ; Webster: the symbol must be among what returns
COND W2 peak 1                ; Wikipedia: and for it, at the peak
STREAM S1 "passage.txt"
MEDIATE W1 W2 S1 "asm"
JF all
PRINT "some of it returns to the sender"
JMP end
all:
PRINT "all of it passed"
end:
HALT
