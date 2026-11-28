# BeTeR Kernel

The reading kernel of the BeTeR structure in C99: no dependencies, integers only, about 300 lines.

- **band**: positions (n mod 3, n mod 4); walking; taking away by adding the rest of the lap
- **walk**: the 26 letters on the ladder; ℤ[ζ] with ζ⁴ = ζ² − 1; twists; exact arriving and leaving remainders (π away)
- **whole**: a book indexed by every observer's walk, saved as one versioned file and read in place (mmap).
  Adding text only adds; merging two wholes is a union, exact and independent of order
- **read**: the act. Every observer of a letter (every span inside its word with up to 4 letters each side, edges marked
  at silence, and the whole word) closes against the whole; their readings are superposed; the letter is read at the peak

## Build and use

    make
    ./beter build words.txt whole.bin        # one word per line; an empty line is an unknown word
    ./beter ask whole.bin qu_lity            # qu_lity -> a
    ./beter merge a.bin b.bin out.bin
    ./beter read whole.bin words.txt index.bin out.bin   # 26-letter signal for each listed letter
    ./beter band 13 - 6                      # (1, 3) = 7
    ./beter hash whole.bin                   # one exact name for the state of a whole
    ./beter audit whole.bin words.txt qu_lity    # where each observer's reading returns
    ./beter send whole.bin message.txt out.b     # only the remainder travels
    ./beter receive whole.bin out.b got.txt      # refuses unless its whole is the sender's
    ./beter beat send whole.bin message.txt out.b   # any command on the kernel's own clock

## Verified

- On Webster's Unabridged (3.19 million words), the kernel builds the whole in 47 s (66 MB on disk) and reads
  451,109 Wikipedia letters in 1 s.
- Its 26-letter signal is **identical, letter for letter, to the Python reference reader** of BeTeR-GI
  (`gi/superpose.py`) on all 451,109 letters. `tests_reference_from_python.py` produces the reference.
- A whole built from two halves and merged, in either order, is **byte-identical** to the whole built in one go.

## Measured (`run_tests.sh`), each run on the kernel's own clock (`beter beat <command>`)

The kernel's tick is one **act**: an observer closing against the whole. For a given whole and message the number of
acts is fixed on every machine; seconds are only the machine's own rhythm.

- **Reading reproduces the Python reader exactly**: 451,109 letters, identical 26-letter signal on every one;
  4,038,767 acts, 93.2 % closing; 3.10 million acts per second here.
- **Edge**: all of Webster (3.57 M words) is a 116 MB whole; the program is 30 KB; `ask qu_lity` is 15 acts.
- **Merge without coordination**: (1+2)+3, (3+2)+1, 2+(1+3) and the whole built at once share one hash
  (d9391da6ff30f096); a peer alone differs. Letters met merge as a union, how often they followed as a sum.
- **Audit**: `qu_lity -> a`, with the word where each observer returns.
- **Only the remainder**: 376,086 Wikipedia words sent against Webster and received **identical**, arithmetic-coded in
  integers. 3.032 bits per letter (word ends included): **656,493 bytes**, against 2,107,948 raw, gzip -9 664,172,
  xz -9 533,420, bzip2 -9 521,532. Sender and receiver beat the same 8,984,193 acts. A receiver holding a different
  whole refuses.

Licence: CC BY 4.0.
