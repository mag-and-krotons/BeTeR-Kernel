# b: the kernel on raw symbols

No alphabet, no words, no case folding: any stream of bytes, closing on itself. Every symbol is read from its own dot
by 24 observers (a symbols before, b after, a, b <= 4, not both 0), superposed. Each whole keeps the order in which it
first met its symbols as the record of its own construction; the views themselves are exact, so merging stays exact
and independent of order.

    make
    ./b build text.txt whole.bin
    ./b ask whole.bin "the quality of" 6         # read the symbol at position 6 from its dot
    ./b diff mine.bin theirs.bin delta.bin       # what I hold that they lack: all that needs to travel
    ./b apply theirs.bin delta.bin synced.bin
    ./b hash whole.bin
    ./b beat <command>                           # on the kernel's own clock

## Verified
- Against the Python circular reader (`reference_from_python.py`, run from BeTeR-GI): the whole of Webster as written
  (21,985,787 symbols, 133 distinct) builds in 117 s; 200,000 raw Wikipedia symbols read in 3.1 s (4,800,000 acts);
  the signal is **identical on every symbol**.
- Two peers holding different texts (5.5 M symbols each) exchange only their differences: both reach the **same hash**
  (79604e89be7ce92c), equal to the merge of both; applying a difference again changes nothing (`sync_test.sh`).
- Open: a view costs 40 bytes on disk (its 256-symbol set), so wholes are large and differences between unrelated texts
  are 61 % of a whole. Compacting the sets is the next step.
