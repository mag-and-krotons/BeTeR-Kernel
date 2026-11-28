#!/bin/sh
set -e
./b build peer1.sym p1.bin; ./b build peer2.sym p2.bin
./b diff p1.bin p2.bin d12.bin; ./b diff p2.bin p1.bin d21.bin
./b apply p2.bin d12.bin p2s.bin; ./b apply p1.bin d21.bin p1s.bin
./b merge p1.bin p2.bin m.bin
echo "peer 1 after sync:  $(./b hash p1s.bin)"
echo "peer 2 after sync:  $(./b hash p2s.bin)"
echo "merge of both:      $(./b hash m.bin)"
./b apply p1s.bin d21.bin again.bin >/dev/null; echo "difference applied a second time: $(./b hash again.bin)"
echo "sizes: peer1 $(stat -c%s p1.bin) | peer2 $(stat -c%s p2.bin) | sent 1->2 $(stat -c%s d12.bin) | sent 2->1 $(stat -c%s d21.bin) | synced $(stat -c%s m.bin)"
