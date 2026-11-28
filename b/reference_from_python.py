"""Reference for the b kernel: the circular reader's symbol streams and its signal for every read symbol."""
import numpy as np
src = open("circle.py").read()
src = src[:src.index("y = sym_t[T]; peak")]
exec(src)
import sys, os
out = (sys.argv[1] if len(sys.argv) > 1 else ".") + "/"
sym_w.astype(np.uint8).tofile(out + "whole_sym.bin"); sym_t.astype(np.uint8).tofile(out + "test_sym.bin")
T.astype(np.int64).tofile(out + "T.bin"); S.astype(np.uint8).tofile(out + "python_S.bin")
print("saved", M, "symbols met; gap id", GAP, "; S shape", S.shape)
