#!/bin/sh
set -e
echo "== A releases B's own code"
./b release RA code | tee /tmp/r1.txt; R1=$(cut -d' ' -f2 /tmp/r1.txt | tr -d ':')
mkdir -p RB
./b node serve 7401 RA outA > /tmp/s1.out & sv=$!
echo "== B, empty, syncs from A"; ./b node sync 127.0.0.1 7401 RB; wait $sv
echo "== B checks and rebuilds"; ./b rebuild RB $R1 outB
echo "== A rebuilds the same release elsewhere"; ./b rebuild RA $R1 outA
echo "== A changes one file and releases again"
echo "Carried by B itself." >> code/README.md
./b release RA code $R1 | tee /tmp/r2.txt; R2=$(cut -d' ' -f2 /tmp/r2.txt | tr -d ':')
./b node serve 7402 RA outA > /tmp/s2.out & sv=$!
echo "== B syncs again"; ./b node sync 127.0.0.1 7402 RB; wait $sv
./b releases RB
./b rebuild RB $R2 outB2
echo "== a file in B's store is tampered with"
f=$(grep -l "Carried by B itself" RB/*.txt | head -1); printf 'x' >> $f
./b checkout RB $R2 bad || echo "  checkout refused (exit $?)"
