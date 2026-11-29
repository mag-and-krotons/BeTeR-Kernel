#!/bin/sh
set -e
echo "== 2. nodes: sources as texts"
for s in 1 2 3; do ./b store add A3 src$s.txt >/dev/null; done
./b node serve 7301 A3 outB3 > /tmp/sv1.out & sv=$!
./b node sync 127.0.0.1 7301 B3; wait $sv; sed -n '2,$p' /tmp/sv1.out
echo "  A3 $(./b store state A3 | cut -c1-22) | B3 $(./b store state B3 | cut -c1-22)"
./b node serve 7302 B3 outB3 > /tmp/sv2.out & sv=$!
./b node send 127.0.0.1 7302 A3 wiki.txt; wait $sv; sed -n '2,$p' /tmp/sv2.out
cmp wiki.txt outB3/received.txt && echo "  identical"
echo "== the same text again"
./b node serve 7303 B3 outB3 > /tmp/sv3.out & sv=$!
./b node send 127.0.0.1 7303 A3 wiki.txt; wait $sv; sed -n '2,$p' /tmp/sv3.out
cmp wiki.txt outB3/received.txt && echo "  identical"
