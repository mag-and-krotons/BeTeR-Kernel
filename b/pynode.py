"""A second B node, in Python, from SPEC.md: Ed25519 signing, message encoding, a store, and the meeting (Section 7).
Usage: python3 pynode.py meet STORE [--listen PORT --for S] [--reach HOST:PORT]... | mail STORE @ID file | inbox STORE | id STORE"""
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
def read_peers(store):
    p = os.path.join(store.path, "peers.txt"); out = {}
    if os.path.exists(p):
        for line in open(p):
            f = line.split()
            if len(f) == 2: out[f[0]] = f[1]
    return out
def write_peers(store, peers):
    with open(os.path.join(store.path, "peers.txt"), "w") as f:
        for i, a in peers.items(): f.write(f"{i} {a or '-'}\n")
def meet_on(s, store, myaddr=""):
    peers = read_peers(store)
    mine = os.urandom(32); s.sendall(mine); theirs_c = rd(s, 32)                                  # 1. challenge
    ids = sorted(store.src)
    plist = b"".join(i.encode()[:64].ljust(65, b"\0") + (a if a != "-" else "").encode()[:95].ljust(96, b"\0") for i, a in peers.items())
    s.sendall(store.id.encode() + myaddr.encode()[:95].ljust(96, b"\0") + struct.pack("<I", len(peers)) + plist
              + struct.pack("<I", len(ids)) + b"".join(struct.pack("<Q", i) for i in ids))
    them = rd(s, 64).decode(); taddr = rd(s, 96).split(b"\0")[0].decode()                        # 2. greeting
    k = struct.unpack("<I", rd(s, 4))[0]; raw = rd(s, 161 * k)
    theirs_peers = [(raw[161 * j:161 * j + 64].decode(), raw[161 * j + 65:161 * j + 161].split(b"\0")[0].decode()) for j in range(k)]
    n = struct.unpack("<I", rd(s, 4))[0]; their_ids = set(struct.unpack("<%dQ" % n, rd(s, 8 * n)))
    s.sendall(sign(store.seed, theirs_c + store.id.encode() + them.encode()))                   # 3. proof
    if not C.verify(bytes.fromhex(them), mine + them.encode() + store.id.encode(), rd(s, 64)):
        print(f"  @{them[:12]} could not prove its key: meeting stopped"); return
    shared = [(i, store.src[i][0], store.src[i][1]) for i in ids if i in their_ids]
    reader = C.Reader(shared); gave = got = 0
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
    for pid, pa in [(them, taddr)] + theirs_peers:                                              # 5. peers
        if pid == store.id: continue
        if pid not in peers or (pa and pa != "-"): peers[pid] = pa if pa else peers.get(pid, "-")
    write_peers(store, peers)
    print(f"  met @{them[:12]} (proved): gave {gave}, got {got} sources; state {store.state():016x}; I know {len(peers)} peers")
def reach(store, where, myaddr=""):
    h, p = where.rsplit(":", 1)
    try: s = socket.create_connection((h, int(p)), timeout=5)
    except OSError: print(f"  {where} is not there now"); return
    s.settimeout(60)
    try: meet_on(s, store, myaddr)
    finally: s.close()
def listen(store, port, seconds, myaddr):
    import time
    ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM); ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind(("0.0.0.0", port)); ls.listen(8); ls.settimeout(1); until = time.time() + seconds
    while time.time() < until:
        try: c, _ = ls.accept()
        except socket.timeout: continue
        c.settimeout(60)
        try: meet_on(c, store, myaddr)
        except Exception as e: print("  a meeting ended early:", e)
        finally: c.close()
    ls.close(); print(f"node @{store.id[:12]} stops listening, as it decided")

# ---- mail (Section 6)
def mail(store, to, body):
    to = to.lstrip("@"); signed = f"to {to}\nfrom {store.id}\n\n".encode() + body
    text = f"B mail 2\nto {to}\nfrom {store.id}\nsig {sign(store.seed, signed).hex()}\n\n".encode() + body
    return store.add(text)
def inbox(store):
    n = 0
    for i, (t, _) in sorted(store.src.items()):
        if not t.startswith(b"B mail 2\n"): continue
        head, _, body = t.partition(b"\n\n"); f = dict(l.split(" ", 1) for l in head.decode().splitlines()[1:])
        if not store.id.startswith(f["to"]): continue
        ok = C.verify(bytes.fromhex(f["from"]), f"to {f['to']}\nfrom {f['from']}\n\n".encode() + body, bytes.fromhex(f["sig"]))
        print(f"from @{f['from'][:12]} {'(signature valid)' if ok else '(SIGNATURE NOT VALID)'}: {body.decode(errors='replace').strip()}"); n += 1
    if not n: print(f"no mail for @{store.id[:12]}")

if __name__ == "__main__":
    cmd, st = sys.argv[1], Store(sys.argv[2]); args = sys.argv[3:]
    if cmd == "id": print(st.id)
    elif cmd == "mail": print("mail held as source %016x; it travels with whoever meets" % mail(st, args[0], open(args[1], "rb").read()))
    elif cmd == "inbox": inbox(st)
    elif cmd == "meet":           # meet STORE [--listen PORT --for S --as ADDR] [--reach HOST:PORT]... [--reach-known]
        o = {"--listen": None, "--for": "0", "--as": ""}; reaches = []; known = False; i = 0
        while i < len(args):
            if args[i] in o: o[args[i]] = args[i + 1]; i += 2
            elif args[i] == "--reach": reaches.append(args[i + 1]); i += 2
            elif args[i] == "--reach-known": known = True; i += 1
            else: i += 1
        myaddr = o["--as"] or (f"127.0.0.1:{o['--listen']}" if o["--listen"] else "")
        print(f"python node @{st.id[:12]} ({'reachable as ' + myaddr if o['--listen'] else 'not listening'})")
        if known: reaches += [a for a in read_peers(st).values() if a and a != "-"]
        for r in reaches: reach(st, r, myaddr)
        if o["--listen"]: listen(st, int(o["--listen"]), int(o["--for"]), myaddr)
