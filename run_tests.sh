#!/bin/sh
set -e
t() { date +%s.%N; }
echo "== 3: the edge"
s=$(t); ./beter build webster_words.txt webster.bin; e=$(t)
echo "build $(echo "$e - $s" | bc) s; whole on disk $(du -m webster.bin | cut -f1) MB; binary $(stat -c%s beter) bytes"
s=$(t); for i in $(seq 1 200); do ./beter ask webster.bin qu_lity >/dev/null; done; e=$(t)
echo "ask, whole program run (open + read + print): $(echo "($e - $s) * 1000 / 200" | bc -l | cut -c1-5) ms each"
echo "== 2: three peers, merged in any order"
n=$(wc -l < webster_words.txt); k=$((n/3))
head -n $k webster_words.txt > p1.txt; sed -n "$((k+1)),$((2*k))p" webster_words.txt > p2.txt; tail -n +$((2*k+1)) webster_words.txt > p3.txt
for p in 1 2 3; do ./beter build p$p.txt p$p.bin >/dev/null; done
./beter merge p1.bin p2.bin a.bin && ./beter merge a.bin p3.bin A.bin
./beter merge p3.bin p2.bin b.bin && ./beter merge b.bin p1.bin B.bin
./beter merge p1.bin p3.bin c.bin && ./beter merge p2.bin c.bin C.bin
echo "whole built at once:   $(./beter hash webster.bin)"
echo "(1+2)+3:               $(./beter hash A.bin)"
echo "(3+2)+1:               $(./beter hash B.bin)"
echo "2+(1+3):               $(./beter hash C.bin)"
echo "peer 1 alone:          $(./beter hash p1.bin)"
echo "== 4: audit"
./beter audit webster.bin webster_words.txt qu_lity
echo "== 1: only the remainder"
s=$(t); ./beter send webster.bin message.txt msg.b; e=$(t); echo "send $(echo "$e - $s" | bc) s"
s=$(t); ./beter receive webster.bin msg.b got.txt; e=$(t); echo "receive $(echo "$e - $s" | bc) s"
cmp message.txt got.txt && echo "received text identical to the message: yes"
echo "message $(stat -c%s message.txt) bytes | B $(stat -c%s msg.b) | gzip -9 $(gzip -9 -c message.txt | wc -c) | xz -9 $(xz -9 -c message.txt | wc -c) | bzip2 -9 $(bzip2 -9 -c message.txt | wc -c)"
echo "== a receiver holding a different whole"
./beter receive p1.bin msg.b bad.txt || echo "exit $? (refused)"
rm -f p1.txt p2.txt p3.txt a.bin b.bin c.bin bad.txt
