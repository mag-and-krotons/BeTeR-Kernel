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

## Verified

- On Webster's Unabridged (3.19 million words), the kernel builds the whole in 47 s (66 MB on disk) and reads
  451,109 Wikipedia letters in 1 s.
- Its 26-letter signal is **identical, letter for letter, to the Python reference reader** of BeTeR-GI
  (`gi/superpose.py`) on all 451,109 letters. `tests_reference_from_python.py` produces the reference.
- A whole built from two halves and merged, in either order, is **byte-identical** to the whole built in one go.

Licence: CC BY 4.0.
