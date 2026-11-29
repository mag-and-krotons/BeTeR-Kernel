#!/bin/sh
# Mediation between two systems (needs webster.txt, wtrain.txt = wt2_train, passage.txt = first 30,000 bytes of wt2_test)
set -e
head -c 30000 wtrain.txt > own.txt; : > empty.txt
./b build webster.txt X.bin; ./b build wtrain.txt Y.bin; ./b build empty.txt E.bin
./b mediate Y.bin Y.bin own.txt s1 among:1 among:1        # a system with itself: all passes
./b mediate X.bin E.bin passage.txt s2 among:1 among:1    # to a system holding nothing: nothing passes
./b mediate X.bin Y.bin passage.txt m1 among:1 among:1
./b mediate X.bin Y.bin passage.txt m2 peak:1 peak:1
