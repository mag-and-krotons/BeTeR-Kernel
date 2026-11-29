#!/bin/sh
# Following held texts (needs wiki.txt, webster.txt, src1..3.txt = Webster in three parts)
set -e
: > empty.txt; ./b count empty.txt empty.cnt >/dev/null; ./b count webster.txt webster_nc.cnt >/dev/null; cat wiki.txt wiki.txt > wiki2.txt
for s in empty webster_nc; do ./b send $s.cnt wiki.txt $s.bm; ./b receive $s.cnt $s.bm $s.out; cmp wiki.txt $s.out; done
./b send empty.cnt wiki2.txt d.bm; ./b receive empty.cnt d.bm d.out; cmp wiki2.txt d.out
echo "bytes: empty $(stat -c%s empty.bm) | Webster $(stat -c%s webster_nc.bm) | twice over $(stat -c%s d.bm) | bzip2 $(bzip2 -9 -c wiki.txt | wc -c) | xz $(xz -9 -c wiki.txt | wc -c)"
B_TRACE=1 ./b send empty.cnt wiki.txt trace.bm     # where following saves or costs, by length, agreement, expectation
