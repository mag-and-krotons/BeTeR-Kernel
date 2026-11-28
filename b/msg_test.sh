#!/bin/sh
set -e
./b beat count webster.txt webster.cnt
./b count empty.txt empty.cnt >/dev/null
echo "== empty base, growing"
./b beat send empty.cnt wiki.txt e.bm; ./b receive empty.cnt e.bm e.out; cmp wiki.txt e.out && echo "identical"
echo "== Webster's counts, fixed"
./b beat send webster.cnt wiki.txt w0.bm still; ./b receive webster.cnt w0.bm w0.out still; cmp wiki.txt w0.out && echo "identical"
echo "== Webster's counts, growing"
./b beat send webster.cnt wiki.txt w1.bm; ./b beat receive webster.cnt w1.bm w1.out; cmp wiki.txt w1.out && echo "identical"
./b receive empty.cnt w1.bm x.out || echo "receiver with another state: exit $? (refused)"
echo "bytes: message $(stat -c%s wiki.txt) | empty+growing $(stat -c%s e.bm) | Webster fixed $(stat -c%s w0.bm) | Webster+growing $(stat -c%s w1.bm) | gzip -9 $(gzip -9 -c wiki.txt | wc -c) | bzip2 -9 $(bzip2 -9 -c wiki.txt | wc -c) | xz -9 $(xz -9 -c wiki.txt | wc -c)"
