# Avisos de licenca de dependencias vendorizadas

Este arquivo registra os avisos de licenca de componentes de terceiros
embutidos no djdeck. Manter este arquivo atualizado sempre que um novo
componente for vendorizado.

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
