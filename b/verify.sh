#!/bin/sh
set -e
./b beat build whole_sym.bin whole5.bin
./b beat read whole5.bin test_sym.bin T.bin c5_S.bin
python3 -c "
import numpy as np
P=np.fromfile('python_S.bin',np.uint8).reshape(-1,134); C=np.fromfile('c5_S.bin',np.uint8).reshape(-1,256)
print('identical signal on every symbol:', bool(np.array_equal(P[:, :133], C[:, :133]) and (C[:,133:]==0).all()))"
./b build peer1.sym p1.bin >/dev/null; ./b build peer2.sym p2.bin >/dev/null
./b diff p1.bin p2.bin d12.bin >/dev/null; ./b diff p2.bin p1.bin d21.bin >/dev/null
./b apply p2.bin d12.bin p2s.bin >/dev/null; ./b apply p1.bin d21.bin p1s.bin >/dev/null; ./b merge p1.bin p2.bin m.bin >/dev/null
./b merge p2.bin p1.bin m21.bin >/dev/null; ./b apply p1s.bin d21.bin again.bin >/dev/null
echo "peer 1 synced $(./b hash p1s.bin) | peer 2 synced $(./b hash p2s.bin) | merge 1+2 $(./b hash m.bin) | merge 2+1 $(./b hash m21.bin) | again $(./b hash again.bin)"
echo "sizes: peer1 $(stat -c%s p1.bin) | sent 1->2 $(stat -c%s d12.bin) | sent 2->1 $(stat -c%s d21.bin) | synced $(stat -c%s m.bin)"
rm -f d12.bin d21.bin p1s.bin p2s.bin m21.bin again.bin
