"""
vd_param.pb — Blowfish, variante LEITURA/ESCRITA little-endian.

A ronda (FUN_141724080) le o bloco como DOIS uint nativos (x86 = little-endian)
e escreve no mesmo formato. O Blowfish canonico usa big-endian. Aqui testo os 4
combinacoes de endianness na leitura/escrita do bloco, com o ficheiro inteiro
(a desencriptacao e' in-place sobre o buffer todo — nenhum cabecalho salta).

Implementacao de Blowfish ja validada contra o vector canonico
4EF997456198DD78 (chave 8x00, bloco 8x00) — ver blowfish_vd3.py.
"""
import sys, os, struct

EXE = sys.argv[1]
PB = sys.argv[2]
KEY_ASCII = b"9B364142A06F1B3C62703D0BF5BE76CE"

d = open(EXE, "rb").read()
e = struct.unpack_from("<I", d, 0x3C)[0]
coff = e + 4
mach, nsec, _, _, _, opt_size, _ = struct.unpack_from("<HHIIIHH", d, coff)
opt = coff + 20
sec_off = opt + opt_size
secs = []
for i in range(nsec):
    o = sec_off + i * 40
    nm = d[o:o+8].rstrip(b"\0").decode("latin1")
    vs, va, rs, ra = struct.unpack_from("<IIII", d, o + 8)
    secs.append((nm, vs, va, rs, ra))

def rva2off(rva):
    for nm, vs, va, rs, ra in secs:
        if va <= rva < va + max(vs, rs):
            return ra + (rva - va)

P_INIT = [0x243F6A88, 0x85A308D3, 0x13198A2E, 0x03707344,
          0xA4093822, 0x299F31D0, 0x082EFA98, 0xEC4E6C89,
          0x452821E6, 0x38D01377, 0xBE5466CF, 0x34E90C6C,
          0xC0AC29B7, 0xC97C50DD, 0x3F84D5B5, 0xB5470917,
          0x9216D5D9, 0x8979FB1B]
off = rva2off(0x380ad80)
blk = d[off:off + 4096]
assert struct.unpack_from("<4I", blk) == (0xD1310BA6, 0x98DFB5AC, 0x2FFD72DB, 0xD01ADFB7)
S_INIT = [list(struct.unpack_from("<256I", blk, k * 1024)) for k in range(4)]

M32 = 0xFFFFFFFF

def F(x, S):
    a = (S[0][(x >> 24) & 0xFF] + S[1][(x >> 16) & 0xFF]) & M32
    b = S[2][(x >> 8) & 0xFF]
    c = S[3][x & 0xFF]
    return (((a ^ b) + c) & M32)

def enc(xl, xr, P, S):
    for i in range(16):
        xl ^= P[i]; xr ^= F(xl, S); xl, xr = xr, xl
    xl, xr = xr, xl
    xr ^= P[16]; xl ^= P[17]
    return xl, xr

def dec(xl, xr, P, S):
    for i in range(17, 1, -1):
        xl ^= P[i]; xr ^= F(xl, S); xl, xr = xr, xl
    xl, xr = xr, xl
    xr ^= P[1]; xl ^= P[0]
    return xl, xr

def init_blowfish(key):
    P = list(P_INIT); S = [list(sb) for sb in S_INIT]
    n = len(key); j = 0
    for i in range(18):
        w = 0
        for _ in range(4):
            w = (w << 8) | key[j % n]; j += 1
        P[i] ^= w
    xl = xr = 0
    for i in range(0, 18, 2):
        xl, xr = enc(xl, xr, P, S); P[i], P[i + 1] = xl, xr
    for k in range(4):
        for i in range(0, 256, 2):
            xl, xr = enc(xl, xr, P, S); S[k][i], S[k][i + 1] = xl, xr
    return P, S

# validacao canonica
_P, _S = init_blowfish(b"\x00" * 8)
_a, _b = enc(0, 0, _P, _S)
assert struct.pack(">II", _a, _b).hex().upper() == "4EF997456198DD78", "blowfish invalido"

MARKERS = [b"InputBatch", b"LengthBatch", b"Softmax", b"moriage", b"aori",
           b"beat_4", b"structure_name", b"keyvalue", b"keyMap", b"keyTypeData",
           b"Conv2D", b"MatMul", b"Placeholder", b"fill_in", b"struct_def"]

def score(b):
    s = 0; hits = []
    for m in MARKERS:
        c = b.count(m)
        if c: s += c; hits.append(f"{m.decode()}x{c}")
    head = b[:8192]
    pr = sum(1 for x in head if 32 <= x < 127 or x in (9, 10, 13)) / max(1, len(head))
    return s, pr, hits

raw = open(PB, "rb").read()
OUT = r"C:\Users\alsvi\AppData\Local\hermes\cache\scratch\rea-rb"
best = None
for kname, key in (("ascii32", KEY_ASCII),
                   ("hex16", bytes.fromhex(KEY_ASCII.decode())),
                   ("ascii31", KEY_ASCII[:-1]),
                   ("ascii33", KEY_ASCII + b"\x00")):
    P, S = init_blowfish(key)
    for endi in ("BE", "LE"):
        fmt = ">" + "II" if endi == "BE" else "<" + "II"
        for skip in (0, 8):
            body = raw[skip:]
            out = bytearray()
            for i in range(0, 65536, 8):
                xl, xr = struct.unpack_from(fmt, body, i)
                dl, dr = dec(xl, xr, P, S)
                out += struct.pack(fmt, dl, dr)
            s, pr, hits = score(bytes(out))
            tag = f"{kname} {endi} skip{skip}"
            print(f"  {tag:22s} score={s:<4d} printable={pr:.2%}  {hits}")
            if s > 0 and (best is None or s > best[0]):
                best = (s, tag)
                full = bytearray()
                for i in range(0, len(body), 8):
                    xl, xr = struct.unpack_from(fmt, body, i)
                    dl, dr = dec(xl, xr, P, S)
                    full += struct.pack(fmt, dl, dr)
                pad = full[-1]
                if 1 <= pad <= 8: full = full[:len(full) - pad]
                path = os.path.join(OUT, f"vd_graph_{kname}_{endi}_{skip}.pb")
                open(path, "wb").write(bytes(full))
                print(f"      *** GRAVADO {path} ({len(full)} bytes, padding={pad})")

print(f"\n=== melhor: {best} ===")