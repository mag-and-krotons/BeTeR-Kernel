#!/bin/sh
set -e
rid=$(./b id R)
echo "R is @$(echo $rid | cut -c1-12)"
./b release P code | head -1
printf 'Hello R. This release is for you, carried by whoever meets us both.\n' > note.txt
./b mail P @$rid note.txt
raw=$(cat P/*.txt | wc -c); echo "P holds $(ls P/*.txt | wc -l) sources, $raw bytes of text"
echo "== P listens for 8 seconds; Q reaches P"
./b meet P --listen 7501 --for 8 & p=$!
sleep 1; ./b meet Q --reach 127.0.0.1:7501
wait $p
echo "== later, with P gone: R listens for 8 seconds; Q reaches the peers it knows, and R"
./b meet R --listen 7502 --for 8 & r=$!
sleep 1; ./b meet Q --reach-known --reach 127.0.0.1:7502
wait $r
echo "== R's inbox"; ./b inbox R
echo "== R's releases"; ./b releases R
rel=$(./b releases R | head -1 | cut -c1-16); ./b rebuild R $rel outR
echo "== R knows:"; cut -c1-12,65- R/peers.txt
echo "== Q and R meet again"
./b meet R --listen 7503 --for 4 & r=$!
sleep 1; ./b meet Q --reach 127.0.0.1:7503; wait $r
