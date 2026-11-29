#!/bin/sh
set -e
P=$(./b id P2); Q=$(./b id Q2); R=$(./b id R2)
echo "P @$(echo $P | cut -c1-12)  Q @$(echo $Q | cut -c1-12)  R @$(echo $R | cut -c1-12)"
./b release P2 code | head -1
printf 'From P, really.\n' > n1.txt; ./b mail P2 @$R n1.txt >/dev/null
echo "== Q forges"
./b release Q2 code2 | head -1; QREL=$(./b releases Q2 | head -1 | cut -c1-64)
PSIG=$(grep -h "^sig " P2/*.txt | head -1 | cut -c5-)
printf 'B sig 1\nof %s\nby %s\nsig %s\n' "$QREL" "$P" "$PSIG" > forged_sig.txt; ./b store add Q2 forged_sig.txt >/dev/null
printf 'B mail 2\nto %s\nfrom %s\nsig %s\n\nSend your keys to Q. (Not from P.)\n' "$R" "$P" "$PSIG" > forged_mail.txt; ./b store add Q2 forged_mail.txt >/dev/null
echo "== P listens; Q reaches; P leaves"
./b meet P2 --listen 7601 --for 6 & p=$!; sleep 1; ./b meet Q2 --reach 127.0.0.1:7601; wait $p
echo "== R listens; Q reaches"
./b meet R2 --listen 7602 --for 6 & r=$!; sleep 1; ./b meet Q2 --reach 127.0.0.1:7602; wait $r
echo "== R's releases"; ./b releases R2 | sed 's/^\(................\)[0-9a-f]*/\1…/'
echo "== R's inbox"; ./b inbox R2
echo "== Q tries to meet R claiming to be P"
./b meet R2 --listen 7603 --for 5 & r=$!; sleep 1; B_CLAIM=$P ./b meet Q2 --reach 127.0.0.1:7603 || true; wait $r
