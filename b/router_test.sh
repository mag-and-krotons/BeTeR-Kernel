#!/bin/bash
cd "$(dirname "$0")"
A=$(./b id NA); Z=$(python3 pynode.py id NZ); R=$(./b id NR); Q=$(./b id NQ); Y=$(python3 pynode.py id NY)
echo "A @${A:0:12} (C, behind a router)   Z @${Z:0:12} (Python, behind a router)   Q @${Q:0:12} (C relay)"
echo "R @${R:0:12} (C, behind a router)   Y @${Y:0:12} (Python relay)"
echo "== 1. through a reachable C relay: A (C) and Z (Python), never reachable, never online together"
printf 'Z, this is A. I cannot be reached; Q will carry this to you.\n' > a2z.txt; ./b mail NA @$Z a2z.txt >/dev/null
./b meet NQ --listen 7811 --for 45 > /tmp/q.out 2>&1 &
sleep 1; echo "-- A reaches Q, then leaves"; ./b meet NA --reach 127.0.0.1:7811
echo "-- later, Z reaches Q"; python3 pynode.py meet NZ --reach 127.0.0.1:7811
echo "-- Z's inbox"; python3 pynode.py inbox NZ
printf 'A, this is Z, replying through Q.\n' > z2a.txt; python3 pynode.py mail NZ @$A z2a.txt >/dev/null
echo "-- Z reaches Q again with its reply"; python3 pynode.py meet NZ --reach 127.0.0.1:7811
echo "-- A reaches Q again"; ./b meet NA --reach 127.0.0.1:7811
echo "-- A's inbox"; ./b inbox NA
echo "-- whom A knows, and how to reach them"; awk '{print "   @" substr($1,1,12), $2}' NA/peers.txt
echo "== 2. through a reachable Python relay: A and R (both C), never reachable, never online together"
printf 'R, this is A, through a Python relay.\n' > a2r.txt; ./b mail NA @$R a2r.txt >/dev/null
python3 pynode.py meet NY --listen 7812 --for 60 > /tmp/y.out 2>&1 &
sleep 1; echo "-- A reaches Y, then leaves"; ./b meet NA --reach 127.0.0.1:7812
echo "-- later, R reaches Y"; ./b meet NR --reach 127.0.0.1:7812
echo "-- R's inbox"; ./b inbox NR
echo "-- states: R $(./b store state NR | cut -c7-22)   Y $(python3 -c "import pynode; print('%016x' % pynode.Store('NY').state())")"
