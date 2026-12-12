# Avisos de licenca de dependencias vendorizadas

Este arquivo registra os avisos de licenca de componentes de terceiros
embutidos no djdeck. Manter este arquivo atualizado sempre que um novo
componente for vendorizado.

## O que NAO entra aqui: leitura de referencia, nao dependencia

Dois projetos foram LIDOS como referencia de desenho e nao geram entrada neste
indice, porque nenhum codigo, peso, ficheiro ou bloco foi copiado, derivado,
ligado ou vendorizado a partir deles:

- **rekordbox (Pioneer DJ)** — usado como **inspiracao de comportamento**
  (watchdog de fase, beat jump sobre a grade, latencia ao mexer no pitch e a
  grade encaixada de duas faixas no mesmo relogio). Nada copiado nem portado.
- **Mixxx (GPLv2 ou posterior)** — a leitura de `waveformwidgetrenderer.cpp` e
  `waveformrenderbeat.cpp` mostrou o mecanismo que resolve o mesmo problema da
  v0.9.0: a taxa de reproducao multiplica a escala de pixels e a waveform e a
  grade partilham o eixo. O djdeck aplicou o **conceito** (tres linhas de
  aritmetica e uma condicao — `Source/WaveformDrawScale.h`), nao o codigo, e
  com uma diferenca deliberada (taxa rampada, nao alvo). Como nao ha obra
  derivada, **nenhuma obrigacao de licenciamento se aplica**; a atribuicao fica
  no README e na nota de verificacao da v0.9.0, por transparencia.

Se algum dia um excerto DEIXAR de ser leitura e passar a ser incorporado, a
entrada aqui passa a ser obrigatoria.

## rekordcloud/openkeyscan-analyzer — KeyNet / openkeyscan3 (Task 7b)

- Repositorio: https://github.com/rekordcloud/openkeyscan-analyzer
- Modelo: `checkpoints/openkeyscan3.pt` (exportado para `models/openkeyscan3.onnx`)
- Exportador: `tools/export_keynet_onnx.py`
- Manifesto: `models/openkeyscan3_manifest.json`

```
MIT License

Copyright (c) 2025 Alexander Sommer

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

Licenca: MIT (codigo e pesos), verificadas na fonte upstream. Permite uso
comercial.

## librosa — algoritmo do CQT (frontend do detector de tom)

- Repositorio: https://github.com/librosa/librosa
- Onde entra no djdeck: `Source/KeyAnalyzer.cpp` — a base de wavelets e a
  projeccao que constroem o CQT dado ao `openkeyscan3.onnx`. O modelo foi
  treinado sobre `librosa.cqt(sr=44100, hop_length=8820, n_bins=105,
  bins_per_octave=24, fmin=65)`, pelo que o djdeck tem de produzir a mesma
  transformada. A implementacao C++ reconstruiu o algoritmo publicado do
  librosa (`filters.wavelet`, `__vqt_filter_fft`, `vqt`); nada foi copiado
  de codigo-fonte — apenas o algoritmo, que e publico.
- Paridade: correlação dos espectros log com o `librosa.cqt` 1.0.1 medida
  em **0,99997**, e no modelo `max |logits|` 0,057 com o top-5 idêntico
  (os valores estão no CHANGELOG e na nota de verificação).

```
## ISC License

Copyright (c) 2013--2026, librosa development team.

Permission to use, copy, modify, and/or distribute this software for any
purpose with or without fee is hereby granted, provided that the above
copyright notice and this permission notice appear in all copies.

THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
```

Licenca: ISC (verificada em `librosa/librosa` ramo `main`, ficheiro
`LICENSE.md`). Uso comercial permitido, com o aviso de copyright.

## CPJKU/beat_this — Beat This! small0 (Task 5)

- Repositorio: https://github.com/CPJKU/beat_this
- Modelo: `models/beat_this_small0.onnx`
- Manifesto: `models/manifest.json`

```
MIT License

Copyright (c) 2024 Institute of Computational Perception, JKU Linz, Austria
```

Licenca: MIT (codigo e pesos), verificada no LICENSE oficial do repositorio.
Uso comercial permitido, com o aviso de copyright junto do modelo.

Nao confundir com `md_beat_this` (sucessor ISMIR 2026, CC BY-NC 4.0,
nao-comercial) nem com `madmom` (pesos CC BY-NC-SA, proibido aqui).

## Signalsmith Stretch — motor de tempo (Key Lock / Master Tempo)

- Repositorio: https://github.com/Signalsmith-Audio/signalsmith-stretch
- Versao: tag `1.4.0` (obtida por `FetchContent`; target CMake `INTERFACE`)
- Dependencia transitiva: Signalsmith Linear 0.6.4 (tambem MIT, via CMake)

```
MIT License

Copyright (c) 2022 Geraint Luff / Signalsmith Audio Ltd.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

Licenca: MIT, verificada no `LICENSE.txt` da tag `1.4.0`. O aviso completo
esta tambem em `third_party/signalsmith/LICENSE.txt` (a licenca exige que a
copia accompanies as distribuicoes). Uso comercial permitido.

## ONNX Runtime (Microsoft)

- `models/` nao inclui a DLL do ONNX Runtime; ela e copiada ao lado do exe
  pelo POST_BUILD do CMake a partir do pacote oficial NuGet 1.32.0.
- Licenca: MIT (https://github.com/microsoft/onnxruntime/blob/main/LICENSE)
