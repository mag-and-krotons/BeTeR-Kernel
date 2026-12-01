# b: the kernel on raw symbols

**The specification is [SPEC.md](SPEC.md).** It defines every format, name, reading rule and exchange; a node built from it
alone interoperates with this one.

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
    ./basm program.b                             # the B assembly
    ./b count text.txt state.cnt                 # how often each symbol followed each arriving view (0..5 before)
    ./b send state.cnt message out.bm            # only the remainder travels; both states grow as it passes
    ./b receive state.cnt out.bm got             # refuses unless its state is the sender's
    ./b audit whole.bin source "text" pos        # where each observer of that symbol returns in the source
    ./b store add STORE text.txt                 # a source, named by the hash of its counts
    ./b node serve PORT STORE OUT                # wait for a peer: sync, then receive messages
    ./b node send HOST PORT STORE message        # sync, then send only the remainder; both states must agree
    ./b mediate X.bin Y.bin message out among:1 peak:1   # pass what closes under both systems' conditions
    ./b release STORE DIR [PARENT]               # B carries code: a manifest of SHA-256 names, itself a source
    ./b releases STORE                           # the releases a store holds, with their parents
    ./b rebuild STORE NAME OUT                   # check out, check every file, build, report the binaries' hashes
    ./b meet STORE [--listen [ADDR:]PORT --for SECONDS] [--as HOST:PORT] [--reach HOST:PORT]... [--reach-known]
    ./b mail STORE @ID file                      # mail is a source: it travels with whoever meets
    ./b inbox STORE   |   ./b id STORE           # a node's id is its public key; its secret stays in its store

## The B assembly (`basm`)

Every instruction is one operation of the kernel; nothing else is defined. Registers W0..W7 (wholes), S0..S7 (streams),
F (the closure flag), R (the symbol read).

    STREAM Sd "path"   TEXT Sd "text"   BUILD Wd Ss   WHOLE Wd "path"   SAVE Ws "path"
    MERGE Wd Wa Wb     DIFF Wd Wa Wb    READ Ws Sx pos   SAME Wa Wb   HASH Ws
    COND Wn among|peak k   MEDIATE Wx Wy Sm "prefix"
    COUNTS Cd Ss   CLOAD Cd "path"   SEND Cs Ss "out"   RECV Cs "in" Sd   AUDIT Ws Ss Sx pos
    PRINT "text"   SHOW   JMP L   JF L   JNF L   L:   HALT        ; comments

`sync.b`: two peers send each other only what the other lacks, check they are the same state, and branch on it.
`read.b`: read raw text from its dots against a whole built from raw text.

## Verified (`verify.sh`, `basm sync.b`)
- Against the Python circular reader (`reference_from_python.py`, run from BeTeR-GI): the whole of Webster as written
  (21,985,787 symbols, 133 distinct) builds in 115 s into **384 MB** (each view: its key, an offset, and one byte per
  symbol met); 200,000 raw Wikipedia symbols read in 2.4 s (4,800,000 acts); the signal is **identical on every symbol**.
- Two peers holding different texts (5.5 M symbols each, 172 MB wholes) exchange only their differences (103 MB each
  way): both reach the **same hash** (3e9d236e938c7436), equal to the merge in either order; applying again changes
  nothing. The same program written in B assembly reaches the same hash.
- **Only the remainder, on raw text** (`msg_test.sh`): 2,378,130 bytes of Wikipedia exactly as written, arithmetic-coded
  in integers against a count state; sender and receiver end on the same state hash; every round trip identical; a
  receiver with another state refuses.

  | state | bytes | bits per symbol |
  |---|---|---|
  | empty, growing with the message | **552,377** | 1.858 |
  | Webster's counts, growing | 611,640 | 2.057 |
  | Webster's counts, fixed | 1,044,188 | 3.513 |
  | bzip2 -9 / xz -9 / gzip -9 | 596,621 / 619,816 / 782,736 | |

  A state built only from the message itself reads it best: Webster's 1913 conventions (and WikiText's own spacing) are
  another system's definitions, and starting from them costs more than they give.
- **Nodes over TCP** (`node_test.sh`). A state is a set of sources, each named by its own hash; syncing sends only the
  sources the other lacks. Three stores, each holding two of three Webster sources, synced pairwise: all reach one state
  (bbbdddd93290c53a, three sources, none counted twice); a second sync sends nothing but its 36-byte greeting. Then
  2,378,130 bytes of Wikipedia travel as 611,640 bytes; the receiver's text is identical, and both nodes add it as a
  source and reach the same state (d54f9b282d8c8dad). Sent again, the same text costs 506,608 bytes, and the state does
  not change: a source already held is not added twice.
- **Mediation** (`med_test.sh`, `mediate.b`). Each system sets its own condition for reading a symbol (`among:k`: the
  symbol is among what at least k observers return; `peak:k`: and it stands at the peak). Every symbol of a message is
  read from its dot against both wholes; what closes under both passes, the rest returns to the sender marked by whose
  definitions it failed. A system with itself passes 100 %; to a system holding nothing, 0 %. A Wikipedia passage
  neither system has seen, between Webster (1913, raw) and Wikipedia (WikiText train), 30,000 symbols:

  | conditions | passes | fails only Webster's | fails only Wikipedia's | fails both |
  |---|---|---|---|---|
  | among:1, among:1 | 99.15 % | 0.85 % | 0 % | 0 % |
  | peak:1, peak:1 | 78.71 % | 17.22 % | 1.14 % | 2.93 % |

  Under `among`, everything returned is a convention Webster never used: WikiText's ` @-@ ` and ` @.@ `, em and en
  dashes, and its runs of spaces. Under `peak`, headings (`= = …`) and names (Luoyang, Hebei, Parry) return too.
- **Following held texts** (`follow_tests.sh`, `node_follow.sh`). Each source keeps its own text; syncing sends only
  the text, and the receiver derives the counts and accepts the source only if they hash to its name. When the last 12
  symbols (one closure) stand somewhere in a held text, or earlier in the message itself, the reading follows that place
  and raises what came next there to how often following has held, counted as the message passes, separately by
  match length, by whether the counts' own favourite agrees, and by how strongly the counts already expect it; it never
  lowers a symbol below the counts' own estimate. Every round trip identical; sender and receiver in the same state.

  | 2,378,130 bytes of Wikipedia | before following | following |
  |---|---|---|
  | from an empty state, growing | 552,377 | **542,747** |
  | from Webster's counts, growing | 611,640 | **587,699** |
  | the message twice over | | 543,491 (the second copy: 744 bytes) |
  | between two nodes holding Webster's three sources | 611,640 | 588,454 |
  | the same text again, between the same nodes | 506,608 | **141** |
  | bzip2 -9 / xz -9 | 596,621 / 619,816 | |

  `B_TRACE=1 b send …` shows, cell by cell, where following saved or cost bits; the first, cruder versions lost up to
  105,000 bits where short matches disagreed with the counts, and that is what the split by agreement and expectation
  removed.
- Open: between unrelated texts the differences are still 60 % of a whole: most long views are unique to one text.
- **B carries itself** (`self_test.sh`). SHA-256 is written from FIPS 180-4 and matches its five standard test vectors.
  A release is a manifest (`B release 1`, its parent, and each file's SHA-256, source name, size and path), itself a
  source; its SHA-256 is the release's name. A node with an empty store synced release 1 of B's own code over TCP
  (27 files, 28 sources), checked every file, and rebuilt it: the binaries' hashes equal those of a rebuild elsewhere
  (`b` 65582e29…, `basm` 831f7e5b…). Release 2 changed one file and names release 1 as parent: the next sync carried
  only 2 sources. A file tampered with in the store is caught at checkout, and the release is refused.
- **Seeding with nothing but a shell**: `seed.sh STORE RELEASE OUT` checks out a release using only `sha256sum`,
  verifying every file against the manifest; `make` then builds B. From B's store it rebuilt the same binaries
  (`b` 65582e29…, `basm` 831f7e5b…).
- **Equal nodes meeting** (`meet_test.sh`). No node serves and none must stay up: each decides whether to listen, for
  how long, and whom to reach. Once two meet, each does the same: says who it is, where it can be reached if it
  chooses, whom it knows and what it holds; each then sends what the other lacks as remainder against the sources both
  hold (the lower id sends first: a rule on content, not a role), and each leaves knowing everyone the other knew.
  P held a release of B and mail for R; P listened for 8 seconds, Q reached it, P stopped; later R listened, Q reached
  it. P and R were never online together, yet R received the release and P's mail (29 sources, 92,408 bytes of text,
  carried as about 33,600 bytes each hop), rebuilt the same binaries, and knew P's address. A second meeting sends only
  the greetings (634 bytes).
- **Each node's own key** (`sig_test.sh`, `tests/run.sh`). SHA-512 is written from FIPS 180-4, its constants generated
  from their definition by `gen_sha512_consts.py` (exact integer roots of the first primes); Ed25519 is written from
  RFC 8032, with d, the square root of -1 and the base point (y = 4/5) computed from their definitions. Both match the
  standard test vectors (SHA-512: four; Ed25519: RFC 8032 tests 1-3, and altered signatures or messages are refused).
  A node's id is its public key. Releases are signed by the node that makes them (the signature is its own source);
  mail is signed by its sender; at every meeting each side signs the other's fresh challenge with the key behind the
  id it claims. Carried from P to R through Q (never online together), R found P's release and mail valid, and caught
  both of Q's forgeries (a signature claiming P signed Q's release; a mail claiming to be from P): NOT VALID. Q,
  claiming P's id at a meeting, could not sign R's challenge, and the meeting stopped.
- **Off one machine** (`net_test.sh`). A node chooses where to listen (`--listen PORT`: every interface, IPv6 and IPv4
  together, else IPv4; or `--listen ADDR:PORT`) and what address to share (`--as`, or the address the machine faces
  outward with, found without sending a packet). Peers are reached by name or address, IPv4 or IPv6; an absent peer is
  given up after a few seconds, and a peer that vanishes ends its meeting cleanly. Over the machine's real address,
  Q met P and then R (reached by name); R learned P's real address through Q; the signed release arrived valid.
- **The specification, tested by a second implementation** (`SPEC.md`, `conformance.py`). A Python implementation of
  Sections 1-6, written from the specification alone, run against B's own store as made by the C program: all 55
  count files rebuilt byte for byte and every name reproduced; the state name reproduced (858f6ac897676240); all 167
  files in 5 releases matching their manifests; both signatures valid under an independent Ed25519; and a message coded
  by C against the whole store, following its held texts, decoded to the identical 7,241 symbols.
  Writing the specification found and fixed one real fault: nodes searched held texts in whatever order the operating
  system listed them, so two machines could follow different texts and disagree; sources are now always searched in
  ascending order of name. It also made exact a fact about B's names: B's FNV starting value is 1469598103934665603,
  not the standard FNV-1a basis; it has been in every name from the first version and is kept, now stated.
  Not yet covered by the second implementation: the meeting (Section 7).
- **A second node, meeting the first** (`pynode.py`). The Python implementation, given Ed25519 signing (matching RFC
  8032's test vector), message encoding and a store, met a C node over TCP: each proved its key to the other; each gave
  the source the other lacked as a remainder against the two they shared, and each decoded what the other coded; both
  given sources arrived identical, and both nodes ended on the same state (22539c1e4189a15b). Every section of the
  specification is now exercised by an implementation that shares no code with the reference.
- **Two equal implementations, and carrying across routers** (`pynode.py`, `router_test.sh`). The Python node is a full
  equal: it reaches or listens with the same meeting, keeps and shares its peers, and writes and verifies signed mail.
  Nodes behind routers can reach out but cannot be reached. A (C) and Z (Python), never reachable and never online
  together, exchanged signed mail both ways through a reachable C relay, each verifying the other's signature; A knows
  Z but holds no address for it, since Z never claimed one. Through a reachable Python relay, A's signed mail reached R
  (C), who never met A, and R and the relay ended on the same state (417af3ede19bac96).

