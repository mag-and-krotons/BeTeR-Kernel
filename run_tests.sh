#!/bin/sh
# Every claim of the kernel, measured in one run (needs webster_words.txt, message.txt; and whole_words.txt,
# qwords.txt, index.bin, python_S.bin from tests_reference_from_python.py for the exact-reproduction check).
set -e
echo "== reading reproduces the Python reader exactly"
./beter beat build whole_words.txt whole.bin
./beter beat read whole.bin qwords.txt index.bin c_S.bin
cmp c_S.bin python_S.bin && echo "26-letter signal identical on every letter: yes"
echo "== the edge"
./beter beat build webster_words.txt webster.bin
echo "whole on disk $(du -m webster.bin | cut -f1) MB; program $(stat -c%s beter) bytes"
./beter beat ask webster.bin qu_lity
echo "== merging without coordination"
n=$(wc -l < webster_words.txt); k=$((n/3))
head -n $k webster_words.txt > p1.txt; sed -n "$((k+1)),$((2*k))p" webster_words.txt > p2.txt; tail -n +$((2*k+1)) webster_words.txt > p3.txt
for p in 1 2 3; do ./beter build p$p.txt p$p.bin >/dev/null; done
./beter merge p1.bin p2.bin a.bin && ./beter merge a.bin p3.bin A.bin
./beter merge p3.bin p2.bin b.bin && ./beter merge b.bin p1.bin B.bin
./beter merge p1.bin p3.bin c.bin && ./beter merge p2.bin c.bin C.bin
echo "at once $(./beter hash webster.bin) | (1+2)+3 $(./beter hash A.bin) | (3+2)+1 $(./beter hash B.bin) | 2+(1+3) $(./beter hash C.bin) | peer 1 $(./beter hash p1.bin)"
echo "== audit"
./beter audit webster.bin webster_words.txt qu_lity | head -4
echo "== only the remainder"
./beter beat send webster.bin message.txt msg.b
./beter beat receive webster.bin msg.b got.txt
cmp message.txt got.txt && echo "received text identical to the message: yes"
echo "message $(stat -c%s message.txt) bytes | B $(stat -c%s msg.b) | gzip -9 $(gzip -9 -c message.txt | wc -c) | xz -9 $(xz -9 -c message.txt | wc -c) | bzip2 -9 $(bzip2 -9 -c message.txt | wc -c)"
./beter receive p1.bin msg.b bad.txt || echo "a receiver with a different whole: exit $? (refused)"
rm -f p1.txt p2.txt p3.txt a.bin b.bin c.bin A.bin B.bin C.bin p1.bin p2.bin p3.bin bad.txt
