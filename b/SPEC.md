# B: specification

Version 1. This document defines everything two nodes must agree on to interoperate: how sources are counted and
named, how a state is named, how a message is read and coded, how releases, signatures and mail are written, and the
meeting between two nodes. A node built from this document alone must produce the same bytes as the reference
implementation (`b`, C99) and accept the same bytes from it.

Throughout: integers on the wire and in files are **little-endian**; hexadecimal is **lowercase**; `FNV(h, bytes)`
is 64-bit FNV-1a continuing from `h` (for each byte: `h = (h XOR byte) · 0x100000001b3`, modulo 2⁶⁴), and
`FNV(bytes)` starts from **B's starting value 1469598103934665603** (`0x14650fb0739d0383`). This is *not* the
standard FNV-1a offset basis (14695981039346656037, `0xcbf29ce484222325`), from which it differs by a dropped
final digit; B has used it from its first version, every name in every store depends on it, and it is kept.

## 1. Symbols and views

A text is a sequence of bytes `s[0..n)`. Every byte value is a symbol; there is no alphabet.

The **view of order a** (0 ≤ a ≤ 5) at position t (with t ≥ a) is the 64-bit key

    key(a, t) = (a << 56) | Σ_{d=1..a} s[t−d] << (8·(d−1))

so the symbol just before t is in the lowest byte. A view looks back only within its own text.

## 2. Sources and their counts

A **source** is a text. Its **counts** are, for each order a = 0..5, the number of times each symbol `s[t]` followed
each view `key(a, t)`, over every t with a ≤ t < n.

**Tables.** For each order the counts form a table: the distinct keys in increasing order; for each key, its
symbols in increasing order, each with its count (≥ 1). Write, per order: `n_a` keys `K[0..n_a)`; `m_a` (key, symbol)
entries with symbols `S[0..m_a)` and counts `C[0..m_a)` in key-then-symbol order; offsets `O[0..n_a]` with `O[i]` the
index of key i's first entry and `O[n_a] = m_a`.

**File** `<name>.cnt` (the counts as stored):

    "BCOUNT1\0"                     8 bytes
    orders = 6                      u32
    0                               u32
    for a = 0..5:  n_a u64, m_a u64
    for a = 0..5:  K u64 × n_a, C u32 × m_a, O u32 × (n_a+1), S u8 × m_a,
                   then zero bytes to pad (8·n_a + 4·(n_a+1) + 5·m_a) up to a multiple of 8

**Name.** A source's name is the 64-bit hash of its counts, written as 16 hexadecimal digits:

    h = offset basis
    for a = 0..5:  h = FNV(h, n_a as u64); h = FNV(h, m_a as u64); h = FNV(h, K); h = FNV(h, O); h = FNV(h, S); h = FNV(h, C)

Note the order K, O, S, C in the hash differs from the order K, C, O, S in the file.

A source is accepted only if the counts recomputed from its text give its name. FNV names detect accidents, not
forgery; releases (Section 6) name content with SHA-256.

## 3. States

A **state** is a set of sources. Its name: sort the distinct source names as unsigned 64-bit integers, then
`FNV(name₁ as u64 ‖ name₂ as u64 ‖ …)`. Merging states is the union of their sources; a source both hold is held once.

Where a node uses its sources in order (Section 5, following), the order is **ascending by name**.

## 4. Reading: frequencies for the next symbol

To code symbol t of a message `m` against a state, a node computes 256 integer frequencies F, summing to at most
2²⁰, from the counts of every source in the state plus the message's own growth (Section 4.2):

    F[x] = 1 for all x;  S = 256
    for a = 0 .. min(5, t):
        k = key(a, t) over m
        c[x] = Σ over sources of the count of (k, x)  +  growth count of (k, x)
        N = Σ c[x];  u = number of x with c[x] > 0
        if N = 0: continue
        T = (N + u) · S
        for every x:  F[x] = 1 + ⌊ (c[x]·S + u·F[x]) · (2²⁰ − 256) / T ⌋      (64-bit unsigned arithmetic)
        S = Σ F[x]

### 4.1 Following a held text

Let `CLOSE = 12` and `h12(p)` be FNV of the 12 bytes ending just before position p.

* **Source index.** For each source text X: the pairs `(h12(p), p)` for 12 ≤ p < |X|, sorted by hash then
  position; for each hash keep only the first (smallest p).
* **Message index.** As the message passes, after symbol t (once t + 1 ≥ 12) record `h12(t+1) → t+1`, replacing
  any earlier entry for the same hash (the most recent place).
* **The follow** is (text, position p, length L, limit), with L = 0 meaning none. Statistics `hit[64]`, `tried[64]`
  start at zero.

After symbol t has been coded (or decoded), in this order:

1. If L > 0 and p < limit: let `ok = (text[p] = m[t])`; `tried[at] += 1`; if ok, `hit[at] += 1`.
2. If ok: p += 1, and L += 1 if L < 1000. Otherwise L = 0.
3. If t + 1 < 12, stop. Else let h = h12(t+1) over m.
4. If L = 0: look up h in the message index (the lookup is done **before** step 5 records the current place). If a
   place q is found and the 12 bytes before q equal the 12 bytes before t + 1, follow the message itself: text = m,
   p = q, L = 12. Otherwise search the sources in ascending order of name; in each, find the first index entry with
   hash h; if its 12 preceding bytes equal those before t + 1, follow that text at that entry's position with
   L = 12 and stop searching.
5. If the followed text is the message itself, its limit is t + 1; for a source, its length.
6. Record h → t + 1 in the message index.

**The lean.** Before coding symbol t, if L > 0 and p < limit, adjust F (computed above): let y = text[p],
`room = 2²⁰ − 256`, `S = Σ F`, top = the smallest x with the largest F[x];
`wy = ⌊F[y]·room / S⌋`; `band = min(3, ⌊4·wy / room⌋)`; `bucket = min(7, ⌊(L − 12)/4⌋)`;
`at = (2·bucket + [top = y])·4 + band`; `W = ⌊room·(hit[at]+1) / (tried[at]+2)⌋`.
If W ≤ wy, leave F. Otherwise, with `R = room − W` and `So = S − F[y]`: for every x ≠ y,
`F[x] = 1 + ⌊F[x]·R / So⌋` (or 1 if So = 0); then `F[y] = min(W, 2²⁰ − Σ_{x≠y} F[x])`.

### 4.2 Growth

After symbol t is coded, both sides add it: for each a = 0..min(5, t), the count of `(key(a, t), m[t])` in the
growth increases by 1. Growth counts are added to source counts in Section 4. A message without growth uses none.

## 5. Messages

A **message** codes a text against a state. File or wire form:

    "BM"                 2 bytes
    grow                 1 byte (1: growth on, 0: off)
    state name           u64
    n                    u64, the number of symbols
    the coded bits       MSB first in each byte; the final byte padded with zero bits

**Coding** is 32-bit integer arithmetic coding (Witten, Neal, Cleary). With `HALF = 2³¹`, `Q1 = 2³⁰`, `Q3 = 3·2³⁰`,
`low = 0`, `high = 2³² − 1`, `pending = 0`; for each symbol with cumulative range [cl, ch) of total T (from F, in
increasing symbol order):

    r = high − low + 1;  high = low + ⌊r·ch/T⌋ − 1;  low = low + ⌊r·cl/T⌋
    loop:
        if high < HALF:                  emit 0, then `pending` 1s
        else if low ≥ HALF:              emit 1, then `pending` 0s;  low −= HALF; high −= HALF
        else if low ≥ Q1 and high < Q3:  pending += 1;  low −= Q1; high −= Q1
        else: break
        low = 2·low;  high = 2·high + 1

At the end: pending += 1; emit 0 then `pending` 1s if low < Q1, else 1 then `pending` 0s; pad to a byte with 0s.

**Decoding** reads the first 32 bits into `value` (bits past the end read as 0). For each symbol: `r` as above,
`count = ⌊((value − low + 1)·T − 1) / r⌋`; the symbol is the x with `cum[x] ≤ count < cum[x+1]`; update low and
high as above; then the same loop without emitting, also subtracting HALF or Q1 from `value` and shifting in the
next bit.

A receiver whose state name differs from the message's refuses it.

## 6. Stores, releases, signatures, mail

A **store** is a directory: for each source, `<name>.txt` (its text) and `<name>.cnt` (its counts). Optional:
`node.key` (the node's Ed25519 seed, 64 hex digits, readable only by its owner), `node.id`, `peers.txt`.

A **release** is a source whose text is a manifest:

    B release 1
    parent <release name, or "none">
    file <sha256 of the file, hex> <source name> <size in bytes> <path>     (one line per file, sorted by path, bytewise)

Its **release name** is the SHA-256 of the manifest's text, in hexadecimal. A file is valid only if its source's
text has that SHA-256 and that size.

A **signature** is a source whose text is

    B sig 1
    of <release name>
    by <public key, hex>
    sig <Ed25519 signature of the manifest's text, hex>

**Mail** is a source whose text is

    B mail 2
    to <recipient's public key, hex, or a prefix of it>
    from <sender's public key, hex>
    sig <Ed25519 signature, hex>
    (empty line)
    <body>

The signature covers `"to <to>\nfrom <from>\n\n" ‖ body`.

**Keys.** Ed25519 as in RFC 8032. A node's **id** is its public key in hexadecimal (64 digits).

## 7. The meeting

Two nodes connected by a byte stream do exactly the same, in this order. "Write then read" means each side writes its
whole item before reading the other's.

1. **Challenge.** Each writes 32 random bytes, then reads the other's.
2. **Greeting.** Each writes, then reads:

       id            64 bytes, ASCII hex
       address       96 bytes, ASCII, zero-padded (empty if not reachable)
       peers         u32 count, then for each: id 65 bytes (64 hex + one zero byte), address 96 bytes zero-padded
       sources       u32 count, then each source name as u64

3. **Proof.** Each writes the Ed25519 signature, by its key, of
   `other's challenge (32) ‖ own id (64) ‖ other's id (64)`, then reads the other's and verifies it against the id
   the other claimed, with the message `own challenge ‖ other's id ‖ own id`. If it fails, the meeting stops.
4. **Exchange.** The shared state is the set of sources both hold. The node whose id is smaller (bytewise, as hex
   text) gives first; then the other. To give: for each source the other lacks, in ascending order of name, write
   `name u64, length u64`, then a message (Section 5) carrying the source's text, coded against the shared state with
   growth on and following over the shared sources' texts. Then write `0 u64`. To take: read until a zero name;
   decode each message against the shared state; accept the source only if its recomputed counts give its name.
5. **Peers.** Each adds the other, and every peer the other listed, to its own list.

## 8. Conformance

`conformance.py` implements Sections 1-6 independently in Python, from this document alone. Run against a store
made by the reference implementation, it must: rebuild every `.cnt` file byte for byte from its `.txt`; reproduce
every source name and the state name; verify every manifest's SHA-256 values, sizes and source names; verify every
signature; and decode a message coded by the reference implementation against the whole store, following its held
texts, to the identical text.

`pynode.py` adds Ed25519 signing, message encoding and a store, and implements the meeting (Section 7). A Python node
meeting a reference node must: prove its key and accept the other's proof; give, coded against the shared state, every
source the other lacks, and decode every source it lacks; and end, as the other does, on the same state name.
