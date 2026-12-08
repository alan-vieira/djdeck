# Engenharia reversa — rekordbox 6.6.8 (REA)

**Alvo:** `C:\Program Files\Pioneer\rekordbox 6.6.8`
**Data:** 2026-12-07
**Ferramenta:** REA (`rea-agents@6.5.0`, skill v42) via CLI (npx), provider `rea-javascript-application`, `rea-dotnet-static`, `rea-sqlite`, `rea-pe-resources`.

> Todos os IDs `ev_*` abaixo são Evidence IDs do REA. Evidência obtida por shell/Python
> próprio está marcada explicitamente como **[shell]** — não é Evidence REA.

---

## 0. Estado do REA nesta máquina (diagnóstico)

`rea doctor --client hermes --json` → `healthy: false`:

| Componente | Estado | Observação |
|---|---|---|
| Skill `reverse-engineer-anything` | v42 instalada | estado `stale` (identity drift) |
| Registro MCP no Hermes | **ausente** | `config.yaml` sem servidor `rea`; plano de setup pronto (backup `config.yaml.rea.backup`) |
| Hopper / Ghidra / IDA | **ausentes** | sem engine de descompilação nativa disponível |
| Node | 22.23.2 no PATH | SQLite do REA exige Node ≥24.15/26+ → resolvido com o Node 26.12.1 do Hermes |

**Consequência:** o MCP do REA não está registrado nesta sessão, e decompilação do
`rekordbox.exe` (C++ nativo, 68,7 MB) está bloqueada por ausência de engine. Todo o
trabalho abaixo foi feito pela **rota CLI do REA**, que não exige MCP registrado nem
engine para: análise JavaScript/Electron, managed PE/CLI, SQLite e recursos PE.

---

## 1. Inventário do alvo

| Artefato | Tamanho | Papel |
|---|---|---|
| `rekordbox.exe` | 68.745.368 | app principal **C++ nativo** (x64) — ⚠️ excede o limite de 64 MiB do worker REA |
| `LS-Unity-rekordbox-win-64bit.exe` + `UnityPlayer.dll` | 659 KB / 24 MB | **Unity** (Lyric Speaker) |
| `LS-Unity.../Managed/Assembly-CSharp.dll` | 1.033.728 | C# managed — `LyricSpeaker.*` (958 tipos, 5.648 métodos) |
| `rekordboxAgent-win32-x64/rekordboxAgent.exe` | 149.174.424 | **Electron** (Chromium) |
| `rekordboxAgent.../resources/app.asar` | 108.614.053 | app Electron `rb-cloud-agent` v2.0.4 |
| `PSvLinkSysMgr.exe` / `PSvNFSd.exe` / `NFSDaemon.dll` / `rbHttpServer.exe` | 2,6–4,3 MB | daemons PRO DJ LINK / NFS / HTTP |
| `tensorflow.dll` + `vd_param.pb` | 89,8 MB / 6,8 MB | motor de análise (ONNX/TF) |
| `sqlite3.dll`, `lsapiw64.dll`, `libcrypto-1_1-x64.dll` | — | dependências nativas |

---

## 2. Achado central: a arquitetura real do rekordbox 6.6.8

O `LS-Unity` **não é o app principal** — é o **Lyric Speaker (LS9)**, cliente de letras/efeitos.
O app principal é o C++ nativo. A peça que expõe dados é o **rekordboxAgent (Electron)**.

```
rekordbox.exe (C++ nativo, 68,7 MB)
   ├── PSvLinkSysMgr.exe ── PRO DJ LINK (gestão de link)
   ├── PSvNFSd.exe / NFSDaemon.dll ── NFS (metadados para CDJ)
   ├── rbHttpServer.exe ── servidor HTTP
   └── master.db (4,4 MB) ── biblioteca, CIFRADA (magic 7782f1a3, NÃO é SQLite)

rekordboxAgent.exe (Electron) ── "rb-cloud-agent" v2.0.4
   ├── app.asar → jsc/*.jsc (bytecode V8 via bytenode)
   ├── API HTTP local em http://127.0.0.1:30001
   ├── SQLite espelho da biblioteca (28 tabelas djmd*)
   └── sync cloud → AWS S3 rb-cloud-data-eu (eu-west-1), api cloud.kuvo.com
```

### 2.1 Contrato HTTP do rekordboxAgent — **OBSERVADO**

`jsc/config.json` (extraído do ASAR):

```json
"server": { "port": 30001 },
"aws": { "region": "eu-west-1", "s3": { "bucket": "rb-cloud-data-eu" } },
"clock_server": { "urls": ["https://cloud.kuvo.com/api/client/v1/server_time"] },
"database": { "sqlite": { "filepath": "/", "sync": true, "user": null, "password": "" } },
"mode": { "default": "standalone", "options": ["standalone","sync","trial_sync"] }
```

Rotas REST reconstruídas das strings dos módulos `.jsc` (28 recursos `djmd*`):

```
/api/v1/                        /localSync/prepare   /localSync/syncChunk
/api/agent/{login,mode,token,   /localSync/syncChunkForTable
  messages,syncCondition,env}   /localSync/syncChunkMeta
/data/djmdActiveCensors         /localSync/syncState
/data/djmdContents              /localSync/mutateItems
/data/djmdCues                  /localSync/file  /localSync/close
/data/djmdHotCueBanklists       /api/client/v1/auth/{token,validate}
/data/djmdPlaylists             /api/client/v1/aws/{id_token,anonymous_id_token}
/data/djmdSongHotCueBanklists   /api/client/v1/config
/data/djmdSongTagLists          /api/client/v1/notifications[/public|agent/config]
/data/{simpleItems,hierarchyItems,settingFiles,properties}
```

### 2.2 Schema da biblioteca (`djmd*`) — **OBSERVADO**

Tabelas: `djmdContent`, `djmdCue`, `djmdHotCueBanklist`, `djmdSongHotCueBanklist`,
`djmdPlaylist`, `djmdSongPlaylist`, `djmdMyTag`, `djmdSongMyTag`, `djmdMixerParam`,
`djmdKey`, `djmdColor`, `djmdDevice`, `djmdProperty`, `djmdAlbum`, `djmdArtist`,
`djmdGenre`, `djmdLabel`, `djmdCategory`, `djmdActiveCensor`, `djmdHistory`,
`djmdSongHistory`, `djmdRecommendLike`, `djmdRelatedTracks`, `djmdSongRelatedTracks`,
`djmdSampler`, `djmdSongSampler`, `djmdMenuItems`, `djmdSort`, `djmdCloudProperty`,
`djmdSongTagList`, `djmdSongHistory`, + tabelas auxiliares `contentFile`, `imageFile`,
`contentCue`, `hotCueBanklistCue`, `contentActiveCensor`, `agentRegistry`.

Colunas de `djmdContent` (90+, do módulo `djmdContent.jsc`):
`ContentID, ContentID1, ContentID2, ContentLink, AlbumID, ArtistIDC, ComposerID,
GenreID, LabelID, KeyID, ColorID, MasterDBID, MasterSongIDC, DeviceIDC, ServiceID,
SrcID, Title, FileNameL, FileNameS, FolderPath, OrgFolderPath, Length, BitRate,
BitDepth, SampleRate, FileSizeC, FileTypeC, TrackNo, DiscNo, Rating, ReleaseDate,
ReleaseYear, GenreID, HotCueAutoLoad, DisableQuantize, AnalysedC, AnalysisDataPathC,
AnalysisUpdated, CueUpdated, TrackInfoUpdatedC, ModifiedByRBM, Commnt, ComposerID,
ImagePath, LyricStatus, VideoAssociate, SamplerGain, SamplerPlayOffset, ...

Colunas de `djmdCue` / `djmdSongHotCueBanklist`:
`ContentID, ContentUUID, CueMicrosec, InMsec, OutMsec, InFrame, OutFrameC, InMpegAbs,
InMpegFrame, OutMpegAbs, OutMpegFrameC, InPointSeekInfo, OutPointSeekInfoC, KindC,
ActiveLoop, BeatLoopSizeC, Color, ColorTableIndex, Comment, HotCueBanklistID(C),
HotCueBanklistUUID, TrackNo, OrderKey, x_sort`

Colunas de `djmdMixerParam`: `ContentID, GainHighC, GainLow, PeakHighC, PeakLow`
Colunas de `djmdKey`: `KeyID, ScaleName, x_sort`
Colunas de `djmdColor`: `ColorCode, SortKey, Commnt`
Colunas de `djmdProperty`: `DBIDC, DBVersion, DeviceIDC, BaseDBDrive, CurrentDBDrive`

Colunas de controle de sync (todas as tabelas): `rb_local_deleted, rb_local_usn,
rb_local_synced, rb_data_status, rb_local_data_status, rb_file_id, rb_local_path,
rb_temp_path, rb_in_progress, rb_priority, rb_process_type, rb_local_file_status,
rb_file_hash_dirty, rb_file_size_dirty, rb_insync_hash, rb_insync_local_usn, x_sort`

SQL literal exposto (string tables do bytecode V8):
```sql
SELECT ID, rb_priority FROM contentFile WHERE rb_local_deleted = false
  AND rb_local_file_status = 1 AND rb_in_progress = false AND rb_process_type = 1
  ORDER BY rb_priority DESC LIMIT 1
UPDATE contentFile SET rb_in_progress = true WHERE ID = ?
SELECT BitDepth, COUNT(*) AS cnt FROM djmdContent WHERE rb_local_deleted = false GROUP BY BitDepth
SELECT F.* FROM contentFile F LEFT OUTER JOIN djmdContent C ON F.ContentID = C.ID
  WHERE (C.ID IS NULL OR C.rb_local_deleted = 1) AND F.rb_data_status IN (?)
PRAGMA journal_mode = WAL;  PRAGMA synchronous = NORMAL;  PRAGMA wal_autocheckpoint = 1000|10000
```
Sequelize é o ORM (`model`, `tableName`, `underscored`, `timestamps`, `belongsTo`,
`hasMany`), com `PRAGMA` de tuning de WAL.

### 2.3 Protocolo de comunicação — **OBSERVADO**

- **Custom URI**: `rekordboxagent://notification/<id>` e `rekordboxagent://` (deep-link do Electron).
- **Detecção do rekordbox local** por regex de caminho: `^.+?,rekordbox.exe`, `^.+?\\rekordbox.exe`,
  `^.+?\/rekordbox$` (em `jsc/libs/detect_rb.bat`).
- **Lyric Speaker (LS9) ↔ rekordbox** por HTTP local (strings do `Assembly-CSharp.dll`):
  - rekordbox→LS: `/rb/bpm`, `/rb/heartbeat`, `/rb/current-time`, `/rb/fps`, `/rb/screensize`,
    `/rb/start`, `/rb/stop`, `/rb/timescale`
  - LS→dispositivo: `/ls/ready`, `/ls/device-id`, `/ls/metadata`, `/ls/brightness`, `/ls/volume`,
    `/ls/firmware-info`, `/ls/led-off`, `/ls/reboot-ok`, `/ls/shutdown-ok`, `/ls/network-status`,
    `/ls/play-state`, `/ls/repeat-shuffle-state`, `/ls/raw-luci`, `/ls/current-source`,
    `/ls/client-info`, `/ls/cast-ota-update`, `/ls/upgrade-progress`, `/ls/request-reboot`,
    `/ls/request-shutdown`, `/ls/network-config-status`, `/ls/country`, `/ls/error`
  - Handshake: `LS-Unity`, `LS-Proxy`, `LS9` versões + `Device ID` + `RSSI` (dBm);
    timeout: *"Did not receive heartbeat from rekordbox within {0} secs. LS-Unity quit now."*
  - **Shell**: `shout/main.lua` + `main.moon` (MoonSharp 0.9.8 presente no Managed) para scripting.

### 2.4 Fronteira Electron — **OBSERVADO** (Evidence `ev_5a33d36c…`)

| Métrica | Valor |
|---|---|
| `context_bridge_apis` | 1 (`electronAPI`) |
| `exposed_api_members` | 7 |
| operações IPC | 9 · canais literais 7 |
| renderer transmissions / listeners | 5 / 4 |
| **main handlers** | **0** |
| unpaired renderer transmissions | 5 |
| sender_validation_observations | **0** |

`public/shared/preload.js` expõe: `sendRendererReady`, `sendClientReady`, `onClientInit`,
`onDataUpdated`, `sendContentSize`, `sendShowAlwaysNotificationWindow`, `sendItemClick`.

> ⚠️ **Achado de segurança (observado, não explorado):** o preload não valida `event.sender`
> e o REA registra **0 main handlers** para 5 transmissões do renderer — ou seja, IPCs
> enviados chegam a um processo main que não expõe handlers equivalentes no grafo.
> Combinado com `sender_validation_observations = 0`, o canal renderer→main não tem
> validação de origem visível. **Não testei isto** — requer execução do alvo e está
> fora do escopo de análise estática.

### 2.5 `master.db` é cifrado — **OBSERVADO**

Magic `77 82 f1 a3 f1 52 9b a0` ≠ `SQLite format 3`. Sem as strings `djmdContent`,
`ContentID`, `AlbumID` em ASCII nem UTF-16. O REA recusou com `invalid_format: file is not a database`.
Conclusão: o `master.db` do rekordbox 6.6.8 é um formato **proprietário cifrado**; o
**SQLite é só o espelho do rekordboxAgent**, que fala com o app via sync/import.

`networkAnalyze6.db` / `networkAnalyze.db` são SQLite legíveis (ver §3).

---

## 3. Análise de rede: `networkAnalyze6.db` — **OBSERVADO** (REA SQLite)

Evidence: `ev_253c95893f7814d7780299300d50947504518ba546aba51069e79aa03190c7a1`
(engine SQLite 3.54.0, UTF-8, sem WAL).

```sql
CREATE TABLE manage_tbl(
  SongID integer primary key, SongFilePath text not null, AnalyzeFilePath text not null,
  AnalyzeStatus integer not null, AnalyzePhrase integer not null, AnalyzeKey integer not null,
  AnalyzeBPMRange integer not null, RekordboxVersion text, AnalyzeVersion integer,
  TrackID text, TrackCheckSum integer, Duration integer, AnalysisType integer,
  OSVersion text, UploadStatus integer not null, Modified integer not null,
  DateUpload text, DateDownload text, AnalyzeFingerPrint integer,
  StreamingProvider text, StreamingTrackID text)
```

- `networkAnalyze6.db` → **126 linhas**; `networkAnalyze.db` → **235 linhas**.
- `RekordboxVersion` real observado: `6.0.2.0003`, `6.0.0.0074`, `5.8.0.0022`.
- `AnalyzeFilePath` expõe o layout real da análise:
  `…\AppData\Roaming\Pioneer\rekordbox\share\PIONEER\USBANLZ\<xx>\<uuid>\ANLZ0000.DAT`
  (v6) e `…\rekordbox\PIONEER\USBANLZ\PnNN\<8hex>\ANLZ0000.DAT` (v5).

---

## 4. Formato de análise (ANLZ/EXT) — decodificado — **[shell]**

1.762 ficheiros `ANLZ0000.*` reais no disco. Ao contrário do nome, o `.DAT` **não** é ANLZ:

| Chunk | Tamanho | Conteúdo |
|---|---|---|
| `PMAI` | 28 B | cabeçalho: magic(4), len=28, tamanho total do ficheiro, flags, `65536, 65536`, 0 |
| `PPTH` | 16 B + UTF-16LE | caminho do ficheiro de áudio (`C:\Users\...\80\U Cant Touch This - MC Hammer.mp3`) |

### 4.1 Formato de chunk (validado em 120/120 ficheiros) — **[shell]**

```
[ magic 4 ][ u32 headerSize ][ u32 chunkSize ][ u32 hdrA ][ u32 hdrB ][ u32 hdrC ][ u32 hdrD ][ DATA… ]

chunk total = chunkSize bytes, contados desde o magic
DATA        = chunk[ +24 : +chunkSize ]        (length = chunkSize − 24)
```

⚠️ `chunkSize` **inclui** o magic de 4 bytes e o campo `chunkSize` de 4 bytes
(isto é, o chunk ocupa `[start, start+chunkSize)`). O header tem 24 bytes contados
desde o magic — ou seja, 20 bytes de campos depois do magic.

O `.EXT` (≈100 KB) contém a análise:

| Chunk | Header (u32) | DATA | Interpretação |
|---|---|---|---|
| `PWV4` | `[24, chunkSize, 6, 1200, 0, 0]` | `chunkSize−24` = **7.200 B = 2.400 × 3 B (RGB)** | waveform "colourida" mono: 1.200 colunas × 2 canais → 2.400 triplos RGB |
| `PWV5` | `[24, chunkSize, 2, numPeaks, …]` | `chunkSize−24` = **numPeaks × 2 B** | waveform de picos: `int16` big-endian, baseline `0xFF80` = **−128** |

Validação cruzada (120 ficheiros `.EXT` independentes, todos com `chunkSize−24 ≡ 0 (mod 3)`
para PWV4 e `chunkSize−24 == numPeaks*2` para PWV5 — **120/120**):
- `PWV5` `numPeaks` varia 784…70.010 consoante a duração da faixa; o corpo tem sempre
  exactamente `numPeaks*2` bytes.
- `PWV4` tem **sempre** 2.400 pontos RGB (7.200 B), independentemente da faixa —
  é a waveform mono de resolução fixa (1.200 colunas × 2 canais).
- `PMAI` guarda o tamanho total do ficheiro (`u32` em +8, confirmado == tamanho real
  do ficheiro em 100 % dos casos) e `65536, 65536` como base da grelha.
- O header `PPTH` (16 B + UTF-16LE) guarda o caminho do ficheiro de áudio.

Nota sobre o `.DAT`: apesar do nome `ANLZ0000.DAT`, **não** contém chunks ANLZ —
contém apenas `PMAI` + `PPTH`. A análise (PWV4/PWV5) vive no `.EXT`.

---

## 5. Limites encontrados (REA) e como foram contornados

| Bloqueio | Detalhe | Contorno |
|---|---|---|
| `resource_constraint` | `rekordbox.exe` (68,7 MB) e `rekordboxAgent.exe` (149 MB) > 64 MiB (`max_file_bytes`) | análise feita nos alvos menores (ASAR, DLLs) |
| `resource_constraint` | `inspect-managed-members` global: metadata > 64 MiB de representação | filtro `--type` do REA + parser ECMA-335 próprio (stdlib) só para **seleccionar** nomes de tipo exactos |
| `capability_unavailable` | SQLite do REA exige Node ≥24.15 | re-execução com Node 26.12.1 do Hermes no PATH |
| `resource_constraint` | `inspect-analysis-view` exige `source.kind ∈ {retained-evidence, inline}` | extraccionador de streaming próprio sobre o Evidence JSON de 338 MB (4851 nós, 30.028 arestas) |
| `pip install dnfile` | bloqueado (sem consentimento) | parser ECMA-335 escrito em stdlib — sem instalar nada |
| `inspect-pe-resources` | só inventaria version-info/manifest | valor real veio das rotas managed/JS/SQLite |

---

## 6. O que **não** foi possível (lacunas honestas)

1. **Sem descompilação do C++ nativo.** `rekordbox.exe` (PRO DJ LINK, motor de análise,
   decifra do `master.db`) permanece não analisado — exige Hopper ou Ghidra (ausentes) ou
   IDA MCP. **Não é contorno trivial**: a análise de waveform/beat/cue do rekordbox está
   exactamente no código nativo (e no `tensorflow.dll`/ONNX).
2. **MCP do REA não registado.** As 207 ferramentas MCP não estão nesta sessão; o CLI
   cobre o necessário, mas `open_binary`/`analyze_function`/`search`/`trace` (todos
   dependentes de engine) continuam indisponíveis.
3. **Bytecode V8 (`.jsc`) não decompilado.** As rotas, o schema e o SQL saíram das
   *strings* do bytecode (literais são preservados pelo compilador). A lógica de controlo
   (ordem das operações, lógica de sync, resolução de conflitos) **não** foi obtida.
4. `master.db` cifrado — o schema real da biblioteca foi inferido do **espelho Sequelize**
   do agente, não do ficheiro original. As colunas devem coincidir, mas isso é inferência.
5. Cobertura do grafo JS: `partial` (9806 limitações registadas; 100.000 nós / 100.120
   relações retidos contra um ceiling configurado).
6. Nenhum alvo foi executado — análise 100 % estática.

---

## 7. Índice de Evidence REA

| ID | Operação | Alvo |
|---|---|---|
| `ev_5a33d36c950cf3d438a9c6ddc4248a0c667fd17c85a10167d5d5893e1bf74516` | `analyze_javascript_application` | `app.asar` (rekordboxAgent) |
| `ev_948d0a77ad054d6f880c2b45a8e4d917a4c3149c56a5a3e196f88006b238add7` | `inspect_managed_artifact` | `Assembly-CSharp.dll` |
| `ev_c2e6779aa7668167d974bc7f115681efc7b2d08bd4709867a31cf21e1cd28648` | `inspect_managed_native_boundaries` | `Assembly-CSharp.dll` |
| `ev_253c95893f7814d7780299300d50947504518ba546aba51069e79aa03190c7a1` | `inspect_sqlite_database` (schema) | `networkAnalyze6.db` |
| `ev_c18a77376bb069a36408327b3d85368b45b87d5bbc51a39fa2af66f88d54f809` | `inspect_sqlite_database` (schema) | `networkAnalyze.db` |
| `ev_efc3f485f5fdb36c846876e9e1b14679a03ca641831674b31ea8fbc901e47893` | `inspect_pe_resources` | `PSvLinkSysMgr.exe` |
| `ev_7bb1e0a2e2e864e0bb1ecd8680867808b758fe3c9ae6faddcf04661e0e823b66` | `inspect_pe_resources` | `PSvNFSd.exe` |
| `ev_90e539a6d667b5fbef21b3460a020b696009ce195c50720af5ae359a3037dc3a` | `inspect_pe_resources` | `rbHttpServer.exe` |
| `ev_4439c14045a395a0ca5b1d437baf68ae1582d722ae765179759d85e5438cf324` | `inspect_pe_resources` | `NFSDaemon.dll` |
| `ev_66f6ecb7d1dc503e58dc5718bb68a390379239353d9453f5534e094d66fb7dd8` | `inspect_pe_resources` | `lsapiw64.dll` |
| `ev_00af0c802b13f563470032afa33f845178094755f0de28f0bc1d97d601801a64` | `inspect_managed_artifact` | `Assembly-CSharp-firstpass.dll` |

Artefactos de trabalho: `C:\Users\alsvi\AppData\Local\hermes\cache\scratch\rea-rb\`
(`evidence-index.json`, `agent-tree/` com 191 ficheiros extraídos do ASAR,
`jsc-strings.txt` com 8.601 strings, `acs-meta.json`, `asar-graph-summary.json`).
