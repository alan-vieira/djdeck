"""
Caça ao DETECTOR DE TOM do rekordbox 6.6.8 — por referências RIP-relativas
às strings de tom (Camelot e ScaleName).

Porquê estescript: o xrefs.py original só encontra strings com >=5 caracteres.
As strings de tom têm 2-4 ("Am", "C#m", "11A", "maj"). E o "AnalyzeKey" que
o xref anterior perseguiu é o NOME DE UMA COLUNA de SQL (manage_tbl), não uma
função — o detector nunca foi encontrado por essa via.

Este script:
  1. localiza TODAS as ocorrências null-terminadas das strings de tom
     (Camelot 1A..12B, ScaleName, maj/min/Major/Minor);
  2. varre .text inteiro à procura de referências RIP-relativas a cada RVA;
  3. mapeia cada referência para a função que a contém via .pdata;
  4. agrupa por função — a função que referencia MUITOS nomes de tom é o
     detector (ou o seu dicionário).

Só stdlib (+numpy se existir).
"""
import struct, sys, os, re, json, collections

PATH = sys.argv[1]
OUT = sys.argv[2]

data = open(PATH, "rb").read()

# ---------------- PE ----------------
e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
coff = e_lfanew + 4
machine, nsec, tstamp, symptr, nsym, opt_size, chars = struct.unpack_from("<HHIIIHH", data, coff)
opt = coff + 20
magic, = struct.unpack_from("<H", data, opt)
image_base = struct.unpack_from("<Q", data, opt + 24)[0]
sec_off = opt + opt_size
sections = []
for i in range(nsec):
    o = sec_off + i * 40
    nm = data[o:o+8].rstrip(b"\0").decode("latin1")
    vsize, vaddr, rsize, raddr = struct.unpack_from("<IIII", data, o + 8)
    schars = struct.unpack_from("<I", data, o + 36)[0]
    sections.append({"name": nm, "vsize": vsize, "vaddr": vaddr,
                     "rsize": rsize, "raddr": raddr, "chars": schars})

def off2rva(off):
    for s in sections:
        if s["raddr"] <= off < s["raddr"] + s["rsize"]:
            return s["vaddr"] + (off - s["raddr"])
    return None

def rva2off(rva):
    for s in sections:
        if s["vaddr"] <= rva < s["vaddr"] + max(s["vsize"], s["rsize"]):
            return s["raddr"] + (rva - s["vaddr"])
    return None

text = next(s for s in sections if s["name"] == ".text")

# ---------------- .pdata -> tabela de funcoes ----------------
pdata = next((s for s in sections if s["name"] == ".pdata"), None)
funcs = []
if pdata:
    n = pdata["rsize"] // 12
    for i in range(n):
        o = pdata["raddr"] + i * 12
        start, end, unwind = struct.unpack_from("<III", data, o)
        if start == 0 and end == 0:
            continue
        if (start >= text["vaddr"] and end > start
                and end <= text["vaddr"] + text["vsize"]):
            funcs.append((start, end))
    funcs.sort()
print(f"[+] image_base={hex(image_base)}  .text va={hex(text['vaddr'])} size={text['vsize']:,}")
print(f"[+] .pdata -> {len(funcs):,} funcoes")

import bisect
starts = [f[0] for f in funcs]
def func_of(rva):
    i = bisect.bisect_right(starts, rva) - 1
    if i < 0:
        return None
    s, e = funcs[i]
    return (s, e) if s <= rva < e else None

# ---------------- 1. localizar as strings de tom ----------------
CAMELOT = [f"{i}{s}" for s in ("A", "B") for i in range(1, 13)]
TONICS = ["Am", "Bm", "Cm", "Dm", "Em", "Fm", "Gm", "Am", "C#m", "Dbm", "D#m", "Ebm", "F#m", "Gbm"]
MODES = ["maj", "min", "Major", "Minor"]
WANT = sorted(set(CAMELOT + TONICS + MODES))

def occurrences(s):
    """Todas as ocorrencias de s como string null-terminated (inicio de string)."""
    pat = s.encode("ascii")
    out = []
    start = 0
    while True:
        i = data.find(pat + b"\x00", start)
        if i < 0:
            break
        # inicio de string: byte anterior nao e' caracter imprimivel
        if i == 0 or data[i - 1] < 0x20 or data[i - 1] > 0x7E:
            out.append(i)
        start = i + 1
    return out

hits = {}   # rva -> texto
for w in WANT:
    for off in occurrences(w):
        rva = off2rva(off)
        if rva is not None and rva not in hits:
            hits[rva] = w
print(f"[+] strings de tom localizadas: {len(hits)} ({len(WANT)} distintas)")

# ---------------- 2. varrer .text por refs RIP-relativas ----------------
text_off, text_rsize = text["raddr"], text["rsize"]
text_va = text["vaddr"]

try:
    import numpy as np
    buf = np.frombuffer(data, dtype=np.int8, count=text_rsize, offset=text_off)
    disp = np.frombuffer(data, dtype="<i4", count=text_rsize // 4, offset=text_off)
    # campo de 4 bytes em cada offset:重建 a partir de disp por posicao
    # (numpy: ler int32 em offset arbitrario -> desloca o buffer)
    n = text_rsize - 4
    arr = np.lib.stride_tricks.as_strided(
        np.frombuffer(data, dtype="<i4", count=(text_rsize - 4) // 4 + 1, offset=text_off),
        shape=(n,), strides=(4,))
    field_rva = text_va + np.arange(n, dtype=np.int64)
    tgt = field_rva + 4 + arr.astype(np.int64)
    target_arr = np.fromiter(hits.keys(), dtype=np.int64, count=len(hits))
    # equaldade com broadcasting por chunks
    found = []
    for t in target_arr:
        idx = np.nonzero(tgt == t)[0]
        for i in idx:
            found.append((int(text_off + i), int(field_rva[i])))
    print(f"[+] referencias RIP-relativas candidatas: {len(found)}")
except Exception as e:
    print(f"[!] numpy indisponivel ({e}); varredura pura")
    found = []
    for off in range(text_off, text_off + text_rsize - 4):
        dispv = struct.unpack_from("<i", data, off)[0]
        frva = off2rva(off)
        if frva is None:
            continue
        t = frva + 4 + dispv
        if t in hits:
            found.append((off, frva))

# ---------------- 3. plausibilidade + mapa de funcoes ----------------
xrefs = collections.defaultdict(set)
for off, frva in found:
    if off < 1:
        continue
    modrm = data[off - 1]
    if (modrm & 0xC7) != 0x05:      # mod=00, r/m=101 -> RIP-relative
        continue
    # o campo disp esta normalmente precedido por REX + opcode; aceitar
    # apenas se o byte 2 antes for 0x8D/0x8B/0x0F ou se ha REX (0x40-0x4F)
    b1 = data[off - 2]
    b0 = data[off - 3] if off >= 3 else 0
    if not ((b1 in (0x8D, 0x8B, 0x0F, 0x63, 0x3B, 0x39, 0xC7))
            or (0x40 <= b0 <= 0x4F)):
        continue
    f = func_of(frva - 2) or func_of(frva)
    if f:
        xrefs[off2rva(off)].add(f[0]) if off2rva(off) in hits else None
        xrefs[frva + 4 + struct.unpack_from("<i", data, off)[0]].add(f[0])

print(f"[+] strings com >=1 xref: {len(xrefs)}")
total = sum(len(v) for v in xrefs.values())
print(f"[+] arestas funcao->string: {total}")

# ---------------- 4. agrupar por funcao ----------------
by_func = collections.defaultdict(list)
for srva, fl in xrefs.items():
    for frva in fl:
        by_func[frva].append(hits[srva])

rows = []
for frva, ss in sorted(by_func.items(), key=lambda kv: -len(set(kv[1]))):
    f = func_of(frva)
    uniq = sorted(set(ss))
    rows.append({
        "func_rva": hex(frva), "func_end": hex(f[1]) if f else None,
        "func_size": (f[1] - f[0]) if f else None,
        "n_distinct": len(uniq), "n_refs": len(ss), "strings": uniq,
    })

os.makedirs(OUT, exist_ok=True)
with open(os.path.join(OUT, "key_string_xrefs.json"), "w", encoding="utf-8") as fh:
    json.dump({"rows": rows}, fh, indent=1, ensure_ascii=False)

print(f"\n=== TOP 40 funcoes por # de strings de tom distintas ===")
for r in rows[:40]:
    print(f"  {r['func_rva']:>12}  size={r['func_size']:>6}  n={r['n_distinct']:>3}  {r['strings'][:14]}")
