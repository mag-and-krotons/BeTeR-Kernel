; two peers keep their wholes in step by sending only what the other lacks
STREAM S1 "peer1.sym"
STREAM S2 "peer2.sym"
BUILD W1 S1
BUILD W2 S2
SAME W1 W2
JF done
DIFF W3 W1 W2          ; what peer 1 holds that peer 2 lacks: all that travels from 1
DIFF W4 W2 W1          ; and from 2
MERGE W2 W2 W3         ; each applies what it received
MERGE W1 W1 W4
SAME W1 W2
JNF fail
PRINT "in step"
HASH W1
JMP done
fail:
PRINT "not in step"
done:
HALT
