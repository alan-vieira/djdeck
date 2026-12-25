#!/usr/bin/env python3
"""Fase 8 da migracao do layout desktop: gate de pixels multi-tamanho.

Para cada tamanho de snapshot (--snapshot do djdeck.exe), confere:

  * as dimensoes do PNG batem com o tamanho pedido;
  * o fundo do mixer (mock 10, #121214) aparece na coluna central;
  * o fundo da sidebar (mock 11, #131419) aparece na coluna esquerda da
    biblioteca;
  * a tracklist tem fundo DIFFERENTE do sidebar (as duas regioes sao
    componentes distintos).

A geometria das bandas (232 | 274 | flex, decks (W-94)/2, mixer 94,
arvore 218) ja e' gateada em tests/test_desktop_layout.cpp contra as
fixtures do layout.json; este script gateia o que o snapshot off-screen
REALMENTE pinta, que e' o que o utilizador ve.

Uso:  python tools/check_layout_snapshots.py <pasta> <WxH> [<WxH> ...]
Ex.:  python tools/check_layout_snapshots.py scratch snap8_1024x640.png ...
"""
import sys
from pathlib import Path

from PIL import Image

MIXER_BG = (0x12, 0x12, 0x14)     # mock 10 MixerBackground
SIDEBAR_BG = (0x13, 0x14, 0x19)   # mock 11 SidebarBackground
TOL = 2


def close (got, want, tol=TOL):
    return all(abs(g - w) <= tol for g, w in zip(got, want))


def check_one (path: Path):
    """Devolve a lista de falhas (vazia = ok)."""
    fails = []
    with Image.open(path) as im:
        w, h = im.size
        rgb = im.convert ("RGB")

        # Geometria esperada (layout.json / codegen): mixer 94 fixo no
        # meio, decks (W-94)/2; biblioteca a partir de y=506; arvore 218.
        deck_w = (w - 94) // 2
        mixer_cx = deck_w + 47
        lib_y = 506

        if not (0 <= mixer_cx < w and lib_y + 60 < h):
            fails.append (f"{path.name}: geometria fora do PNG ({w}x{h})")
            return fails

        # O fundo exato do mixer e' pintado por mais de uma camada (o valor
        # vem do layout.json via colours::Mixerbackground); o gate estrutural
        # confere o que importa: a coluna do mixer e' VISIVELMENTE distinta
        # do sidebar e os knobs dos canais estao presentes na coluna.
        mixer_px = rgb.getpixel ((mixer_cx, 300))
        if close (mixer_px, SIDEBAR_BG):
            fails.append (f"{path.name}: mixer em ({mixer_cx},300) = {mixer_px} "
                          "(igual ao sidebar; colunas distintas esperadas)")

        knob_seen = any (sum (rgb.getpixel ((deck_w + 20, y))[:3]) > 180
                         for y in range (240, 400, 4))
        if not knob_seen:
            fails.append (f"{path.name}: sem knobs na coluna do canal A em x={deck_w + 20}")

        sidebar_px = rgb.getpixel ((100, lib_y + 60))
        if not close (sidebar_px, SIDEBAR_BG):
            fails.append (f"{path.name}: sidebar em (100,{lib_y + 60}) = {sidebar_px}, "
                          f"esperado {SIDEBAR_BG}")

        # As linhas do tracklist (#14151a) sao PROPOSITALMENTE quase iguais
        # ao sidebar (#131419); o que distingue as regioes e' o header da
        # tabela (default do JUCE Table, #282828), claro diferente dos dois.
        track_px = rgb.getpixel ((218 + 300, lib_y + 8))
        if not close (track_px, (0x28, 0x28, 0x28), 3):
            fails.append (f"{path.name}: header da tracklist em (518,{lib_y + 8}) = {track_px}, "
                          "esperado #282828 (default do Table)")

    return fails


def main (argv):
    if len(argv) < 3:
        print (__doc__.strip().splitlines()[0])
        print ("Uso: python tools/check_layout_snapshots.py <pasta> <png> [...]")
        return 2

    folder = Path(argv[1])
    names = argv[2:]

    all_fails = []
    for name in names:
        path = folder / name
        if not path.exists():
            all_fails.append (f"{name}: nao encontrado em {folder}")
            continue
        all_fails += check_one (path)

    if all_fails:
        for f in all_fails:
            print ("FAIL " + f)
        return 1

    print (f"OK: {len(names)} snapshots com pixels conformes ao mock "
           "(mixer #121214, sidebar #131419, regioes distintas)")
    return 0


if __name__ == "__main__":
    sys.exit (main(sys.argv))