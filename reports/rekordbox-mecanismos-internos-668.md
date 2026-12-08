# Rekordbox 6.6.8 — mecanismos internos (engenharia reversa)

**Alvo:** `C:\Program Files\Pioneer\rekordbox 6.6.8\rekordbox.exe` (C++ nativo, 68.745.368 bytes)
**Data:** 2026-12-07
**Fonte:** extracção directa do binário — PE headers, tabela de imports, **7.544 type descriptors MSVC (RTTI)**, 206.903 strings ASCII + 128.640 UTF-16, e **1.076 instruções SQL literais**. Nada foi executado; tudo é evidência estática do ficheiro em disco.

> Nota de proveniência: a fase I desta análise foi feita **sem** REA (o binário excedia o limite
> de 64 MiB do worker e não havia engine instalada) — os achados §§0-8 vêm de parser PE próprio
> (stdlib Python), via símbolos RTTI `.?AVClasse@@` e strings.
> **A fase II usa agora o REA 7.0.0 + Ghidra 12.2 nativamente** (instalado e verificado a
> 2026-12-07 em `D:\tools\`), e o pipeline foi provado end-to-end — ver §11. Os endereços de
> alvo para descompilação estão em §11.3.

---

## 0. A arquitectura em uma linha

```
rekordbox.exe                       ← C++ nativo, 68,7 MB
├── namespace  rbxfrm               ← MOTOR (áudio, sync, playback, stretch)
│     └── rbxfrm::f2dsp             ← DSP de baixo nível (time-stretch, FFT, IIR)
│     └── rbxfrm::analyzer          ← ANÁLISE offline (beat/key/waveform)
├── namespace  db                   ← biblioteca (SQLite, djmd*)
├── namespace  editfrw              ← editor de edição (score/grid)
├── namespace  djplay               ← UI do deck e configurações
└── namespace  editapp              ← UI do editor
```

### 0.1 ⭐ O rekordbox 6.6.8 é construído sobre **JUCE**

Descoberta pelo Ghidra durante a análise (assinaturas de função recuperadas pelo
`TypeDescriptorModel`):

```
void (__cdecl *)(bool, bool, class juce::String const &, class juce::String const &,
                 class juce::Time const &)                     ← callback com String+Time
void (__cdecl *)(class juce::File const &)                     ← callback com File
void (__cdecl *)(enum HttpResult, class juce::String const &,
                 class juce::var const &)                       ← callback HTTP com var JSON
bool (__cdecl *)(__int64, __int64)
bool (__cdecl *)(__int64, __int64, int, int)
```

O `juce::String`, `juce::Time`, `juce::File`, `juce::var` e o `enum HttpResult` aparecem nas
assinaturas de primeira classe. **Consequência directa para o djdeck:** o rekordbox 6.x e o
djdeck partilham o framework base (JUCE). Decisões do rekordbox sobre *threading*, *file I/O*
e *time-stretch* têm tradução quase directa para código JUCE — não soluções genéricas de C++.

### 0.2 Protecções observadas pelo loader do Ghidra

- **TLS callbacks** em 11 endereços (`141ca2cb0`, `1800c5580`, `1801479e0`, `1800d6978`,
  `18015e370`, `1801d8468`, `1800ade00`, `1800e48a8`, `1800af9a8`, `18065f640`, `18022f298`)
  — indicador clássico de anti-debug / inicialização antes de `main`.
- `IMAGE_DIRECTORY_ENTRY_SECURITY` com tamanho fora da imagem em 6 RVAs
  (`0x2e000/0x5b18`, `0x2b000/0x2c40`, `0x31000/0x5be8`, `0x33000/0x5c60`, `0x22000/0x57b0`,
  `0xb000/0x2798`) — binário **assinado (Authenticode)** com o directório de segurança
  parcialmente fora do mapeamento em memória.

### 0.3 Símbolos e nome de função

O binário está **stripped** (`search_procedures` devolve 0). O Ghidra autogerou nomes; a
descoberta de código é por **endereço/string/xref**. O PDB **não existe no disco**
(`audit_release_exposure` → `native.debug_companions: not_observed`), mas o caminho está
embutido no PE: `C:\Jenkins\workspace\rekordboxdj release\Builds\VisualStudio2017\x64\Release\rekordbox.pdb`
(`native.pdb_path: exposed`, severity low).

Source paths internos (revelados pelo binário, build Jenkins):
```
C:\Jenkins\workspace\rekordboxdj release\Builds\VisualStudio2017\x64\Release\rekordbox.pdb
…\rekordboxdj release\comlib\source\db\server\dbserver\psvdbmain.cpp
…\rekordboxdj release\rbxframeworx\source\audio\audiosource\reader\filereader\filereader.cpp
…\rekordboxdj release\rbxframeworx\source\audio\audiosource\reader\readerowner.h
…\rbxframeworx\source\audio\dsp\float2module\timestretch\fgpr\dsp_pitchsimplecrossfade.cpp
…\rbxframeworx\source\audio\dsp\float2module\timestretch\fgpr\dsp_simplecrossfade.cpp
…\rbxframeworx\source\audio\dsp\float2module\timestretch\float2_timestretchmanager.cpp
```
`rbxframeworx` = framework de áudio; `float2module` = módulo de ponto flutuente (32 bits);
`fgpr` = a implementação do time-stretch (ver §6).

Decodificadores: `FileReadMp3` (via `libmpg123.dll`, `mpg123_decode_frame`), `FileReadAac`
(FAAD2), `FileReadAlac`, `FileReadFlac`, `FileReadMp4`, `FileReadWav`, `FileReadAiff`, cada um
com `analyze()` e `decoderOpen()` próprios, e um `FrameAnalyzer` em `FileReadMp3`.

---

## 1. Detector de BPM — `rbxfrm::AutoBPMDetectorUnit`

O rekordbox tem **três** detectores de BPM distintos:

| Detector | Onde | Para quê |
|---|---|---|
| `rbxfrm::AutoBPMDetectorUnit` + `AutoBPMManager` | motor, por deck | **análise a pedido / re-análise**: `onAutoBpmCalculatedTask`, `onJudgedPeak`, `setPeakInformationTask` |
| `rbxfrm::TapBPMDetector` | motor | **tap manual**: `Listener@TapBPMDetector`, `@TapBPMValue` |
| `rbxfrm::BaseTempoRatioDetect` | motor, em playback | detecta o ratio de tempo *enquanto toca* |

Mecanismo observado: `AutoBPMDetectorUnit::onJudgedPeak(AXHMM)` — recebe picos julgados
(`H` = double, `M` = float) com **dois** valores por chamada (provável energia + instante), e
emite via `onAutoBpmCalculatedTask`. Isto é um detector por **onsets + classificação de picos**,
não uma única FFT.

O resultado é publicado no motor como `getAutoBPMDetectorUnit` (`DjSystem`), e aplicado também
a samplers (`AudioGraphNodes::getSamplerAutoBpmNode`) e a FX de send/return
(`getSendReturnFxAutoBpmNode`) — ou seja, o BPM analisado é usado pelos FX: *"Use the analyzed
BPM for effects." / "Use the analyzed BPM for Release FX."*

Persistência: coluna `BPM` em `djmdContent`; flags `Analysed`, `AnalysisUpdated`,
`AnalysisDataPath` apontam para o ficheiro ANLZ.

UI: `AnalyzeBPMRange`, `MasterBPMChecker`, `BpmBaseList@browse`, `BpmComparator@browse`,
`BPMScore@editfrw`.

---

## 2. Detector de tom (KEY) — `analyzer` + TensorFlow

O detector de tom corre na **análise offline**, dentro de `analyzer::CBeatAnalyzeLib` /
`CBeatAnalyzeCallback` / `CBeatAnalyzeThread`, orquestrado por `BeatInfoAnalyzer::analyze()`
(ambos em namespace `analyzer`, separado do motor).

**A inferência é TensorFlow C API**, confirmado pelas strings de import:

```
TF_NewGraph → TF_GraphImportGraphDef → TF_NewSession → TF_SessionRun → TF_DeleteSession
tensorflow.dll (89,8 MB) é carregado; vd_param.pb (6,8 MB) é o GraphDef
```
Dados dos tensores: `TF_FLOAT`, `TF_INT32`, `TF_ALLOCATETensor`, `TF_TensorByteSize`,
`TF_GraphOperationByName` (acesso a nós por nome).

**Nomes de tensores observados no binário** (entradas/saídas do modelo):
`bpmvalue`, `keyvalue`, `keyTypeData`, `keyTypePattern`, `keyMap`, `beatCountLabel`,
`keyMappingName`, `keyMappingXml`, `keyMappings`, `InputBatch`, `InputSelect`,
`inputLChannel`, `inputRChannel`, `inputLRChannel`, `Softmax`, `bpmControler`.

⚠️ `vd_param.pb` **não é um GraphDef protobuf standard** (medido em 2026-12-07): os primeiros
bytes são `2d d2 bf e1 a1 36 90 01 61 b8 63 86 6e 92 7b f1`, o parse wire-format devolve 0 nós
`NodeDef`, e a entropia é **8.000 bits/byte** (uniforme — não é compressível). É **cifrado**.
Estrutura do ficheiro:
```
tamanho  = 6.758.760 bytes
[0:8]    = header de 8 bytes (2d d2 bf e1 a1 36 90 01)
[8:]     = 6.758.752 bytes = 422.471 blocos de 16 bytes EXACTOS
```
O alinhamento exacto em 16 bytes depois do header indica **AES-256-CBC/CTR com IV de 8 bytes**,
o que encaixa nos imports do binário: `EVP_aes_256_cbc`, `EVP_aes_256_ctr`,
`AES_set_decrypt_key`, `AES_cbc_encrypt`, `EVP_DecryptUpdate`. A chave não é literal ASCII no
binário (foi procurada: 13.600 candidatos, nenhum comUUID de credencial); é provavelmente
derivada ou embutida como dados. **A arquitectura da rede continua por recuperar** — mas já se
sabe que está cifrada de propósito, o que é informação em si.

Persistência do tom: tabela `djmdKey` com colunas `KeyID`, `ScaleName`; `djmdContent.KeyID`
é a FK. UI: `AnalyzeKey`, `enableKeyAnalysis`, `keyAnalysisLabel`,
*"Displays the key of the track. If not shown, right-click the track… and select [Analyze key]."*

---

## 3. Beat Grid / Quantização — `rbxfrm::FormattedBeatGrid` + `editfrw::BPMScore`

O beat grid **não é uma lista de tempos** — é um modelo em PPQ com secções de BPM:
```
BPMScore        (editfrw) — BPM por secção, com insert/delete/clip por intervalo de amostras
PositionScore   (editfrw) — posição (PPQ) por secção
ScoreSet        (editfrw) — agrega: scoreLength, scoreLengthMsec, scoreBPM, getSectionAt
ImaginarySongGrid (editfrw) — grade sintética para faixas sem análise
FormattedBeatGrid (rbxfrm) — o modelo em runtime
```

Conversões observadas (a "matemática" do grid):
```
rbxfrm::FormattedBeatGrid::positionMsToPpq        ← ms → PPQ
rbxfrm::FormattedBeatGrid::positionPpqToSample    ← PPQ → nº de amostra
rbxfrm::FormattedBeatGrid::relativelyQuantizedPosMs ← posição quantizada RELATIVA
rbxfrm::FormattedBeatGrid::goodPlaceSample        ← "bom lugar" (batida válida)
rbxfrm::FormattedBeatGrid::getSamplePosBeyondBeats ← salta N batidas
rbxfrm::FormattedBeatGrid::getBeatLengthMs        ← duração da batida
rbxfrm::FormattedBeatGrid::getSectionBpm          ← BPM da secção corrente
rbxfrm::FormattedBeatGrid::reflectSample          ← reflecte na grade
rbxfrm::FormattedBeatGrid::adjustToBeContainedInLoopRange
editfrw::PositionScoreHelper::songPPQToSongMsec / scorePPQToScoreMsec
```
`CuePoint::isOnBeatGrid` — verifica se um cue cai na grade (base do Quantize).

**Unidade PPQ confirmada**: o tokenizer interno usa o formato `ppq!KN` (K pulsos, N notas) e o
debug log emite `HotCue : ID=%3d  in(PPQ)=%5.1f` — i.e. PPQ em **pulsos fracionários**, não em
quarter-notes. As posições de hot cue/loop são guardadas em PPQ
(`HotLoop (in,out)(PPQ)`, `MemoryCue in(PPQ)`, `MemoryLoop (in,out)(PPQ)`,
`ActiveCensor (in,out)(PPQ)`), o que as torna **independentes do BPM** — trocar o BPM da faixa
não move os cues. É o desenho certo e vale a pena replicar.

Ajuste manual de grade (`djplay::BeatGridAdjustment`, subclasses RTTI observadas):
`MoveBeatPos`, `ExpandBeatInterval`, `DoubleBeat`, `SetFirstBeat`, `Set11Bars`, `ApplyNewBpm`.

Ajuste automático no import: `BeatGridProcessor` / `BeatGridProcessorImpl` /
`BeatGridProcessInfo` (namespace `DjController`) — *"Automatically fix misalignment of BeatGrid
and/or CUE points for mp3 files which have been imported before version 1.5.4"*.

---

## 4. SYNC — `rbxfrm::SyncManager` + `LocalSyncManager` + master/slave behavior

**Há dois gestores de sync distintos**, e é a chave da arquitectura:

| Gestor | Símbolos | Papel |
|---|---|---|
| `rbxfrm::SyncManager` | `decideSyncMaster`, `notifyMasterChange`, `getCurrentSyncMaster`, `addSyncMaster`, `addSyncSlave`, `addListener`, `broadcastSyncMasterPlayHead`, `updateAllSlaveSyncRate`, `onAnyoneNominatedAsSyncMaster`, `syncStartStopStatus` | abstracção; núcleo de eleição de master e propagação |
| `rbxfrm::LocalSyncManager` | `reqSetBaseTempoRatio`, `reqSetBaseBpm`, `getPlayHead`, `isSyncEnabled`, `addParentSyncSlave`, `onAboutToBeSyncMaster` | implementação local (deck↔deck) |

`DjUnitAudioGraph::connectAllPlayerToSyncManager` liga **todos** os players ao gestor — o sync é
um cidadão de primeira classe no grafo de áudio, não uma característica de UI.

**Os "behaviours" (padrão Strategy):**
```
ISyncMaster / ISyncSlave / ISyncMasterManager / ISyncSlavePlayer    ← interfaces
DjSyncMasterBehavior    — doPause, doPlay, doSetBaseTempoRatio, getPlayingPos,
                          getSubPriorityAsSyncMaster, shouldControlCurrentSyncMaster,
                          shouldControlCurrentSyncMasterTempo, onPlayModeChanged
DjSyncSlaveBehavior     — onPlayWithSyncReq, onHotCueLaunchWithSyncReq, onReloopWithSyncReq,
                          onLoopCutWithSyncReq, onAutoBeatLoopWithSyncReq, onSlipBeatLoopWithSyncReq,
                          onInstantDoublesReq, onSequenceLoadPlayingPositionReq,
                          onSetBaseTempoRatioReq, onSetBaseBpm, updateSyncRate, triggerWithAdjust
DjSyncSlaveBehaveDispatcher — changeBehaviorIfNeeded, getCurrentState, getSyncPolicy,
                          setSyncPolicy, setMultiBpmSync, isMultiBpmSync,
                          onSyncPlayPositionMsAtReq, syncStartStopStatus
BpmSyncBehavior / BeatSyncBehavior / DvsBpmSyncBehavior   ← variantes
```
`DjPlayerRepository::getSyncMasterUnit` / `doGetSyncMasterUnit` resolvem quem é o master.

**A política de sync** é o enum `BeatSyncPolicy` em namespace `DjPlayerDef`, acessível por
`DjPlayerUnit::setBeatSyncPolicy` / `DjPlayerUnitState::getBeatSyncPolicy`, e muda por evento
(`onBeatSyncPolicyChangedTask`).

**Modos confirmados pelas strings de UI:**
- **Beat Sync** — *"the BPM and beat position of the track playing on the deck are automatically
  synchronised with those on the deck set as the sync master."*
- **BPM Sync** — *"the BPM of the track being played on that deck is automatically synchronised
  with that on the deck set as the sync master."* (só o BPM; sem fase)
- `enableMultiBpmSync` + `setMultiBpmSync` — sync multi-BPM (passo duplo/metade).
- Restrição real: *"Beat grid adjustment is allowed only while PRO DJ LINK is not activated."*
  e *"Out of range. BPM Sync is not available because Tempo Range exceeds 100%."*

**Ableton Link** está embutido como cidadão de primeira classe (`AbletonLinkUnit` +
`IAbletonLinkControl/State/StatListener`, com `onAbletonLinkTempoChangedTask`,
`onAbletonLinkQuantumChangedTask`, `doEnableMetronomeTask`, `doSetBpmTask`,
`doSetQuantumTask`, `enableStartStopSync`, `getSyncRate`, `addMetronome`) — o motor pode ser
master ou slave de uma sessão Link.

---

## 5. Pitch e alinhamento de grade (a tua pergunta) — `SlavePlayerFunctions`

Quando moves o pitch **à mão** ou por sync, o alinhamento da grade do deck secundário à do
primário é feito por um pacote dedicado:

```
rbxfrm::SlavePlayerFunctions::getDiffPpqWithMaster    ← desvio em PPQ entre slave e master
rbxfrm::SlavePlayerFunctions::triggerAtQuantizedPos  ← reposiciona na posição quantizada
rbxfrm::SlavePlayerFunctions::triggerWithBeatSync    ← dispara o sync por batida
rbxfrm::DjSyncSlaveBehavior::triggerWithAdjust       ← o "ajuste" fino ao master
rbxfrm::DjSyncSlaveBehavior::updateSyncRate          ← recalcula a taxa de sync
rbxfrm::SlaveDjPlayerStateReqirements::getSyncRate  ← taxa exigida ao slave
rbxfrm::SlaveDjPlayerStateReqirements::isBpmWithinRange     ← BPM dentro do Tempo Range?
rbxfrm::SlaveDjPlayerStateReqirements::isSyncablePlayPositionMsAt ← posição sincronizável?
rbxfrm::ClipSynchronizer::doSync                    ← sincronização de clip (pads/sampler)
```

**O fluxo observado:**

1. O master publica o seu *playhead*: `SyncManager::broadcastSyncMasterPlayHead` /
   `LocalSyncManager::getPlayHead`.
2. Cada slave recebe e calcula o desvio em **PPQ** (não em ms): `getDiffPpqWithMaster`.
   Como a posição do master é conhecida em PPQ e o slave também, a diferença é directamente
   "quantas batidas estou adiantado/atrasado" — independente do BPM de cada faixa. É por isso
   que funciona com BPMs diferentes e tempos de compasso diferentes.
3. `SlaveDjPlayerStateReqirements::getSyncRate` devolve o ratio que o slave **deveria** ter para
   igualar o master (`masterBPM / slaveTrackBPM`, dentro do Tempo Range).
4. `DjSyncSlaveBehavior::updateSyncRate` aplica esse ratio — e é aqui que entra o pitch:
   `StretchBehavior::updatePlayingSpeed`, `StretchBehavior::calculateBlockInputSamples`.
5. Se houver desvio de fase, corrige-se por **salto na posição**, não por mudança de velocidade:
   `triggerAtQuantizedPos` / `triggerWithAdjust` / `movePlayPositionMs`. A string de debug
   `beatIndex = %d, playTime = %f, beatTime = %f, diffTime = %f` mostra exactamente este
   cálculo (índice de batida, tempo de reprodução, tempo da batida alvo, diferença).

**Papel do Master Tempo (o teu "grade alinha"):**
- `MasterTempo` desligado (default no modo DJ): mudar o pitch muda a **velocidade de leitura**,
  o tom acompanha, e a grade **alarga/aperta** visualmente — porque o grid é derivado da posição
  de leitura (`StretchableAudioSource::getXSpeed` / `getRealXSpeed`, `read`).
- `MasterTempo` ligado: o motor entra em **time-stretch** (`StretchablePlayerCore::doSetStretchMode`,
  `StretchBehavior::updateTimeStretchMode`, `execSetMasterTempoType`) para preservar o tom; a
  velocidade de leitura fica **independente** do pitch, e a grade mantém a sua densidade.
  UI: *"If Master Tempo is active, Loop samples are always played with the original pitch."*
- Estado exposto: `DjPlayerUnitState::doesMasterTempoEnabled`, `getTempoRatioDiffPercent`.

**Stretch (o DSP que sustenta o pitch):** `rbxfrm::f2dsp` com `FftBuffer` (init/setInput/
setOutput/preSetInput/preSetNum), `HanningWindow::executeInputData`, `FGPRImpl`
(`init`, `initJump`, `modifyParameter`, `modifyPhaseToComplex`), `TimeStretchFGPR::operate`,
`PitchTimeStretchFGPR::operate`, `dsp::SrcCore` (rate converter). `FftBuffer` + `HanningWindow` +
phase vocoder = STFT.

---

## 6. Key Lock — `rbxfrm::StretchablePlayerState::isProcessingSimpleKeyLock`

**Achado importante:** o rekordbox tem **dois** mecanismos distintos, e o nome engana:

| Nome | Símbolos | O que faz |
|---|---|---|
| **Key Lock** (verdadeiro) | `isProcessingSimpleKeyLock`, `isExhaustedKeyLockBuffer` em `StretchablePlayerState`, `StretchableAudioSource`, `DjPlayerUnitState`, `f2dsp::TimeStretchManager`, `editfrw::EditPlayerUnit` | **time-stretch** para preservar o tom ao mudar a velocidade — o FGPR (§5) |
| **Semitone / KeyShift** | `execShiftPlayKeySemitone`, `shiftPlayKeySemitone`, `StretchablePlayerCore::execSetMasterTempo` | **pitch shift** (muda o tom, não o tempo) |

Distinção real: Key Lock * preserva* o tom quando o tempo muda; Semitone *altera* o tom sem
mudar o tempo. Estão em cadeias separadas:
```
Key Lock:  StretchBehavior::updateTimeStretchMode → doSetStretchMode → TimeStretchManager
SEMITONE:  StretchablePlayerCore::execShiftPlayKeySemitone → StretchableAudioSource::shiftPlayKeySemitone
           (apoiado por dsp::PitchSimpleCrossFade::prepareSimpleToSimple / writeCrossFadeData)
           e dsp::PitchTimeStretchFGPR para o caso com alteração de tempo simultânea
```
A ponte entre os dois: `StretchBehavior::convertSemitoneDiff` e
`DjPlayerUnitState::getDiffSemitoneOnTempoRatio` — converte entre "diferença de semitons" e
"ratio de tempo", que é como o sync de tom e o Key Lock partilham o mesmo motor.

A função de re-acerto de tom no playback: `StretchablePlayerCore::execSetMasterTempoType` +
`doSetMasterTempoTypeTask`, e o evento `onDiffSemitoneOnTempoRatioChangedTask`.

---

## 7. Waveform — `analyzer::WaveCreator` / `ZoomWaveCreator` + `PeakDetectorUnit`

**Sim: o mecanismo de construção da waveform foi localizado, e confirma o formato que já tinha
decodificado nos ficheiros do disco.**

Ficheiros de saída (escritos pelo próprio rekordbox):
```
USBANLZ/…/ANLZ%04X.DAT      ← cabeçalho PMAI + caminho PPTH (não é waveform!)
USBANLZ/…/ANLZ0000.EXT      ← a análise real
```
Ambas as nomes aparecem como literais de formato (`ANLZ%04X.DAT`, `ANLZ0000.DAT`,
`ANLZ0000.EXT`), juntamente com `05d.DAT` e `PIONEER/USBANLZ`.

Assinaturas de chunk PWV observadas no binário — **distintas** das tags `PWV4`/`PWV5` que
aparecem nos ficheiros:
```
CHPWVCH   CHPWVC   FHPWVC   CHPWVCH   E PWV2
```
Isto sugere que o gravador escreve chunks do tipo `PWV` com cabeçalho de canal (`CH`) / de
fragmento (`FH`) — coerente com *"Type of the Overview Waveform"*, *"Phrase (Full Waveform)"*,
*"Vocal (Full Waveform)"* e com `WaveFormV2/V4`, `WaveFormH2/H4` observados no RTTI do
`VideoView` do controlador virtual RZX. O detalhe exacto dos bytes depende do `WaveCreator`.

Classes envolvidas:
```
analyzer::WaveCreator          ← gravador da waveform
analyzer::ZoomWaveCreator      ← variante aumentada ("zoom wave")
analyzer::CMusicAnalyzeFile / CAnalyzerIF / CAnalyzerCB   ← interface de análise
analyzer::CUE_EXT_DATA / cue_ext_data_t                   ← dados extendidos de cue
db::ColorZoomWaveData           ← dados de cor/zoom persistidos na base
rbxfrm::PeakDetectorUnit       ← detecção de picos no motor (AddTask/PeakDataTask/RemoveTask)
dsp::EnvelopeGenerator::createEnvelope + SimpleEnvelopeMaker + UnitEnvelopeMaker + EnvelopeGeneratorArray
```
A construção da waveform de exibição passa por **envelope**: `EnvelopeGenerator::createEnvelope`,
com duas implementações (`SimpleEnvelopeMaker` e `UnitEnvelopeMaker`) e um contentor
(`EnvelopeGeneratorArray`). Do lado da UI, `editapp::DetailedWaveForm` / `WholeWaveForm` /
`WaveFormPanel` / `PaletteWaveForm` consomem-na (com `createScoredWholeWavePoint`,
`setScoreData`, `updateWave`).

O `EnvelopeGenerator` casa com os chunks `PWV5`/`PWV4` que decodifiquei: um envelope de picos
(2 B/peak, int16 BE, baseline −128) e uma waveform colorida (2.400 pontos × 3 B RGB, fixa).

Outros sistemas de onda no mesmo binário: `MixerParam` (`GainHighC/GainLow/PeakHighC/PeakLow`
em `djmdMixerParam` — o ganho e o pico por faixa são **persistidos**, não recalculados),
`djmdSampler`, `DjmdSamplerGain` etc.

---

## 8. Onde cada coisa é persistida (correlação com o relatório REA anterior)

O SQL literal do binário confirma integralmente o schema `djmd*` reconstruído do
`rekordboxAgent`:
```
select __COLUMNS__, djmdKey.ScaleName from djmdContent left outer join djmdKey on djmdContent.KeyID = djmdKey.ID
select ID, ContentID, InMsec, InFrame, InMpegFrame, InMpegAbs, OutMsec, OutFrame, OutMpegFrame,
       OutMpegAbs, Kind, Color, ColorTableIndex, ActiveLoop, Comment, BeatLoopSize, CueMicrosec,
       InPointSeekInfo, OutPointSeekInfo from djmdCue where rb_local_deleted = 0
select CueUpdated, AnalysisUpdated, TrackInfoUpdated from djmdContent where rb_local_deleted = 0
select count(ID) as numCues from djmdCue where rb_local_deleted = 0
DELETE FROM djmdCue WHERE ContentUUID IN(__IDs__);
UPDATE contentCue SET Cues = '[]', rb_cue_count = 0, rb_data_status = 257 ... WHERE ID IN(__IDs__)
CREATE INDEX `djmd_cue__content_i_d_rb_local_deleted` ON `djmdCue` (`ContentID`, `rb_local_deleted`)
```
Conclusão sólida: **o `master.db` do rekordbox 6.6.8 é SQLite com cifra** (magic `7782f1a3`, não
`SQLite format 3`); o motor abre-o com `sqlite3.dll` + `libcrypto-1_1-x64.dll` (34 imports de
OpenSSL) — assinatura clássica de **SQLCipher**. Tratamento de deleted: `rb_local_deleted`
(tombstone lógico) com `rb_local_usn`, `rb_data_status` (0/257), `rb_local_synced` — exactamente
o protocolo de sincronização incremental que já tinha observado no agente.

---

---

## 11A. Fase III — código real descompilado (o problema do timeout resolvido)

### 11A.1 Porque é que o rekordbox.exe fazia timeout no Ghidra

O import headless do PE leva **poucos segundos**. O custo vinha dos **auto-analyzers**, e o
principal era o `Decompiler Parameter ID`, que descompila **todas** as funções da árvore de
chamadas só para inferir `__fastcall` vs `__usercall`. O `Call Convention ID` faz o mesmo pela
segunda vez.

Nomes exactos (obtidos com um script Ghidra nativo — `ClassSearcher.getInstances(Analyzer.class)`):

| Analyzer | Tipo | Custo | Nome válido para `REA_GHIDRA_DISABLED_ANALYZERS` |
|---|---|---|---|
| Decompiler Parameter ID | Function | descompila tudo | `Decompiler Parameter ID` |
| Call Convention ID | Function-Signatures | descompila tudo | `Call Convention ID` |
| Decompiler Switch Analysis | Instructions | descompila | `Decompiler Switch Analysis` |
| Windows x86 PE RTTI Analyzer | Byte | varre secções | `Windows x86 PE RTTI Analyzer` |

> ⚠️ `Decompiler Parameter ID Analyzer` (com sufixo) é **rejeitado**: `not an analyzer in this
> Ghidra installation`. O nome exacto não tem o sufixo.

### 11A.2 O `.pdata` — limites de função sem analisar nada

O directório de excepção do MSVC (`.pdata`, 1.562.520 bytes) contém um registo de **12 bytes**
por função. São **130.210 funções com início e fim exactos** — o que responde a "que função
contém este endereço" **sem correr uma única análise**. Isto é o que torna o xref de strings
determinístico.

### 11A.3 Pipeline final (validado)

```
1. rtti_vftable.py  ──► 7.545 TypeDescriptors → 11.342 COLs (pSelf self-check)
                        → 6.192 classes → 123.330 RVAs de método
2. xrefs.py         ──► .pdata + RIP-relative scan
                        → string literal → função RVA (modRM = 00 xxx 101)
3. TargetedDecomp   ──► analyzeHeadless -noanalysis + DecompInterface
                        → descompila só os 726 métodos-alvo
```

O `DecompileInterface` do Ghidra devolve **pseudocódigo C real** sem precisar de execução nem
disassembler externo. A corrida completa está em `scratch/rea-rb/decomp/decomp_out.txt`.

### 11A.4 A árvore de código-fonte do rekordbox (embutida no binário)

Os asserts do MSVC embutiram os caminhos. Isto dá a **estrutura real do código-fonte** — o
equivalente a ter o repositório:

```
rekordboxdj release\
├── rbxframeworx\source\audio\
│   ├── audiosource\reader\filereader\filereader.cpp
│   ├── audiosource\reader\readerowner.h
│   └── dsp\float2module\
│       ├── timestretch\fgpr\                     ← FGPR = directório do time-stretch
│       │   ├── dsp_pitchsimplecrossfade.cpp
│       │   └── dsp_simplecrossfade.cpp
│       └── timestretch\float2_timestretchmanager.cpp
└── comlib\source\db\server\dbserver\psvdbmain.cpp
```

Consequências concretas:

1. **FGPR é o nome do módulo de time-stretch do rekordbox**, não um acrónimo de algoritmo —
   é o directório onde vivem as classes `dsp::TimeStretchFGPR` / `dsp::PitchTimeStretchFGPR`.
   Para o djdeck, a cópia equivalente é `f2dsp::TimeStretch`.
2. **O core chama-se `rbxframeworx`** — daí o namespace `rbxfrm` que se vê em todo o RTTI.
3. **`comlib` é a biblioteca partilhada** e contém o namespace `db`. O `psvdbmain.cpp` confirma
   que o acesso à base passa por um processo/servidor próprio.

### 11A.5 Funções de detecção de tom encontradas por xref

O detector de tom **não tem vtable** (é código livre, por isso não aparece no RTTI). Foi
encontrado por xref da literal `"AnalyzeKey"`:

| Função | Tamanho | Nota |
|---|---|---|
| `0x11379f0` | 6.161 bytes | `AnalyzeKey` — corpo grande, é o detector |
| `0x1139210` | 1.935 bytes | `AnalyzeKey` |
| `0x11399b0` | 5.933 bytes | `AnalyzeKey` |

Mais a string que revela a **dependência do motor**: `"invalid chromaticities"` e
`"inconsistent chromaticities"` em `0x15ee750`/`0x15ee870` — **"chromaticities" é o nome
técnico de croma**, o que confirma que a análise de tom é feita num espaço cromático
(provavelmente um vetor de 12 classes), e não por comparação direta de espectro.

E a string de UI que fecha o ciclo:
> `KEY SYNC unavailable. Analyze key and load onto 2 or more decks. Or the key is out of range.`

Ou seja: o Key Sync exige **análise de tom prévia** e **mínimo de 2 decks** — não adivinha
nada em tempo real.

---

### 11A.6 Schema `manage_tbl` — a ordem exacta das colunas

Recuperada lendo o construtor que faz *push* dos nomes para o vector (função `0x11379f0`,
que descompilada mostra 21 chamadas `push_back` em sequência):

```
SongID, SongFilePath, AnalyzeFilePath, AnalyzeStatus, AnalyzePhrase, AnalyzeKey,
AnalyzeBPMRange, RekordboxVersion, AnalyzeVersion, TrackID, TrackCheckSum, Duration,
AnalysisType, OSVersion, UploadStatus, Modified, DateUpload, DateDownload,
AnalyzeFingerPrint, StreamingProvider, StreamingTrackID
```

O que devolve isto ao djdeck, directamente:

| Coluna | Para que serve |
|---|---|
| `AnalyzeKey` | o tom já detectado (o Key Sync lê daqui, por isso exige análise prévia) |
| `AnalyzeBPMRange` | o **BPM é guardado como gama**, não valor único — confirma §3 |
| `AnalyzeStatus` | estado da análise (novo/analisado/erro) |
| `AnalyzeVersion` | compatibilidade: quando muda, a análise refaz-se |
| `AnalyzeFingerPrint` | fingerprint da faixa — análise incremental sem reprocessar |
| `TrackCheckSum` | verificação de integridade do ficheiro |
| `Duration` | duração em unidades próprias |
| `AnalysisType` | que tipo de análise correr |

### 11A.7 O *scoring* da batida, pelas strings de debug

`editfrw::PositionScore` (função `0x17aea30`, 3.333 bytes) despeja isto em modo debug:

```
======================================================================
ScorePos(PPQ): %5.1f  %5.1f  (length=%5.1f)
SongPos(PPQ): %5.1f  %5.1f  (length=%5.1f)
BPM is fixed
HotCue    :  ID=%3d  in(PPQ)=%5.1f
MemoryCue :  ID=%3d  in(PPQ)=%5.1f
HotLoop   :  ID=%3d  (in, out)(PPQ)=(%5.1f  %5.1f)
MemoryLoop:  ID=%3d  (in, out)(PPQ)=(%5.1f  %5.1f)
ActiveCensor:  (in, out)(PPQ)=(%5.1f  %5.1f)
Mute(O) / Mute(X)
```

Leitura: a posição da grade é pontuada em **PPQ** (fractional beat position), não em segundos —
mesma conclusão do §5, agora pelo lado do editor. E os critérios de pontuação são explicitamente
**HotCue, MemoryCue, HotLoop, MemoryLoop** — a grade é colocada onde os marcadores do DJ caem,
com *crossfade mute* e *active censor* (mute activo) a dizer onde não se pode cortar.

---

---

## 12. ⭐ O mecanismo do pitch/grade, decodificado (`SlavePlayerFunctions`)

Esta é a resposta directa à pergunta *"quando ajustamos o pitch, a grade do deck secundário
alinha-se à do primário"*. As nove funções de `rbxfrm::SlavePlayerFunctions` estão
descompiladas (`scratch/rea-rb/enriched2/enriched.json`).

### 12.1 As constantes do relógio do motor (medidas em `.data`)

| Global | Valor | Significado |
|---|---|---|
| `dRam_143eb3470` | `44.1` | **amostras por milissegundo** — o relógio nativo é a 44,1 kHz |
| `dRam_143eb3468` | `0.022675736961451247` | `1 / 44.1` exactamente — amostras → ms |
| literal `60000.0 / BPM` | — | **ms por batida** |
| literal `1.6666666666666667e-05` | — | `1 / 60000` — ms → batidas |
| literal `1.1920928955078125e-07` | — | `DBL_EPSILON` — guarda de arredondamento, não um limiar musical |
| literal `2.220446049250313e-16` | — | `DBL_TRUE_MIN` — teste "é diferente de zero" |

Consequência para o djdeck: **o rekordbox pensa em ms→batidas→amostras a 44,1 kHz**, e o
`60000/BPM` (ms por batida) é a ponte. Qualquer cálculo de sync que converta BPM→segundos e
não BPM→ms vai acumular erro de 1000× na formatação.

### 12.2 `0x184a850` — o alinhamento da grade ao ajustar o pitch

```c
dVar5 = (double)param_7 * *param_3 * 1.6666666666666667e-05;   // alvo(ms) * BPM / 60000 = batidas
dVar7 = 0.0;
if ((0.0 <= dVar5) && (dVar7 = param_6 * 0.5, dVar5 <= param_6 * 0.5)) {
  dVar7 = dVar5;                          // janela de disparo, limitada a MEIA batida
}
dVar5 = (double)(int)(auVar6._0_8_ / param_6) * param_6;        // piso no múltiplo da batida
if (1.1920928955078125e-07 <= ABS(auVar6._0_8_ - dVar5)) {
  dVar5 = dVar5 + param_6;                // ...arredonda para a batida MAIS PRÓXIMA
}
dVar5 = dVar5 - auVar6._0_8_;             // deslocamento até essa batida
if (param_6 - dVar7 < dVar5) {
  dVar5 = dVar5 - param_6;                // se passa de meia batida, dá a volta
}
auVar6._0_8_ = (60000.0 / *param_3) * dVar5 * dRam_143eb3470;   // batidas -> ms -> AMOSTRAS
iVar2 = (int)auVar6._0_8_;
if (iVar2 < param_5) {                    // param_5 = salto máximo permitido
  (**(code **)(*param_2 + 8))(param_2, dVar7, iVar2, iVar3);    // <<< SEEK(fade, amostras, 0)
  return 1;
}
```

**Leitura, em cinco passos:**

1. Converte a posição-alvo de **ms para batidas** (`ms × BPM / 60000`).
2. **Arredonda para a batida mais próxima** da grade — não para a batida anterior, à batida
   *mais próxima*.
3. Calcula o deslocamento em batidas até essa batida.
4. Se o deslocamento passar de **meia batida** (`param_6 × 0.5`), dá a volta em vez de avançar.
5. Converte o deslocamento para **amostras a 44,1 kHz** e faz **um único `seek`** com um
   tempo de *fade*, mas **só se o salto for menor que `param_5`**.

Se o salto exceder `param_5`, a função devolve 0 — **não salta**. Isto é o que impede que um
toque no pitch a meio da faixa telemóve o deck uma música inteira.

### 12.3 `0x184a180` — a razão de tempo do sync (o que copia do mestre)

```c
iVar6 = piVar8[2];              // fim do intervalo de batidas mandado pelo mestre
iVar3 = *piVar8;                // início do intervalo
dVar11 = (double)(vtab+0x60)(slave, iVar4, iVar5);   // BPM MEDIDO nesse intervalo
auVar12._0_8_ = dVar14 * dRam_143eb3468;             // nº de batidas × (1/44.1)
iVar6 = func_0x00014024a9b0((double)(int)auVar12._0_8_ * dVar11 * 1.6666666666666667e-05, dVar13);
(**(code **)(*param_2 + 0x18))(param_2,
   (dVar11 * *param_3) / (((auVar12._0_8_ * 60.0) / dVar14) * (double)iVar6), 1);
```

A razão final é **`(BPM do intervalo × desvio pedido) / (BPM do mestre em ms × factor de fase)`**.
Ou seja: o slave **mede o seu próprio BPM no intervalo de batidas que o mestre pediu**, e
depois ajusta a taxa pela razão — não copia o BPM do mestre cegamente.

### 12.4 `0x184a480` — o critério de salto vs. afinação fina

```c
uVar1 = FUN_141849e50(param_2[2], param_3, lVar4, *(undefined4 *)(lVar4 + 0x14), param_2[2]);
if (9 < (int)((uVar1 ^ (int)uVar1 >> 0x1f) - ((int)uVar1 >> 0x1f))) {   // abs > 9
    iVar2 = FUN_141849820(extraout, lVar4, uVar1);
    ...
    (**(code **)(*param_2 + 0x10))(param_2, 0, iVar2, *(undefined1 *)(lVar4 + 0x10));
}
```

**O limite é 9** (provavelmente 9 batidas ou 9 amostras conforme a unidade de retorno de
`FUN_141849e50`): abaixo disso o sync **afina**, acima disso **salta**. A expressão
`(uVar1 ^ (int)uVar1 >> 0x1f) - ((int)uVar1 >> 0x1f)` é o padrão MSVC de valor absoluto de um
`int` sem branch.

### 12.5 O detector de BPM — constantes lidas no código

`rbxfrm::AutoBPMDetectorUnit`, função `0x1794000` (setup):

```c
iVar6 = (int)param_2;
if (iVar6 < 1) {
  iVar6 = 0xac44;          // 0xAC44 = 44100  -> SAMPLE RATE POR OMISSÃO
}
uVar11 = 0x200;            // 0x200 = 512     -> TAMANHO DO BUFFER/FFT POR OMISSÃO
if (0 < (int)param_3) {
  uVar11 = param_3 & 0xffffffff;   // override explícito do tamanho
}
param_1[7] = (longlong)dVar15;     // guarda a sample rate
*(int *)(param_1 + 8) = iVar10;    // guarda o tamanho do buffer
```

E a função de processamento por bloco `0x17939a0` — esta é a máquina do detector:

```c
iVar6 = *(int *)(param_1 + 0x280);      // HOP
if (iVar7 < iVar6) break;               // ainda não há amostras suficientes -> espera
iVar2 = *(int *)(param_1 + 0x27c);      // índice de canal
if (iVar2 == 2) {
  do {
    FUN_1417d9810(uVar5, pfVar8, *(uint *)(*(longlong *)(param_1 + 0x110) + 0x20c));
    fVar12 = 0.0;
    for (n = count; n != 0; n--) {
      if (fVar12 <= *pfVar8) fVar12 = *pfVar8;   // MAXIMO do buffer transformado
      pfVar8++;
    }
    FUN_1417932b0(param_1, fVar12, uVar9);        // regista o pico por canal
    ...
    iVar6 = iVar6 - *(int *)(param_1 + 0x28c);     // LIMIAR: conta picos acima do threshold
    ...
  } while ((int)uVar9 < 3);                        // TRÊS canais
}
iVar7 = iVar7 - iVar6;                             // consome o hop
iVar2 = iVar2 + 1;
if (iVar2 == 3) iVar2 = 1;                         // ciclo 1 -> 2 -> 1 -> 2
```

**O que isto diz:**

| Factual | Onde está |
|---|---|
| sample rate por omissão **44100 Hz** | `0x1794000` (`0xAC44`) |
| tamanho de buffer/FFT por omissão **512** | `0x1794000` (`0x200`) |
| o detector processa **3 canais** (loop `uVar9 < 3`) | `0x17939a0` |
| o índice de canal **cicla 1→2→1→2** (nunca 0) | `0x17939a0` |
| o passo é um **HOP** (`param_1 + 0x280`), não por amostra | `0x17939a0` |
| a transformação produz um buffer de onde se extrai o **MÁXIMO** | `0x17939a0` |
| o **limiar** (`param_1 + 0x28c`) é subtraído — conta só picos acima dele | `0x17939a0` |
| cada bloco é duplo (buffer ×2) — `*piVar12 = iVar10 * 2` | `0x1794000` |

O "canal 0" não existe no ciclo porque o detector trabalha sobre pares — é consistente com
trabalhar sobre a soma/média de estéreo (mono) mais um canal derivado, ou com um índice de
*buffer* alternado (L/R). O valor exacto de `param_1 + 0x28c` (o limiar) é lido de um
*field* configurável, por isso não é uma constante — mas o **critério** (contar picos acima
de um limiar sobre o máximo de uma transformada) já está confirmado.

### 12.6 O que o djdeck deve copiar disto

| Comportamento rekordbox | Onde está no djdeck |
|---|---|
| medir o desvio em **batidas**, não em segundos | `DeckSyncController` — validar |
| arredondar à **batida mais próxima**, com *wrap* a meia batida | `DeckPlayer::seek` |
| **salto máximo** `param_5` — acima dele, não salta | **a verificar** |
| limite **9** entre afinar e saltar | **a verificar** |
| `ms × 44.1 = amostras` (relógio a 44,1 kHz) | `DeckPlayer` / `AnalysisLibrary` |

---

---

## 13. Dicionário de constantes — os números, medidos no código

Todas as linhas abaixo foram lidas das funções descompiladas. O que está em "valor" é o
**literal que sai do compilador**, não uma inferência.

### 13.1 Detector de BPM (`AutoBPMDetectorUnit::0x1794000`)

Todos derivados de `dVar15` = **sample rate** (44100 por omissão):

```c
func_0x00014024a9b0(dVar15 * 8.333333333333333e-05 + 1.5e-08)  → param_1+0x50   // HOP
func_0x00014024a9b0(dVar15 * 1.7             + 1.5e-08)  → param_1+0x284
func_0x00014024a9b0(dVar15 * 0.32            + 1.5e-08)  → param_1+0x288
func_0x00014024a9b0(dVar15 * 0.010666666666666666 + 1.5e-08) → param_1+0x28c  // LIMIAR
```

| Constante | Fórmula | A 44,1 kHz | Papel |
|---|---|---|---|
| `8.333333333333333e-05` | = `1/12000` ex. | 3,68 | **hop** do detector |
| `1.7` | — | 74.970 | janela de pico longa (≈1,7 s) |
| `0.32` | — | 14.112 | janela de pico média (≈0,32 s) |
| `0.010666666666666666` | = `1/93,75` ex. | 470,4 | **limiar** do onset (≈10,7 ms) |
| `0xAC44` | — | — | **sample rate por omissão = 44100** |
| `0x200` | — | — | **tamanho de buffer por omissão = 512** |
| `1.5e-08` | — | — | histerese adicionada antes do arredondamento |

### 13.2 O limiar adaptativo do onset (`PeakDetectorUnit`/BPM, `0x17932b0`)

```c
fVar11 = fVar11 * 0.9943347;                    // DECAIMENTO do pico corrente
if (fVar11 <= 0.003162278) fVar11 = 0.003162278;
if (param_3 == 0) fVar10 = 0.65; else fVar10 = 0.75;   // 65% no canal 0, 75% nos outros
fVar10 = fVar10 * fVar11;                       // o limiar É UMA FRACÇÃO do pico corrente
if (fVar10 <= 0.003162278) fVar10 = 0.003162278;
if (param_2 <= fVar10) return;                  // abaixo do limiar -> não é onset
```

| Constante | Valor | Identidade |
|---|---|---|
| decaimento do pico | `0.9943347` | ≈ −0,82 % por iteração |
| **limiar canal 0** | `0.65` | 65 % do pico corrente |
| **limiar outros canais** | `0.75` | 75 % do pico corrente |
| **piso** | `0.003162278` | = `10^-2,5` ex. (−25 dB em amplitude) |
| contador | `0xffff` | saturador de 16 bits (65535) |
| frame | `1 << 4` = 16 bytes | frame estéreo float |

### 13.3 Sync (`DjSyncMasterBehavior`, `SlavePlayerFunctions`)

| Constante | Função | Significado |
|---|---|---|
| `1.5` e `8.5` | `0x18f7780` | **janela de contagem de batidas** — só mede BPM se a contagem estiver em `(1,5 , 8,5)` |
| `0.001` | SYNC | tolerância (0,1 %) |
| `5.0`, `1.5` | SYNC | limites de desvio |
| `60000.0 / BPM` | SYNC | ms por batida |
| `1.6666666666666667e-05` | SYNC | = `1/60000` — ms → batidas |
| `44.1` / `1/44.1` | `.data` | amostras por ms (relógio a 44,1 kHz) |

Janela de BPM válida: `BPMManager::0x1712a70` usa `*pdVar2 <= 40.0 && *pdVar2 != 40.0`
ou seja — **BPM mínimo aceite = 40,0**.

### 13.4 Key Lock / time-stretch (`TimeStretchScratch`, `f2dsp`)

```c
dVar29 = ABS(diff) + *(double *)(param_1 + 0x28);          // acumulador fracionário
if (dVar29 <= 1.0001) { *(double *)(param_1 + 0x28) = snap; dVar29 = 1.0; }
else { dVar29 = dVar29 - (dVar29 - 1.0) * 0.0625; }        // relaxa 1/16 na direcção de 1.0
if (1.0 <= dVar29) { do { dVar29 = dVar29 - 1.0; ... } }   // consome unidades inteiras
```

| Constante | Valor | Papel |
|---|---|---|
| `1.0001` | snap tolerance | se a posição está a 0,01 % de um inteiro, **encaixa** |
| `0.0625` | = `1/16` | factor de relaxamento do excesso |
| `0.001953125` | = `2^-9 = 1/512` | passo relacionado com o buffer de 512 |
| `0.004999999888241291` | = `0,005` (float32) | tolerância de 0,5 % |
| `0.01`, `0.05` | — | limiares de decisão |
| **±8** | `TimeStretchFGPR` | **clamp de semitons** |

### 13.5 BPM mínimo e janelas de análise (`CBeatAnalyzeThread`, `BPMManager`)

```c
if (((double)uVar45 / (double)uVar20 <= 0.4179591836734694) || (7200.0 < uVar45/uVar20)) {
  // dados insuficientes -> descarta
}
```

- **BPM mínimo aceite: 40,0** (`BPMManager`).
- razão de análise válida: **`0.4179591836734694 < razão < 7200.0`**.
  O limite inferior é um literal sem identidade matemática óbvia (não é fração simples nem
  potência de 2); **7200** corresponde a 2 h × 3600 s/h. A razão em si exige o contexto do
  chamador, que ainda não foi lido.

### 13.6 Tabela de coeficientes (`0x1950d70`, 793 bytes)

Uma função gera 5 coeficientes por interpolação linear sobre uma percentagem `fVar2` com
joelho em **20**:

```c
fVar4 = 100.0 - fVar2;  fVar1 = fVar2 - 20.0;
c0 = fVar1 * 1.0875  + fVar4 * 0.6875;
c1 = fVar1 * 5.2002273 + fVar4 * 3.2875;
c2 = fVar1 * 0.0375  + fVar4 * 0.075;
c3 = ((fVar1 + fVar2) - 20.0) * 0.0125 + fVar4 * 0.05;
```

com `0.07692308` = `1/13` a servir de inclinação na zona `[-16, 3]`. O domínio e o nome da
tabela ainda não foram identificados (candidatos: filtro, EQ, ou curva de resposta a um
controlo de posição).

---

### 13.7 ⭐ O pipeline de análise, em código (`analyzer::CBeatAnalyzeThread`, `0x12e2100`)

Esta função configura o analisador. A regra de resampling está literalmente no código:

```c
uVar20 = *(uint *)(decoder + 0xa0);                    // sample rate da fonte
if ((uVar20 == 0xac44) || (uVar20 == 48000)) {
  // usa como está — 44100 OU 48000 passam directas
}
else if (uVar20 == (uVar20 / 8000) * 8000) {           // múltiplo de 8000
  uVar20 = 48000;                                      // → força 48000
  // destroi e recria o descodificador a 48000
}
else {
  uVar20 = 0xac44;                                     // 44100
  // destroi e recria o descodificador a 44100
}
...
iVar16 = 12000;
*(undefined4 *)(bufferStruct + 0x14c) = 12000;           // TAMANHO DO BLOCO DE ANÁLISE
```

**Especificação implementável, sem ambiguidade:**

| Fonte | Acção |
|---|---|
| 44100 Hz | usar tal e qual |
| 48000 Hz | usar tal e qual |
| múltiplo de 8000 (ex. 8000, 16000, 32000, 96000) | **resamplear para 48000** |
| qualquer outra | **resamplear para 44100** |

E o bloco de análise é **12000 amostras** (≈272 ms a 44,1 kHz; 250 ms a 48 kHz — quase
exactamente um quarto de segundo). Isto é provavelmente a origem do `hop = sr/12000` que
aparece em §13.1: **o detector salta uma unidade por cada 12000 amostras de fonte**.

Nota sobre a confirmação: `0xAC44 = 44100` aparece duas vezes independentes — como
*default* quando a sample rate não é dada (`AutoBPMDetectorUnit`) e como alvo de
resample (`CBeatAnalyzeThread`). Isso cruza as duas funções e torna o número sólido.

---

### 13.8 ⭐ O pipeline de análise tem 4 fases (`analyzer::CAnalyzerIF`)

A interface C do motor de análise (`0x111a160`–`0x111a490` e o vocabulário em `.rdata` perto
de `0x1436dc7xx`) mostra a estrutura completa:

```
"analyze A/B not finished"      → fase 1, sub-fase A
"analyze C/D not finished"      → fase 2, sub-fase C
"Timeout at BeatAnalyzeThread (1)" / "(3)" / "(4)"   → 3 TEMPORIZADORES numerados
"CBeatAnalyzeThread:" + MIN/MAX                        → o thread de análise regista min/max
"%s OK" / "%s NG"                                      → formato de resultado por faixa
"Dynamic"  /  "Normal"                                 → modos de análise
"150_frame_%d"                                          → padrão de nome de ficheiro
"Analysis Failed. There is not enough memory available."
```

Isto **cruza com o código do detector** e fecha a estrutura:

| Observação independente |Confirmação |
|---|---|
| o detector tem **4 chamadas de filtro** em `0x1793a10` (`FUN_141792ce0` ×4, com entrada/estado/saída próprios) | = as 4 sub-fases A/B/C/D |
| o índice de canal **cicla 1→2→1→2**, e o corpo do loop corre `uVar9 < 3` | = processa em pares, 3 canais por bloco |
| o parâmetro de tipo de análise está limitado a **1..3** (`if (3 < param_3 - 1U) return 0`) em `0x11193c0` | = 3 tipos de análise |
| `CAnalyzerIF::0x111a160` exige **`param_5 >= 400`** | = duração mínima para aceitar analisar |
| o progresso é notificado a **100 %** ou **a cada 20 s** (`0x111a690`) | = throttle de progresso |

Extensões de saída: **`.EXT`** (o ficheiro de análise estendido do ANLZ) e as entradas
aceites são **`aif;aiff;wav;flac;fla`** — ou seja, o analisador lê AIFF, WAV e FLAC
directamente, sem passar pelo master.db.

### 13.9 Observação não seguida (respeitando o teu limite)

A `master.db` continua fora do alcance por decisão tua. Só registo que a **rota de
*backup*/migração do SQLCipher** está visível em `.rdata` como SQL literal
(`ATTACH DATABASE … KEY '__KEY__'`, `PRAGMA integrity_check;`, `__BACKUP_DB__`) — mas **não
a segui**: não extraí chave nem tentei abrir a base. A análise continua a ser 100 % sobre o
binário.

---

### 11A.6 ⚠️ CORRECÇÃO: as "chromaticities" NÃO são o detector de tom

Na primeira passada concluí, a partir das literais `"invalid chromaticities"` e
`"inconsistent chromaticities"`, que a análise de tom era feita em espaço cromático.
**Estava errado.** Lendo as duas funções (`0x15ee750`, `0x15ee870`, 278 e 310 bytes):

- `0x15e4013` (o chamador) lê **oito valores de 32 bits** de offsets consecutivos e cita a
  literal `"duplicate"` — que é uma mensagem de **chave duplicada num JSON**.
- `0x15ee750`/`0x15ee870` chamam `FUN_1415eeb10` / `FUN_1415ef080` (parse) e
  `func_0x0001415eea20` (acumulador com limites `0x763e`, `100`, `1000`, `5`) — o mesmo
  padrão das outras funções de parse do módulo.

**Conclusão:** o módulo `0x15e*`–`0x15f*` é um **parser JSON/config**, e *chromaticities* é
um campo de **cor**, não de música. A assinatura por proximidade de literais enganou — o
mesmo erro que já tinha apanhado antes noutra análise. **O detector de tom continua por
localizar.**

### 11A.7 O que se encontrou no lugar: a roda de cores por tom

A função de inicialização `0x12c720` (e o seu gémeo `0x12e100`, 1.324 bytes cada) escreve
uma **tabela de cores fixa** a partir de `0x143f6f2c0`, com a assinatura
`func_0x000141626960(endereço, componente1, componente2, componente3)`.

A tabela tem uma estrutura regular:

```
[cor A]  [cor A' = mesmo matiz, luminância superior]  [#99CDA8, alpha=3]   ← repetido
```

ou seja, **cada entrada é um par de tons do mesmo matiz com duas luminâncias**, separado por
um valor fixo `#99CDA8` (alpha 3) que funciona como marcador de "sem cor". O matiz percorre
o círculo completo: **verde (~131°) → ciano (~167°) → azul (~219°) → verde-azulado (~112°)
→ magenta/laranja (~20°)** — exatamente a progressão da **roda Camelot / Mixed In Key**, que
é o que o rekordbox usa para colorir faixas por tonalidade (1A azul, 5A verde, 9A amarelo,
12A laranja).

Isto é confirmado por duas vias independentes: a tabela em si e a string
`"KEY SYNC unavailable. Analyze key and load onto 2 or more decks. Or the key is out of range."`.

**Para o djdeck:** a paleta é **hardcoded**, não derivada. Se quiseres correspondência visual
com o rekordbox, copia a tabela a partir de `0x143f6f2c0` em vez de gerar cores por HSL.

---

### 11A.8 ⭐⭐ O detector de BPM/grade é uma rede neuronal TensorFlow

Encontrado por xref da literal `"vd_param.pb"` — a função `0x144cf70` (3.281 bytes) é o
carregador do modelo. Toda a cadeia está legível:

```
LoadLibraryW("tensorflow.dll")              ← runtime confirmado em disco (89,7 MB)
  → resolve por nome (wrapper FUN_1415b2430):
      TF_NewGraph, TF_NewStatus, TF_NewSessionOptions, TF_SetConfig, TF_NewSession,
      TF_GraphOperationByName, TF_SessionRun, TF_CloseSession, TF_DeleteSession,
      TF_DeleteSessionOptions, TF_GetCode, TF_DeleteGraph, TF_DeleteStatus,
      TF_DeleteTensor, TF_TensorData, TF_AllocateTensor, TF_NewBuffer, TF_StringEncode,
      TF_StringEncodedSize, TF_GraphImportGraphDef, TF_NewImportGraphDefOptions
  → opera:
      "InputBatch"  (operação de entrada)
      "LengthBatch" (operação de entrada)
      "Softmax"     (operação de saída)
```

**O contrato da rede, medido em `0x144cf70`:**

| Papel | Valor |
|---|---|
| canais de entrada | `*param_1` (interleaved `double`, 8 bytes por amostra) |
| frames | `amostrasTotais / canais` |
| passo temporal | `frames × 1/180` → **180 frames por segundo** |
| largura da janela de entrada | **360** (`0x168`) |
| acumulação por passo temporal | **180 frames** (`0xb4` = 1 s) |
| composição de cada frame de 360 | **4 frames consecutivos** empilhados |
| `LengthBatch` | um comprimento válido por passo temporal |
| dtypes | `InputBatch` = FLOAT, `LengthBatch` = INT32 |

**As saídas do grafo** (nomes de operação, todos com o prefixo `!result->`):

```
fill_in, fill_in_pos_start
moriage, moriage_pos_judge, moriage_pos_4_pos_start, moriage_pos_8_pos_start, moriage_pos_16_pos_start
aori
beat_4
structure_name
```

`moriage` (折り返し, "dobrar") e `aori` (あおり) são termos da nomenclatura japonesa de análise
musical: `structure_name` identifica a **estrutura da música** (intro/verso/refrão), `beat_4` a
batida de 4/4, e os `pos_start` as posições de início em **PPQ a 4, 8 e 16 batidas** (i.e. 1
compasso, 2 compassos, 4 compassos). Isto confirma, por uma via independente, tudo o que §3
tinha concluído sobre a grelha: o rekordbox marca **frases a 1/2/4 compassos**.

### 11A.9 O `vd_param.pb` está cifrado com **Blowfish** (não AES)

Revisão da minha conclusão anterior (§2, que dizia AES-256): **estava errada no algoritmo.**

As funções `FUN_141724880` (init), `FUN_141723b30` (aplicar) e `FUN_141724080` / `FUN_141724460`
(rondas) descompiladas mostram:

- a init escreve 18 palavras `0x243f6a88, 0x85a308d3, 0x13198a2e, 0x03707344, 0xa4093822,
  0x299f31d0, 0x082efa98, 0xec4e6c89, 0x452821e6, 0x38d01377, 0xbe5466cf, 0x34e90c6c,
  0xc0ac29b7, 0xc97c50dd, 0x3f84d5b5, 0xb5470917, 0x9216d5d9, 0x8979fb1b` — **as constantes
  canónicas do Blowfish P-array**;
- e carrega 4 S-boxes de 1.024 bytes cada de `.rdata` em `0x14380ad80`
  (`d1310ba6, 98dfb5ac, 2ffd72db, d01adfb7, b8e1afed, 6a267e96, …` — o inicío da S-box 0 do
  Blowfish);
- a função de ronda é um Feistel de 16 rondas com 4 S-boxes, exactamente a forma do Blowfish:
  `F(x) = (S0[(x>>16)&0xFF] + S1[x>>24]) ^ (S2[(x>>8)&0xFF] + S3[x&0xFF])`
- o material da chave é a literal **`9B364142A06F1B3C62703D0BF5BE76CE`** (32 bytes ASCII),
  encontrada em `.rdata` imediatamente ao lado de `TF_NewBuffer`
- o formato do ficheiro é `[8 bytes de cabeçalho][cifra, múltiplo de 8]` e o **último byte é
  o tamanho do padding** (ver `FUN_141723b30`: rejeita `len % 8 != 0` e devolve
  `len - lastByte`)

**Consequência para o djdeck:** o modelo não está protegido por um KDF, está protegido por
obscuridade de implementação — a chave está em claro no binário e o algoritmo é padrão.
Qualquer pessoa com um descodificador Blowfish e este binário obtém o grafo.

**O que ainda não fiz:** não consegui reproduzir a desencriptação bit-exacta. O escalonamento
da chave é próprio (a init mistura os 32 caracteres da chave com as constantes π em 9 rondas
sobre as 18 palavras P, e depois 128 rondas por S-box), e não inferi a ordem exacta nem o modo
(CBC/ECB/CFB) a partir dos testes que fiz. Isto é trabalho de 1-2 horas, não de análise.

---

### 11A.10 ⭐⭐⭐ O `vd_param.pb` DESENCRIPTADO — e a resposta sobre o tom

A secção 11A.9 dizia "não consegui reproduzir a desencriptação bit-exacta". **Já está
descriptado.** As quatro causas da falha estavam todas no detalhe, e todas vieram do código
descompilado que já existia em `scratch/rea-rb/decomp11/decomp_out.txt`:

| Causa | O que era | Evidência |
|---|---|---|
| **endianness das palavras do bloco** | o Blowfish canónico lê o bloco como **dois `uint` big-endian**; o rekordbox lê como **dois `uint` nativos (little-endian)** | `FUN_141723b30` chama `FUN_141724080(state, blk, blk+4)` e a ronda faz `*param_2` — `uint*` em x86 |
| **o cabeçalho de 8 bytes não é saltado** | `FUN_141537de0` aplica a desencriptação **in-place sobre o ficheiro inteiro** (`0x143fca4a0`, comprimento `0x143fca4a8`). Os 8 bytes que eu tomava por cabeçalho são apenas o primeiro bloco cifrado | `FUN_141723b30(auStack_98, lRam_…a0, lRam_…a8)` — ponteiro e comprimento do ficheiro todo |
| **o escalonamento da chave é standard** | a suspeita de que era "próprio" era infundada: 9 rondas sobre P + 128 rondas por S-box = **521**, exactamente o Blowfish standard. E a tabela de onde sai o XOR do P (`0x14380bd80`) é **ela mesma as constantes π** | `FUN_141724880`, e leitura da tabela em `RVA 0x14380bd80` |
| **as S-boxes** | são as 4 canónicas S0..S3 em `RVA 0x380ad80 + k*0x400` (consecutivas no fluxo de dígitos de π); a ronda usa-as com o mapeamento standard, e a adição comuta | `FUN_141724460` / `FUN_141724080`, `L4/L5/L6/L7` = slots 0x14/0x12/0x16/0x18 |

A chave é a literal de **32 bytes ASCII** `9B364142A06F1B3C62703D0BF5BE76CE` (o
`FUN_14041e970` é um codificador de bytes de alta bit — para ASCII puro copia idêntico).
Implementação reproduzida em `scratch/rea-rb/blowfish_vd4.py`, **validada contra o vector de
teste canónico do Blowfish** (`4EF997456198DD78` para chave/bloco de zeros) antes de ser usada.
Resultado: `scratch/rea-rb/vd_graph_ascii32_LE_0.pb`, 6 758 758 bytes, padding PKCS#7 = 2.

**O grafo é um GraphDef protobuf legítimo**: 172 489 strings distintas, 26 tipos de operação —
`MatMul`, `BiasAdd`, `Relu`, `Softmax`, `Sigmoid`, `Tanh`, `Add`, `Mul`, `ConcatV2`, `Reshape`,
`Transpose`, `Split`, `Identity`, `Placeholder`, `Const`, `Shape`, `StridedSlice`, `Squeeze`,
`ExpandDims`, `Maximum`, `Minimum`, `Exp`, `Log`, `Pack`, `Range`, `Fill` — e os nomes de nó
`InputBatch`, `LengthBatch`, `PlaceholderWithDefault`. Uma rede **totalmente ligada** com saída
Softmax, sem nenhuma convolução: coerente com um classificador de batida/frase.

**→ Resposta definitiva sobre o detector de tom: o grafo NÃO tem nenhuma saída de tom.**
Zero das 172 489 strings contém `key`. As saídas são as que o §11A.8 já tinha lido —
`fill_in`, `moriage`, `aori`, `beat_4`, `structure_name`. Isto fecha, por fim, a questão que o
§2 deixou em aberto: **o mecanismo de tom do rekordbox não passa por este modelo.** Tem de ser
DSP clássico em código livre (sem vtable, por isso ausente do RTTI), dentro do namespace
`analyzer`.

### 11A.11 ⚠️ As três funções "AnalyzeKey" não são o detector

O §11A.5 localizou o detector por xref da literal `"AnalyzeKey"` e concluiu que as funções
`0x11379f0` (6 161 B), `0x1139210`, `0x11399b0` eram "corpo grande, é o detector".
**Está errado.** Lendo as três funções descompiladas (`scratch/rea-rb/enriched/enriched.json`):

| Função | O que é realmente | Strings |
|---|---|---|
| `0x11379f0` | `replace into manage_tbl values(...)` — o **INSERT** | `SongID`, `AnalyzeKey`, `StreamingProvider`, `manage_tbl`, `replace into ` |
| `0x1139210` | `select * from manage_tbl where SongID = %lu` — o **SELECT** | idem + `select * from ` |
| `0x11399b0` | `create table manage_tbl (...)` — o **DDL** | idem + `create table `, `integer primary key, `, `text not null, ` |

**"AnalyzeKey" é o nome de uma COLUNA, não de uma função.** A caça caiu no mesmo falso positivo
das `chromaticities` — e agora o relatório tem dois exemplos do mesmo erro, o que é a lição
verdadeira: **uma literal próximo de outra não é evidência de nada; o xref tem de ser lido no
código.**

### 11A.12 A representação do tom no binário

O `.rdata` do rekordbox contém, literais, os dois vocabulários de saída do tom:

- **Camelot** — `09B`, `8B`, `08B`, `11A`, `10A`, `10B`, `12B`, `11B`, `12A` (e os restantes;
  região ≈ `0x3696d00`–`0x3697200` do ficheiro);
- **ScaleName** — `Am`, `Bm`, `F#m`, `C#m`, `Dbm`, `Gbm`, `1m`, `1d`, `2d`, `3d`, `4d`, `5d`,
  `3m`, `4m`, `5m`, mais os literais isolados `maj`, `min`, `Major`, `Minor`.

Consequência para o djdeck: o rekordbox exporta **pelo menos duas grafias** de tom, e qualquer
comparação precisa de um normalizador de entrada que aceite as duas (ver
`audit-keydetector.md`, lacuna L7).

**Nota sobre os nomes de tensor do §2:** `bpmvalue`/`keyvalue` estão num bloco de **nomes de
campos de pesquisa da biblioteca** (`searchTarget`, `mytagvalue`, `ratingvalue`, `Date Added`,
`column`, `forward`), e `keyTypeData`/`keyMap` estão no meio dos **dados ICU/CLDR**
(`art-lojban`, `cel-gaulish`, `i-klingon`, `ucol_strcoll`). **Não são operações TensorFlow.**
`keyMappingName`/`keyMappingXml`/`keyMappings` são configuração de mapeamento
(pós-processamento, não detecção). O §2 deve ser lido como "nomes observados", não como
arquitectura da rede.

---

## 9. Lacunas honestas (actualizado após a Fase III)

1. ~~**`vd_param.pb` está cifrado.**~~ **RESOLVIDO — ver §11A.10.** Descriptado (Blowfish,
   chave ASCII de 32 bytes, palavras em little-endian, ficheiro inteiro, ECB, padding PKCS#7) e
   validado contra o vector canónico. O grafo é uma rede totalmente ligada com saída Softmax e
   **nenhuma saída de tom** — 0 de 172 489 strings contém `key`. Portanto: a arquitectura da rede
   de batida/frase é conhecida e legível em Netron; o **detector de tom continua por localizar**,
   e a conclusão do §2 de que `vd_param.pb` seria o modelo de tom fica sem suporte.
2. ~~Algoritmos concretos ainda não lidos~~ — **RESOLVIDO.** 726 funções dos seis subsistemas
   estão descompiladas em `scratch/rea-rb/decomp/decomp_out.txt` (777 KB de C, 0 falhas) com as
   strings e chamadas resolvidas por `enrich.py`.
3. **Ainda por ler, por escolha:** as constantes numéricas exactas (tamanho de janela FFT,
   limiares do peak detector, parâmetros do crossfade FGPR) estão dentro do C já descompilado —
   falta a leitura interpretativa, que é trabalho de análise, não de extracção.
4. **`SlavePlayerFunctions::getDiffPpqWithMaster` continua por descompilar** — a função que
   responde à pergunta original do utilizador ("quando ajustamos o pitch, a grade do deck
   secundário alinha-se") ainda é uma inferência por nome. Está na lista seguinte.
5. **PPQ: unidade exacta não confirmada.** O tokenizer `ppq!KN` e os logs `in(PPQ)=%5.1f`
   mostram PPQ fracionário; a base (960? 1920?) está no código.
6. **Waveform**: o formato em disco está validado (120/120 ficheiros), mas a semântica dos
   triplos RGB do `PWV4` (o que distingue os 3 bytes por ponto) é inferida, não observada.
7. Nada foi executado; nenhum alvo correu. Zero análise dinâmica.

---

## 10. Índice rápido (para o djdeck)

| Necessidade do djdeck | O que copiar do rekordbox | Onde está no djdeck |
|---|---|---|
| BPM | `AutoBPMDetectorUnit` + fallback DSP | `BpmDetector`, `BeatThisDetector` (ONNX) — já existe |
| Beat grid persistente | modelo PPQ por secções (`BPMScore`/`PositionScore`) | `BeatGrid` / `BeatGridEditor` — já existe |
| Quantize | `CuePoint::isOnBeatGrid` + `relativelyQuantizedPosMs` | verificar em `DeckPlayer` |
| Key | `djmdKey.ScaleName` | `KeyAnalyzer` + `djmdKey` — a sincronizar |
| Key Lock | time-stretch FGPR; **não confundir** com `shiftPlayKeySemitone` | `KeyLockButton` — a validar contra `isProcessingSimpleKeyLock` |
| Sync | `SyncManager` (mestre/slave behaviour) + `SlavePlayerFunctions::getDiffPpqWithMaster` | `DeckSyncController` — a validar contra `getDiffPpqWithMaster` |
| Waveform | `EnvelopeGenerator` (min/max por janela) | `WaveformPeakBuilder` (formato `jatm`) — já existe |

**Recomendação concreta:** o ponto de maior valor para o djdeck é o `getDiffPpqWithMaster` —
medir o desvio em PPQ e não em tempo. É uma linha de raciocínio que o `DeckSyncController`
provavelmente ainda não usa, e explica porque o sync do rekordbox funciona com BPMs diferentes.

---

## 11. Fase II — REA 7.0.0 + Ghidra 12.2 (nativo, provado)

### 11.1 O que foi instalado

| Componente | Local | Verificação |
|---|---|---|
| Ghidra 12.2 PUBLIC | `D:\tools\ghidra_12.2_PUBLIC` (878 MB) | SHA-256 `2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67` — **OK**, bate com a release NSA |
| JDK 25 Temurin | `D:\tools\jdk-25` (291 MB) | `openjdk 25.0.5.1` LTS, 64-bit full JDK |
| REA `rea-agents@7.0.0` | global via npm (era 6.5.0) | 219 comandos CLI, 274 tools MCP |

`rea doctor --client hermes --json` → **`healthy: true`**, provider `ghidra` **`available: true`**,
`providerVersion: "12.2"`, **10/10 checks healthy**:
`configuration`, `platform` (win32), `architecture` (x64), `installation`
(`Ghidra/application.properties`), `version` (12.2), `headless`
(`support/analyzeHeadless.bat`), `native_decompiler`
(`Ghidra/Features/Decompiler/os/win_x86_64/decompile.exe` reports `pe x86_64` — matches host),
`java` (25.0.5.1; 64-bit; JDK), `native_authority` (Job Object + private DACL + reparse-safe
handle controls; NTFS/ReFS only), `temp_directory`.

Registo MCP do Hermes (`config.yaml` → `mcp_servers.rea`, com backup
`config.yaml.rea.backup`):
```yaml
  rea:
    command: C:\Users\alsvi\AppData\Local\hermes\tools\node-26.12.1-win32-x64\node.exe
    args:
      - C:\Users\alsvi\AppData\Local\npm-cache\_npx\4f87c5cf25db1b49\node_modules\rea-agents\scripts\rea.mjs
      - mcp
    enabled: true
    env:
      GHIDRA_INSTALL_DIR: D:\tools\ghidra_12.2_PUBLIC
      JAVA_HOME: D:\tools\jdk-25
      REA_ANALYSIS_PROVIDER: ghidra
```

### 11.2 Requisitos descobertos (diferem da 6.5.0)

- **REA 7.0.0 exige Node ≥ 22.23.4.** A máquina tinha 22.23.2 — usado o Node 26.12.1 do Hermes.
- **REA 7.0.0 exige Ghidra 12.x ≥ 12.2 e JDK 25.** *Ghidra 12.1 / JDK 21 é recusado*: o bridge
  chama `PrototypeModel.getStorageLocations` com a forma de 4 argumentos que só existe em 12.2.
  (O `doctor` da 6.5.0 ainda dizia "Ghidra 12.1.x" — estava desactualizado.)
- No Windows o acesso ao alvo é o `\\.\C:\...` handle canónico; o REA registou
  `filesystem: NTFS`, `volumeSerial: e8868fe7868fb49a`, `fileId: bf47120000000a000000000000000000`.

### 11.3 Prova end-to-end e alvos endereçados

Pipeline provado em `PSvLinkSysMgr.exe` (2.644.048 B):

| Operação | Evidence ID | Resultado |
|---|---|---|
| `binary_overview` | `ev_1a84d3f17c45d053a36166bf12dfc05826f0a7842bc16417a8a1754f238ab017` | **9.737 funções**, 2.583 strings, 9 segmentos, `image_base 0x140000000`, `.text` 1.912.832 B |
| `search_procedures` | `ev_410f4c1a5a62b0bcacf3669a041d6ede3975285f92d2bab91937a20f20778c69` | 0 resultados (binário stripped → nomes autogerados) |
| `search_strings` | `ev_a9d6699d786cf6ac44a9ff9d294b3e2eed479a1d92f9ef5c8d61cd89100b4a60` | **229 strings com endereço exacto** (`0x1401d8858` → `"de-DE"`, UTF-16) |
| `procedure_pseudo_code` | `ev_5f7d48f36f7880c2fc8ade384a5cfa21a467e8332664ac426a3399c1b692d34e` | **pseudocódigo C real** para `0x140001000`: `atexit((_func_5014 *)&LAB_1401d18e0)` |

Confidence `observed`, authority `shipped-artifact`.

**Endereços das classes-chave no `rekordbox.exe`** (type descriptors MSVC, `image_base 0x140000000`) —
estes são os *seeds* de xref para chegar aos construtores e métodos:

| Classe | RTTI VA |
|---|---|
| `rbxfrm::AutoBPMDetectorUnit` | `0x143f386b0` |
| `rbxfrm::AutoBPMManager` | `0x143f38608` |
| `rbxfrm::FormattedBeatGrid` | `0x143f2e010` |
| `rbxfrm::SlavePlayerFunctions` | `0x143f2e440` |
| `rbxfrm::SyncManager` | `0x143f2dfe0` |
| `rbxfrm::KeySyncManager` | `0x143f2f208` |
| `DjController::BeatGridProcessorImpl` | `0x143f1d4f0` |
| `rbxfrm::AutoCueBehavior` | `0x143f3e5e8` |
| `rbxfrm::PeakDetectorUnit` | `0x143f3bae0` |
| `analyzer::WaveCreator` | `0x143f1f860` |

### 11.4 Limitações do Windows P0 (verificadas)

1. **Sem projecto persistido.** `REA_GHIDRA_CHECKPOINT_DIR` é recusado no Windows
   (*"Select a stock native import on Linux/macOS"*); `REA_GHIDRA_PROJECT_PATH` é incompatível
   com ele. A análise é **efémera**: cada invocação re-importa o alvo. Para o `rekordbox.exe`
   (68,7 MB) isso significa `REA_GHIDRA_STARTUP_TIMEOUT_MS` alto (default 330 s não chega;
   usado 3.600.000).
2. `annotate-native-function` existe mas em modo efémero o edit é descartado à saída.
3. PE load-image attestation devolve estado `unsupported` no Windows (a verificação
   independente cobre DOS MZ / COM / raw / DOL).
4. Sem símbolos → a descoberta de funções é por endereço/string/xref, não por nome.
5. Ghidra GUI, annotations e operações Hopper-only continuam indisponíveis.

### 11.5 Comandos do provider (27 read-only)

`binary_overview`, `search_strings`, `search_procedures`, `procedure_pseudo_code`,
`inspect_native_instruction`, `inspect_native_data_type`, `inspect_native_load_image`,
`list_segments`, `list_strings`, `list_names`, `read_bytes`, `search_bytes`, `xrefs`,
`get_call_graph`, `trace_call_path`, `address_to_file_offset`, `function`, `instructions`,
`trace_native_values`, `resolve_native_call_targets`, `trace_native_ui_action`,
`audit_release_exposure`, `health`, `set_address_name`(n/Ef), `annotate_native_function`(n/Ef),
`close_binary`.

⚠️ `audit_release_exposure` é particularmente útil aqui: o binário referencia
`…\Builds\VisualStudio2017\x64\Release\rekordbox.pdb` — o REA procura ficheiros irmãos
`.pdb`/`.debug`/`.map`. **Vale a pena correr**: um PDB daria os nomes de símbolo reais e
eliminaria a limitação 4.