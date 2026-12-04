# SYNC contínuo + alinhamento de fase — Design

> **Data:** 2026-12-04
> **Estado:** aprovado pelo utilizador (2026-12-04)
> **Plano de implementação:** `.hermes/plans/2026-12-04_181600-sync-continuo-fase.md`
> **Spec de origem:** `docs/superpowers/specs/2026-12-02-key-lock-sync-design.md` — a etapa
> "Alinhamento contínuo de fase" ficou **fora de âmbito** nessa entrega, com a matemática
> testada e sem chamador em produção. Esta spec fecha essa dívida.

---

## 1. Objectivo

Fazer o **SYNC funcionar como o nome diz**: o escravo segue o mestre **continuamente**, e
entra **na fase** das batidas — sem o salto de áudio que um `setPosition` provocaria.

## 2. O que o código de hoje tem (verificado em 2026-12-04)

| | Estado |
|---|---|
| Botão **SYNC** do cabeçalho (`Source/MainComponent.cpp`, `wireSync`) | chama `setPitchPercent ((alvo/base − 1) × 100)`: **truncatura a ±16% em silêncio** e **não põe o escravo em key lock** — a faixa do escravo desafina. É o *one-shot* que o A5 dizia ter substituído. |
| Botão **MASTER** (`applyMasterState`) | razão pela matemática do `DeckSyncController::matchBpm`, aplicada por `applySpeedRatio (ratio, true)` em key lock — **aplicada uma vez**, no clique. |
| Contínuo | inexistente: se o mestre carregar outra faixa (outro BPM), o escravo fica com a razão velha. |
| Fase | `DeckSyncController::alignPhaseSeconds` tem 6 casos de teste e **zero chamadores em produção**. |

## 3. Âmbito

**Dentro:**

- Um caminho só: o botão SYNC passa a marcar o escravo na máquina de estado do MASTER
  (`DeckMasterState`), em vez do `setPitchPercent` antigo.
- Aplicação **contínua** da razão no `timerCallback()` (já corre a 30 Hz em `MainComponent`).
- Alinhamento de fase por **deriva** (nudge), não por salto.

**Fora (decidido):**

- **Marcador de downbeat persistido.** A fase é alinhada pelas **posições**, o que só é
  exacto se ambas as grades começarem em 0: a entrega alinha "batida contra batida", não
  "compasso contra compasso". Fica registado como limitação conhecida.
- **Correcção de fase quando algum dos decks está parado** — a deriva precisa de áudio a
  andar dos dois lados (ver §5).
- **UI nova.** Nenhum nó novo do Figma: o SYNC existente passa a fazer o que o nome diz.

## 4. Decisões ASSINALADAS

| # | Decisão | Alternativa rejeitada | Motivo |
|---|---|---|---|
| D1 | O botão SYNC passa a usar a máquina de estado do MASTER | manter dois caminhos | um mecanismo, não dois: o caminho do SYNC era o *one-shot* de ±16% sem key lock, que o A5 já tinha substituído noutro lado |
| D2 | Fase por **deriva** (nudge) | salto (`setPosition (pos + offset)`) | o salto é a mesma classe de defeito de que o utilizador se queixou no key lock ("a faixa dá um tranco"); a deriva é o que fazem Serato/Rekordbox/Virtual DJ |
| D3 | A razão total = `matchRatio + correcçãoDeFase` (aditiva na razão) | multiplicativa | a correcção *é* uma velocidade relativa adimensional; adicioná-la à razão é exacto e simples de testar |
| D4 | Banda morta de 10 ms e saturação em ±2% | sem limites | não se mexe o que já está alinhado; acima de ±2% (1/3 de semitom) a deriva passa a ouvir-se mais que o desalinhamento |
| D5 | A deriva só actua com **os dois decks a tocar** | corrigir sempre | com o escravo parado a posição não anda e a correcção não pode fechar; corrigir o BPM continua a fazer sentido |

Os números de D4/D5 (banda morta, saturação, tempo de aproximação) são **constantes nomeadas
num único sítio**, propostas como ponto de partida — a ajustar depois de as ouvir, não
inventadas como medidas.

## 5. A matemática (etapa isolada, sem JUCE)

```cpp
// Correcção de fase por DERIVA. offsetSeconds = (posição do escravo − posição
// do mestre), já reduzida a ±meia batida (ver alignPhaseSeconds).
// Devolve a velocidade relativa que o escravo tem de somar à razão para entrar
// na fase em `catchUpBeats` batidas do mestre; 0.0 dentro da banda morta e
// saturada em ±maxRatio.
double phaseCorrectionRatio (double offsetSeconds, double masterBpm,
                             double catchUpBeats, double maxRatio);
```

Sinal: `offsetSeconds > 0` = o escravo está **adiantado** → tem de abrandar → a correcção é
**negativa**.

Forecast da aproximação: fechar `d` segundos de desalinhamento a uma velocidade relativa
`c` leva `d / c` segundos. Com a saturação em 2%, meia batida de desalinhamento a 120 BPM
(0,25 s) fecha em **≈12,5 s** — a fórmula, não uma medição.

## 6. Onde a correcção é aplicada

Em `MainComponent`, por deck escravo, quando `masterState.hasMaster()`:

```
ratio = DeckSyncController::matchBpm (escravo.getBpm(), mestre.getEffectiveBpm()).ratio

se (os dois a tocar):
    offset = DeckSyncController::alignPhaseSeconds (escravo.getBpm(),
                                                    mestre.getEffectiveBpm(),
                                                    escravo.getAudiblePositionInSeconds(),
                                                    mestre.getAudiblePositionInSeconds())
    ratio += DeckSyncController::phaseCorrectionRatio (offset, mestre.getEffectiveBpm(), ...)

deck->applySpeedRatio (ratio, true);   // em key lock: o pitch do escravo fica intacto
```

Corre no `timerCallback()` (30 Hz): se o mestre carregar outra faixa, o escravo segue no
quadro seguinte. O `matchBpm` continua a reportar `clamped` para o log — a truncatura aos
limites do motor nunca é silenciosa.

## 7. Gates

Os do `djdeck-audit-hotfix-workflow`: suite completa em Debug e Release, com
`DJDECK_TEST_FORCE_SYNTHETIC=1`, suite duas vezes, zero avisos nos dois builds, configure com
testes OFF a sair com 0, `git diff --check` limpo. Mais os de feature: cada etapa é um
commit reversível isoladamente, com o teste RED antes do GREEN, e a matemática nova
(etapa B1) isolada da *plumbing* (B2/B3).