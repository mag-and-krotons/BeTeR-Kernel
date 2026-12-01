"""A second B node, in Python, from SPEC.md: Ed25519 signing, message encoding, a store, and the meeting (Section 7).
Usage: python3 pynode.py STORE HOST:PORT        reach a node and meet it"""
import hashlib, os, socket, struct, sys
import conformance as C

# ---- Ed25519 signing (RFC 8032, 5.1.5-5.1.6), with integers
def expand(seed):
    h = hashlib.sha512(seed).digest(); a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8; a |= 1 << 254
    return a, h[32:]
def public(seed): return C.enc(C.mul(expand(seed)[0], C.B))
def sign(seed, msg):
    a, prefix = expand(seed); A = C.enc(C.mul(a, C.B))
    r = int.from_bytes(hashlib.sha512(prefix + msg).digest(), "little") % C.L_; R = C.enc(C.mul(r, C.B))
    k = int.from_bytes(hashlib.sha512(R + A + msg).digest(), "little") % C.L_
    return R + int.to_bytes((r + k * a) % C.L_, 32, "little")

# ---- encoding a message (Section 5), the mirror of conformance.decode
def encode(reader, m, grow_on=1):
    out_bits = []; low, high, pend = 0, (1 << 32) - 1, 0
    def emit(b):
        nonlocal pend
        out_bits.append(b); out_bits.extend([1 - b] * pend); pend = 0
    grow, seen = {}, {}
    fo = dict(L=0, p=0, lim=0, text=b"", at=0, hit=[0] * 64, tried=[0] * 64, own=False)
    for t in range(len(m)):
        F = C.lean(reader.freq(m, t, grow if grow_on else {}), fo)
        cl = sum(F[:m[t]]); T = sum(F); r = high - low + 1
        high = low + r * (cl + F[m[t]]) // T - 1; low = low + r * cl // T
        while True:
            if high < C.HALF: emit(0)
            elif low >= C.HALF: emit(1); low -= C.HALF; high -= C.HALF
            elif low >= C.Q1 and high < C.Q3: pend += 1; low -= C.Q1; high -= C.Q1
            else: break
            low <<= 1; high = high << 1 | 1
        if grow_on:
            for a in range(0, min(5, t) + 1):
                d = grow.setdefault((a, C.key(m, a, t)), {}); d[m[t]] = d.get(m[t], 0) + 1
        C.step_follow(fo, seen, reader, m, t)
    pend += 1; emit(0 if low < C.Q1 else 1)
    while len(out_bits) % 8: out_bits.append(0)
    body = bytes(int("".join(map(str, out_bits[i:i + 8])), 2) for i in range(0, len(out_bits), 8))
    st = C.state_name([nm for nm, _, _ in reader.sources])
    return b"BM" + bytes([grow_on]) + struct.pack("<QQ", st, len(m)) + body

# ---- a store (Section 6)
class Store:
    def __init__(self, path):
        self.path = path; os.makedirs(path, exist_ok=True); self.src = {}
        for f in sorted(os.listdir(path)):
            if f.endswith(".txt") and len(f) == 20:
                text = open(os.path.join(path, f), "rb").read(); tables = C.counts(text)
                if "%016x" % C.name_of(tables) == f[:-4]: self.src[int(f[:-4], 16)] = (text, tables)
        kp = os.path.join(path, "node.key")
        if not os.path.exists(kp): open(kp, "w").write(os.urandom(32).hex() + "\n"); os.chmod(kp, 0o600)
        self.seed = bytes.fromhex(open(kp).read().strip()); self.id = public(self.seed).hex()
    def add(self, text):
        tables = C.counts(text); name = C.name_of(tables)
        open(os.path.join(self.path, "%016x.txt" % name), "wb").write(text)
        open(os.path.join(self.path, "%016x.cnt" % name), "wb").write(C.count_file(tables))
        self.src[name] = (text, tables); return name
    def state(self): return C.state_name(list(self.src))

# ---- the meeting (Section 7)
def rd(s, n):
    b = b""
    while len(b) < n:
        c = s.recv(n - len(b))
        if not c: raise ConnectionError("closed")
        b += c
    return b
def meet(store, host, port):
    s = socket.create_connection((host, port), timeout=60)
    mine = os.urandom(32); s.sendall(mine); theirs_c = rd(s, 32)                                  # 1. challenge
    ids = sorted(store.src)
    s.sendall(store.id.encode() + b"\0" * 96 + struct.pack("<I", 0) + struct.pack("<I", len(ids)) + b"".join(struct.pack("<Q", i) for i in ids))
    them = rd(s, 64).decode(); rd(s, 96); k = struct.unpack("<I", rd(s, 4))[0]; peers = rd(s, 161 * k)   # 2. greeting
    n = struct.unpack("<I", rd(s, 4))[0]; their_ids = set(struct.unpack("<%dQ" % n, rd(s, 8 * n)))
    s.sendall(sign(store.seed, theirs_c + store.id.encode() + them.encode()))                   # 3. proof
    their_sig = rd(s, 64)
    if not C.verify(bytes.fromhex(them), mine + them.encode() + store.id.encode(), their_sig):
        print("the other node could not prove its key: meeting stopped"); return
    print(f"  met @{them[:12]} (proved)")
    shared = [(i, store.src[i][0], store.src[i][1]) for i in ids if i in their_ids]
    reader = C.Reader(shared) if shared else C.Reader([])
    gave = got = 0
    def give():
        nonlocal gave
        for i in ids:
            if i in their_ids: continue
            msg = encode(reader, store.src[i][0]); s.sendall(struct.pack("<QQ", i, len(msg)) + msg); gave += 1
        s.sendall(struct.pack("<Q", 0))
    def take():
        nonlocal got
        while True:
            i = struct.unpack("<Q", rd(s, 8))[0]
            if not i: return
            ln = struct.unpack("<Q", rd(s, 8))[0]; text = C.decode(reader, rd(s, ln))
            if C.name_of(C.counts(text)) != i: print("  a source that does not give its name: refused"); continue
            store.add(text); got += 1
    if store.id < them: give(); take()                                                           # 4. exchange
    else: take(); give()
    s.close()
    print(f"  gave {gave}, got {got} sources; state now {store.state():016x}; peers the other knew: {k}")

if __name__ == "__main__":
    st = Store(sys.argv[1]); h, p = sys.argv[2].rsplit(":", 1)
    print(f"python node @{st.id[:12]} holding {len(st.src)} sources, state {st.state():016x}")
    meet(st, h, int(p))
