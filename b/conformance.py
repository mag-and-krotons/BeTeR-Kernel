"""Conformance: Sections 1-6 of SPEC.md, implemented in Python from the specification alone.
Usage: python3 conformance.py STORE [message.bm expected.txt]"""
import hashlib, os, struct, sys
from bisect import bisect_left

M64 = (1 << 64) - 1
BASIS, PRIME = 1469598103934665603, 0x100000001b3      # B's starting value (SPEC.md): not the standard FNV basis
def fnv(data, h=BASIS):
    for b in data: h = ((h ^ b) * PRIME) & M64
    return h

# ---- 1-2. views, counts, the count file, names
def key(s, a, t):
    k = a << 56
    for d in range(1, a + 1): k |= s[t - d] << (8 * (d - 1))
    return k
def counts(s):
    tables = []
    for a in range(6):
        c = {}
        for t in range(a, len(s)):
            kx = (key(s, a, t), s[t]); c[kx] = c.get(kx, 0) + 1
        items = sorted(c.items())
        K, O, S, C = [], [], [], []
        for (k, x), n in items:
            if not K or K[-1] != k: K.append(k); O.append(len(S))
            S.append(x); C.append(n)
        O.append(len(S)); tables.append((K, O, S, C))
    return tables
def count_file(tables):
    out = b"BCOUNT1\0" + struct.pack("<II", 6, 0)
    for K, O, S, C in tables: out += struct.pack("<QQ", len(K), len(S))
    for K, O, S, C in tables:
        body = struct.pack("<%dQ" % len(K), *K) + struct.pack("<%dI" % len(C), *C) + struct.pack("<%dI" % len(O), *O) + bytes(S)
        out += body + b"\0" * ((8 - len(body) % 8) % 8)
    return out
def name_of(tables):
    h = BASIS
    for K, O, S, C in tables:
        h = fnv(struct.pack("<QQ", len(K), len(S)), h)
        h = fnv(struct.pack("<%dQ" % len(K), *K), h); h = fnv(struct.pack("<%dI" % len(O), *O), h)
        h = fnv(bytes(S), h); h = fnv(struct.pack("<%dI" % len(C), *C), h)
    return h

# ---- 3. states
def state_name(names):
    return fnv(b"".join(struct.pack("<Q", n) for n in sorted(set(names))))

# ---- 4. reading
TOTAL, ROOM, CLOSE = 1 << 20, (1 << 20) - 256, 12
def h12(m, p): return fnv(bytes(m[p - CLOSE:p]))
class Reader:
    def __init__(self, sources):                               # sources: [(name, text, tables)] in any order
        self.sources = sorted(sources)                         # ascending by name
        self.merged = [{} for _ in range(6)]                   # per order: key -> {symbol: count}, summed over sources
        for _, _, tables in self.sources:
            for a, (K, O, S, C) in enumerate(tables):
                for i, k in enumerate(K):
                    d = self.merged[a].setdefault(k, {})
                    for j in range(O[i], O[i + 1]): d[S[j]] = d.get(S[j], 0) + C[j]
        self.index = []
        for _, text, _ in self.sources:
            pairs = sorted((h12(text, p), p) for p in range(CLOSE, len(text)))
            hs, ps = [], []
            for h, p in pairs:
                if not hs or hs[-1] != h: hs.append(h); ps.append(p)
            self.index.append((text, hs, ps))
    def freq(self, m, t, grow):
        F, S = [1] * 256, 256
        for a in range(0, min(5, t) + 1):
            k = key(m, a, t); c = dict(self.merged[a].get(k, {}))
            for x, n in grow.get((a, k), {}).items(): c[x] = c.get(x, 0) + n
            N, u = sum(c.values()), len(c)
            if not N: continue
            T = (N + u) * S
            F = [1 + (c.get(x, 0) * S + u * F[x]) * ROOM // T for x in range(256)]; S = sum(F)
        return F
def lean(F, fo):
    if not fo["L"] or fo["p"] >= fo["lim"]: return F
    y = fo["text"][fo["p"]]; S = sum(F); top = max(range(256), key=lambda x: (F[x], -x))
    wy = F[y] * ROOM // S; band = min(3, 4 * wy // ROOM); bucket = min(7, (fo["L"] - CLOSE) // 4)
    fo["at"] = (2 * bucket + (top == y)) * 4 + band
    W = ROOM * (fo["hit"][fo["at"]] + 1) // (fo["tried"][fo["at"]] + 2)
    if W <= wy: return F
    R, So = ROOM - W, S - F[y]
    G = [1 + (F[x] * R // So if So else 0) if x != y else 0 for x in range(256)]
    G[y] = min(W, TOTAL - (sum(G) - G[y])); return G
def step_follow(fo, seen, reader, m, t):
    ok = False
    if fo["L"] and fo["p"] < fo["lim"]:
        ok = fo["text"][fo["p"]] == m[t]; fo["tried"][fo["at"]] += 1; fo["hit"][fo["at"]] += ok
    if ok:
        fo["p"] += 1
        if fo["L"] < 1000: fo["L"] += 1
    else: fo["L"] = 0
    if t + 1 < CLOSE: return
    h = h12(m, t + 1)
    if not fo["L"]:
        q = seen.get(h)
        if q and bytes(m[q - CLOSE:q]) == bytes(m[t + 1 - CLOSE:t + 1]):
            fo.update(text=m, p=q, L=CLOSE, own=True)
        else:
            for text, hs, ps in reader.index:
                i = bisect_left(hs, h)
                if i < len(hs) and hs[i] == h and text[ps[i] - CLOSE:ps[i]] == bytes(m[t + 1 - CLOSE:t + 1]):
                    fo.update(text=text, p=ps[i], L=CLOSE, own=False, lim=len(text)); break
    if fo["L"] and fo.get("own"): fo["lim"] = t + 1
    seen[h] = t + 1

# ---- 5. messages: decoding
HALF, Q1, Q3 = 1 << 31, 1 << 30, 3 << 30
def decode(reader, data):
    assert data[:2] == b"BM"; grow_on = data[2]; st, n = struct.unpack("<QQ", data[3:19])
    assert st == state_name([nm for nm, _, _ in reader.sources]), "not read against this state: refused"
    bits = data[19:]; pos = [0]
    def bit():
        i = pos[0]; pos[0] += 1
        return (bits[i >> 3] >> (7 - (i & 7))) & 1 if (i >> 3) < len(bits) else 0
    low, high, value = 0, (1 << 32) - 1, 0
    for _ in range(32): value = value << 1 | bit()
    m, grow, seen = bytearray(), {}, {}
    fo = dict(L=0, p=0, lim=0, text=b"", at=0, hit=[0] * 64, tried=[0] * 64, own=False)
    for t in range(n):
        F = lean(reader.freq(m, t, grow if grow_on else {}), fo)
        cum = [0]
        for f in F: cum.append(cum[-1] + f)
        T = cum[256]; r = high - low + 1; count = ((value - low + 1) * T - 1) // r
        x = 0
        while x < 255 and cum[x + 1] <= count: x += 1
        high = low + r * cum[x + 1] // T - 1; low = low + r * cum[x] // T
        while True:
            if high < HALF: pass
            elif low >= HALF: low -= HALF; high -= HALF; value -= HALF
            elif low >= Q1 and high < Q3: low -= Q1; high -= Q1; value -= Q1
            else: break
            low <<= 1; high = high << 1 | 1; value = value << 1 | bit()
        m.append(x)
        if grow_on:
            for a in range(0, min(5, t) + 1):
                d = grow.setdefault((a, key(m, a, t)), {}); d[x] = d.get(x, 0) + 1
        step_follow(fo, seen, reader, m, t)
    return bytes(m)

# ---- 6. Ed25519 verification (RFC 8032, 5.1.7), with integers
P = 2 ** 255 - 19; L_ = 2 ** 252 + 27742317777372353535851937790883648493
D = -121665 * pow(121666, P - 2, P) % P; I = pow(2, (P - 1) // 4, P)
def xrecover(y, sign):
    u, v = (y * y - 1) % P, (D * y * y + 1) % P
    x = u * pow(v, 3, P) * pow(u * pow(v, 7, P), (P - 5) // 8, P) % P
    if v * x * x % P == (-u) % P: x = x * I % P
    if v * x * x % P != u % P: return None
    if x == 0 and sign: return None
    return P - x if (x & 1) != sign else x
By = 4 * pow(5, P - 2, P) % P; B = (xrecover(By, 0), By, 1, xrecover(By, 0) * By % P)
def add(p, q):
    x1, y1, z1, t1 = p; x2, y2, z2, t2 = q
    a = (y1 - x1) * (y2 - x2) % P; b = (y1 + x1) * (y2 + x2) % P; c = 2 * t1 * t2 * D % P; d = 2 * z1 * z2 % P
    e, f, g, h = b - a, d - c, d + c, b + a
    return (e * f % P, g * h % P, f * g % P, e * h % P)
def mul(s, p):
    q = (0, 1, 1, 0)
    while s:
        if s & 1: q = add(q, p)
        p = add(p, p); s >>= 1
    return q
def enc(p):
    x, y, z, _ = p; zi = pow(z, P - 2, P); x, y = x * zi % P, y * zi % P
    return int.to_bytes(y | ((x & 1) << 255), 32, "little")
def dec(b):
    y = int.from_bytes(b, "little"); sign = y >> 255; y &= (1 << 255) - 1
    if y >= P: return None
    x = xrecover(y, sign); return None if x is None else (x, y, 1, x * y % P)
def verify(pk, msg, sig):
    A = dec(pk)
    if A is None or len(sig) != 64: return False
    Rb, s = sig[:32], int.from_bytes(sig[32:], "little")
    if s >= L_: return False
    k = int.from_bytes(hashlib.sha512(Rb + pk + msg).digest(), "little") % L_
    return enc(mul(s, B)) == enc(add(dec(Rb) or (0, 1, 1, 0), mul(k, A)))

# ---- running it against a store
def main(store, msg=None, expected=None):
    files = sorted(f[:-4] for f in os.listdir(store) if f.endswith(".txt") and len(f) == 20)
    sources, bad = [], 0
    for nm in files:
        text = open(os.path.join(store, nm + ".txt"), "rb").read(); tables = counts(text)
        same_file = count_file(tables) == open(os.path.join(store, nm + ".cnt"), "rb").read()
        same_name = "%016x" % name_of(tables) == nm
        bad += (not same_file) + (not same_name); sources.append((int(nm, 16), text, tables))
    print(f"{len(files)} sources: count files rebuilt byte for byte and names reproduced, mismatches {bad}")
    print(f"state name {state_name([n for n, _, _ in sources]):016x}")
    texts = {"%016x" % n: t for n, t, _ in sources}; rel = sig_ok = sig_bad = files_ok = files_bad = 0; names = {}
    for nm, t in texts.items():
        if t.startswith(b"B release 1\n"):
            rel += 1; names[hashlib.sha256(t).hexdigest()] = t
            for line in t.decode().splitlines():
                if line.startswith("file "):
                    _, h, src, size, path = line.split(" ", 4); body = texts.get(src)
                    ok = body is not None and hashlib.sha256(body).hexdigest() == h and len(body) == int(size)
                    files_ok += ok; files_bad += not ok
    for nm, t in texts.items():
        if t.startswith(b"B sig 1\n"):
            f = dict(l.split(" ", 1) for l in t.decode().splitlines()[1:])
            ok = f["of"] in names and verify(bytes.fromhex(f["by"]), names[f["of"]], bytes.fromhex(f["sig"]))
            sig_ok += ok; sig_bad += not ok
    print(f"{rel} releases: {files_ok} files match their manifests, {files_bad} do not; signatures valid {sig_ok}, not valid {sig_bad}")
    if msg:
        got = decode(Reader(sources), open(msg, "rb").read())
        print("message decoded:", len(got), "symbols;", "identical to the text" if got == open(expected, "rb").read() else "DIFFERENT")

if __name__ == "__main__":
    main(*sys.argv[1:])
