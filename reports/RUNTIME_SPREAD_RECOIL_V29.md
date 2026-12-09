# RUNTIME_SPREAD_RECOIL_V29 — validação ao vivo (somente leitura)

**Status: BLOQUEADO no item que exige tiro.** A base, a cadeia do manager e o estado do jogo
foram confirmados ao vivo, mas **não houve partida** durante a janela e o processo foi morto
pelo lowmemorykiller do Android às 15:23:45 — depois disso não existe processo do jogo.
Nenhum valor de spread/recoil foi observado em tiro: **não há número inventado neste relatório**.

```
PID       353515  (NSpid 13589)  com.criticalforceentertainment.criticalops
libil2cpp 7f0a45bba000 (base corrigida, ver §2)  Unity 6000.3.29f1  sha256 ac4084e4...
acesso    /proc/353515/mem O_RDONLY (root). Zero escrita em memória, zero patch.
janela    15:11 → 15:23 (morte).  Tentativas seguintes: sem processo (15:33 / 15:41).
```

---

## 1. Base da libil2cpp — confirmada por prologue **e** por slot de estático

Prologue lida em runtime e comparada byte a byte com o arquivo instalado (24 bytes, 4 RVAs):

| RVA | função | match | bytes |
|---|---|---|---|
| `0x2BD059A` | `Transform.get_position` | **idêntico** | `19488b4500488b70404889dfe834f581fe4885c00f841702` |
| `0x2B81880` | `Camera.WorldToScreenPoint` | **idêntico** | `6e3674fe554156534889d389f54989fe488b05e18b870048` |
| `0x1B44E30` | `get_actors` | **idêntico** | `e00000004885ff0f84dc02000031f6e8567708014885db0f` |
| `0x1B56016` | `get_current` | **idêntico** | `4801c8480538010000488b78084c89eee8aa9a89ff488d54` |

## 2. ARMADILHA REAL: prologue NÃO identifica a base (corrige V28)

O V28 concluiu a base certa, mas a **regra** que ele descreve ("mapa com offset 0") é
ambígua e o helper `v28mem.libbase()` (pega o menor mapa com `offset 0`) devolve a base
**errada**. Medido nesta rodada, `map_start - p_offset` produz **5 candidatos**:

| candidato | mapa | slot `[base+0x319F888]` | veredito |
|---|---|---|---|
| `0x7f09a6e00000` | `r--p off=0`, 0x33E5000 = arquivo inteiro | `0x200162ef` (fill) | **ERRADO** |
| **`0x7f0a45bba000`** | `r--p off=0` (0x12C4000) | **`0x7f0a12a8dc40`** | **CORRETO** |
| `0x7f0a45bbe000` | `r-xp off=0x12c4000` (−0x4000 bias) | `0x20010919` | errado |
| `0x7f0a45bc2000` | `r--p off=0x2f09000` | `0x20013d97` | errado |
| `0x7f0a45bc6000` | `rw-p off=0x30a5000` | `0x200162ef` | errado |

O ponto que morde: `0x7f09a6e00000` é uma **cópia r--p do arquivo inteiro** (verificação
ART/odex). Todo o código lido ali é **byte-idêntico ao arquivo** — as 4 prologues acima
"casam" nessa base também. Só o slot de estático/icall discrimina. Regra correta:

```
base = map_start - p_offset   AND   plausible(u64(base + 0x319F888))
```

## 3. Manager e ator local (reconfirmados ao vivo)

```
[0x7f0a45bba000+0x319F888] = 0x7f0a12a8dc40
  +0xB8 -> 0x7f09aba34410        (static_fields)
  +0x008 -> 0x7f09a632cea0       [OD58C7AFCA]
  +0x030 -> 0x7f09a6d78800       OFEF957E32   <= MANAGER
```
- `mgr+0x70` roster `O55F2D63A7`; `mgr+0x58` map id→PlayerData (`OFA2099E6B\`2`, count 14);
  `mgr+0x48` = `O003DC937E[]` cap 20 **sem nenhum elemento plausível** nesta janela;
  `mgr+0x80` = `-1.0`; `mgr+0xB0` = int `238704331` (não decodificado).
- id local `260963698` via `mgr+0x88 → +0x10 → +0x58 → +0x10 → i32(+0x10)`.
- PlayerData local `0x7f094bfe11c0` (`OC7478F9D0`), `pd+0x30 = 260963698`,
  `pd+0xA8` state, **`pd+0xA0` = `List\`1` com `_size = 0`** (loadout/inventário vazio).

## 4. Estado do jogo: NÃO estava em partida

Observação de 20 s a 0,5 Hz (15:14) e amostras anteriores:

```
t= 0.0s roster= 8 local_in_roster=False teams=[0] hp=[0] hitbox_centers_nonzero=0
t= 4.0s roster= 8 local_in_roster=False teams=[0] hp=[0] hitbox_centers_nonzero=0
t= 6.0s roster= 0  ... (roster esvaziou e o processo morreu em seguida)
```

Evidência convergente (mesma janela):
1. id local `260963698` **nunca** aparece no roster (14→8→0 atores).
2. `state+0xC8` (team) = **0** e `state+0x68` (hp) = **0** em **todos** os atores e nas 14
   instâncias de PlayerData do `mgr+0x58` (`state+0xE8` dead = 0 em todas).
3. `entry+0x28 → geometry+0x20` (centro Vec3 da hitbox) = **(0,0,0)** em **11/11** hitboxes
   de **todos** os atores. Em partida esse campo é o centro em mundo (usado pelo raycast
   `0x1A5D102`); zero em todos == nada spawnado.
4. `pd+0xA0` (List de loadout) `_size = 0` no PlayerData local.
5. Nicks legíveis e vivos (leitura correta: `state+0x30` → Reactive → `+0x18` → `String`),
   roster mudando 3→14→8→0: memória **viva**, não página velha.

Exemplos de roster lidos (15:14, para o agente estático usar de âncora):

| ator | id | nick |
|---|---|---|
| `0x7f094e4188c0` | 259998672 | Eres155 |
| `0x7f09a6d98000` | 240543810 | Tizi912 |
| `0x7f094e5a6a80` | 209895728 | Fuma 1 |
| `0x7f094e5a6380` | 256789912 | GuiIhermy |
| `0x7f094cfa2c40` | 260991021 | SEVERO ROCHA |

## 5. Morte do processo (por que não houve tiro)

```
12-06 15:23:45.157  22  22 I lowmemorykiller:
  Kill 'com.criticalforceentertainment.criticalops' (13589), uid 10147,
  oom_score_adj 0 to free 235672kB rss, 706468kb swap
12-06 15:23:53.6   BinderProxy/binderDied de uid10147/pid13589 (rede, window)
12-06 15:23:54.256 ActivityManager: Process ... (pid 13589) has died: fg TOP
```
Foi **OOM-kill** do container (235 MB rss + 706 MB swap), não crash de código: não há
`Fatal signal`/`SIGSEGV` nem tombstone, e a morte veio ~10 s depois de contenção de
monitor no system_server (`for 10.6s`). O LMK já vinha matando gms/tts/webview na mesma
janela. Scripts com `pgrep -f criticalops` **casam com o próprio shell** — usar match exato
de `/proc/*/cmdline` (já corrigido no `v29mem.pid()`).

---

## 6. Achado estático que muda o plano do canal: `aimSpread`/`rawRecoil` são **logs**, não campos

O `CHANNEL_V29.md` afirma que "metadata tem nomes legíveis de campo: BloomSpread, aimSpread,
rawRecoil, lengthSpread, InvalidRecoils". **Não são nomes de campo.** Varredura de todas as
24.9k linhas da tabela de fields + 1.1M de métodos: **nenhum** campo/método de gameplay tem
nome legível (são hashes `O…`; só Unity/CFRenderLib/Singular/UI mantêm nome).

Os cinco nomes existem, mas como **string literal** (blob de literais, antes da tabela de
nomes que começa em `0xd8ba0`):

| literal | offset no global-metadata.dat | uso |
|---|---|---|
| `aimSpread = {0}` | 749710 | format string de log |
| `rawRecoil = {0}` | 816179 | format string de log |
| `rawSpread = {0}` | 816194 | format string de log |
| `InvalidAngles = {0}, InvalidRecoils = {1})` | 374488 | mensagem de erro/log |
| `BloomSpread` | 738692 (literal) e 2740747 (nome) | literal + **campo real de `CFRenderLib.Unity.PostProcess.BloomParameters`** (pós-processamento de imagem) |

Ou seja: `BloomSpread`/`BloomThreshold`/`BloomScatter`/`BloomFloor` são **bloom de render**
(`BloomParameters`, `ResolvedPostProcess`), `lengthSpread` é
`UnityEngine.Rendering.LensFlareDataElementSRP`, `spread` é `AudioSource`. Nada disso é
spread de arma. **O alvo estático não deve ser escolhido por nome de campo.**

O lado bom: o jogo tem caminho de log que imprime **exatamente** os valores
(`aimSpread`, `rawSpread`, `rawRecoil`). Como fechar:

1. Achar o objeto `String` de `"aimSpread = {0}"` em runtime (scan do heap por UTF-16).
2. Varrer o segmento `rw-p` da libil2cpp por um qword == endereço desse objeto → é o slot de
   metadata-usage do literal.
3. Desmontar quem referencia esse slot: é o método que monta o log de spread → pai do
   `string.Format` é o fire path (vizinho do áudio `0x1721FBB` e do raycast `0x1A5D102`).
4. Se o log estiver compilado no build de release, o **valor** de `aimSpread`/`rawSpread`/
   `rawRecoil` sai direto no logcat no momento do tiro, sem precisar de diff de memória.

## 7. Estrutura observada (para o estático alinhar tipos)

Ator `O9E96F55F8` (dump completo `0x0..0x1C0`, ator `0x7f094e4188c0`), campos de ponteiro:

```
+0x060 manager OFEF957E32     +0x090 Rigidbody        +0x110 O90A9307B0[] hitboxes (cap 11)
+0x068 OD58C7AFCA             +0x098 O7F01BA315      +0x120 OBB3232D36
+0x070 OC07F31B6E             +0x0D0/0D8/0E0 Transform (raiz em 0xE0)
+0x078 OF17A8DCAC             +0x0E8 OF71CA6CE0      +0x128 CapsuleCollider
+0x0B8 int (chave roster)     +0x138 PlayerData      +0x130 O3535543F6
+0x178 int id do próprio ator (== pd+0x30)            +0x168 O5C5410241
+0x180 f32 -11.2176   +0x188 f32 1.52397   +0x198 f32 14.0
```
`actor+0x178` é uma fonte **direta** do player id (int), sem passar por PlayerData — bom
para hook. Hitbox: `entry+0x20` bodyPart, `entry+0x28` geometry, `entry+0x30` owner.

`actor+0x98 → O7F01BA315` (18 campos, **15 float**) — candidato a config de mira/dano,
**não** confirmado como spread/recoil, valores idênticos nos atores amostrados:

```
+0x18 15   +0x1c 20   +0x20 3   +0x24 0.25
+0x28 Vec3 (4.59375, 4.83789)      +0x4c Vec3      +0x70 Vec3
+0x94 0.1  +0x98 0.1  +0x9c 0.9  +0xa0 0.1  +0xa4 0.9
+0xa8 0.1  +0xac 0.65 +0xb0 0.35 +0xb4 0.4  +0xb8 0.5  +0xbc 0.1
```
Nenhum desses mudou (sem partida, sem tiro). Fica como **hipótese a descartar/confirmar**.

## 8. O que falta e como fechar em 1 rodada

Pré-requisito: **entrar em partida** (o roster tem de conter o id local e `geometry+0x20`
deixar de ser zero — é o gate objetivo, não palpite).

```bash
sudo -n python3 /home/gullin/.hermes/cache/scratch/cops-6000.3.29f1/p9_watch.py 20
#   roster>0 + local_in=True  -> em partida
sudo -n python3 /home/gullin/.hermes/cache/scratch/cops-6000.3.29f1/v29_shot_sampler.py 30 20
#   atira durante os 30 s; imprime por (objeto, offset): before/peak/after/decayed
```
`v29_shot_sampler.py` (testado no caminho "sem processo") resolve base+manager, acha o ator
local, junta os objetos a 1 salto de `manager`/`ator`/`state`, lê os offsets de float pelo
`Il2CppFieldInfo` e detecta **spike com retorno** (assinatura de bloom/recoil acumulado).
Critério de aceitação: `decayed=YES` num offset que estava em 0 antes do tiro e volta a 0.

Pendente também: pitch/yaw (item 4 do pedido). Sem partida não existe câmera válida; o
caminho é `Camera.main`/`WorldToScreenPoint` já mapeados (`0x2B822F1`/`0x2B81880`), lendo o
`Transform` da câmera antes/depois do tiro.

## 9. Arquivos

- `v29mem.py`, `v29state.py`, `v29fields.py` — leitura pura (base, manager, roster, FieldInfo).
- `p2_chain.py`, `p3_pickbase.py` — prova da base (5 candidatos / slot de estático).
- `p5_state.py`, `p8_watch.py`, `p9_watch.py` — estado e gate de partida.
- `p4_metafields.py` — varredura de nomes de campo no metadata.
- `v29_shot_sampler.py` — coletor de assinatura de tiro (pronto, não executado por falta de partida).
