#!/bin/sh
set -e
for s in 1 2 3; do ./b count src$s.txt /dev/null >/dev/null 2>&1 || true; done
s1=$(./b store add A src1.txt); ./b store add A src2.txt >/dev/null
./b store add B src2.txt >/dev/null; ./b store add B src3.txt >/dev/null
cp A/$s1.cnt C/; ./b store add C src3.txt >/dev/null
echo "before:"; for x in A B C; do echo "  $x $(./b store state $x)"; done
pair() {  # $1 serves, $2 connects
  ./b node serve $3 $1 out$1 > /tmp/serve_$1.out & sv=$!
  echo "sync $2 -> $1:"; ./b node sync 127.0.0.1 $3 $2; wait $sv; sed -n '2,$p' /tmp/serve_$1.out
}
pair A B 7101; pair B C 7102; pair C A 7103
echo "after:"; for x in A B C; do echo "  $x $(./b store state $x)"; done
echo "a second sync:"; pair A C 7104
echo "== a message over the connection"
./b node serve 7105 B outB > /tmp/serve_msg.out & sv=$!
./b node send 127.0.0.1 7105 A wiki.txt; wait $sv; sed -n '2,$p' /tmp/serve_msg.out
cmp wiki.txt outB/received.txt && echo "  received text identical to the message: yes"
echo "== the same text again"
./b node serve 7106 B outB > /tmp/serve_msg2.out & sv=$!
./b node send 127.0.0.1 7106 A wiki.txt; wait $sv; sed -n '2,$p' /tmp/serve_msg2.out
cmp wiki.txt outB/received.txt && echo "  identical again: yes"
echo "end:"; for x in A B C; do echo "  $x $(./b store state $x | cut -c1-22)"; done
