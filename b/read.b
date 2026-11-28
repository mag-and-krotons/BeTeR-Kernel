; read raw text from its dots against a whole built from raw text
STREAM S0 "corpus.txt"
BUILD W0 S0
TEXT S1 "the quality of being"
READ W0 S1 6           ; the 'a' in quality
SHOW
READ W0 S1 3           ; the space
SHOW
TEXT S2 "qzxvbn"
READ W0 S2 2
JNF unread
SHOW
JMP end
unread:
PRINT "nothing returns: a remainder"
end:
HALT
