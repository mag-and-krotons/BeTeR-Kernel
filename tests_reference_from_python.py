"""Save the Python superposition reader's own result for every letter, for the C kernel to match exactly.
Run from inside BeTeR-GI (after ./fetch_data.sh): python3 path/to/tests_reference_from_python.py OUTDIR
Then: beter build OUTDIR/whole_words.txt whole.bin; beter read whole.bin OUTDIR/qwords.txt OUTDIR/index.bin c_S.bin;
and compare c_S.bin with OUTDIR/python_S.bin (26 bytes per letter)."""
import sys, os
OUT = sys.argv[1] if len(sys.argv) > 1 else "."
os.makedirs(OUT, exist_ok=True)
import numpy as np
exec(open("run_superpose.py").read().split("# the trained side")[0])
open(os.path.join(OUT, "whole_words.txt"), "w").write("\n".join(whole_words) + "\n")
open(os.path.join(OUT, "qwords.txt"), "w").write("\n".join(qwords) + "\n")
ALL.astype(np.int64).tofile(os.path.join(OUT, "index.bin"))
S.astype(np.uint8).tofile(os.path.join(OUT, "python_S.bin"))
log("saved", len(ALL), "letters")
