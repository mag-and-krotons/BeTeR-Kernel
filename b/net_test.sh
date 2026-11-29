#!/bin/sh
echo "== P listens on every interface, sharing the address B finds"
./b meet P3 --listen 7701 --for 6 & p=$!; sleep 1
echo "== Q reaches P at the machine's real address"
./b meet Q3 --reach 192.0.2.2:7701; wait $p
echo "== R listens; Q reaches it by name"
./b meet R3 --listen 7702 --for 6 & r=$!; sleep 1
./b meet Q3 --reach localhost:7702; wait $r
echo "== R knows:"; awk '{print "  @" substr($1,1,12), $2}' R3/peers.txt
echo "== Q reaches for an address where no one is"
s=$(date +%s); ./b meet Q3 --reach 192.0.2.99:7799; echo "  (gave up after $(( $(date +%s) - s )) s)"
echo "== Q meets a peer that hangs up at once"
python3 -c "
import socket; s=socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('0.0.0.0', 7703)); s.listen(1)
c,_=s.accept(); c.close(); s.close()" & h=$!; sleep 1
./b meet Q3 --reach 192.0.2.2:7703; wait $h
echo "== R's releases and inbox, carried over the real address"
./b releases R3 | sed 's/^\(................\)[0-9a-f]*/\1…/' | head -3; ./b inbox R3 | head -2
