# Drag Racing: Streets — Passo a passo de modding (runtime)

Package: `mobi.square.sr.android`
APK real: `/home/gullin/.local/share/waydroid/data/app/~~X5gqSnL5G6c-VT6XN2uPPg==/mobi.square.sr.android-WU-hNJd5A8Iw_o8ZzdugDw==/base.apk`
Arquitetura: x86_64 (Waydroid / LXC)
Engine: **libGDX + Java (DEX/ART)** — NÃO é Unity/IL2CPP. Libs nativas só `libgdx*.so`; a lógica está em `classes*.dex`.
Cache de análise: `reports/drs/` (jadxout, alldex.bin, scripts). **Não use `/tmp`** — é limpo entre sessões.

## 1. Reconhecimento do alvo

1. Processo: `ps -A | grep mobi.square.sr.android` (no container) ou `ps -eo pid,cmd | grep mobi.square.sr.android` (host).
2. Host e container usam **PID namespaces diferentes**: o host vê um PID (ex.: 8485), o container vê outro (ex.: 1962). O kernel é compartilhado, então `/proc/<pid_host>/mem` e `lxc-attach` funcionam nos dois.
3. APK mapeado em regiões `r--p`; libs nativas apenas `libgdx*.so` (em `split_config.x86_64.apk`).
4. APK contém 4 DEX: `classes.dex`, `classes2.dex`, `classes3.dex`, `classes4.dex`.
5. Ferramentas: `unzip`, `jadx` 1.5.1, `androguard` 4.1.4 — agora instalados em `reports/drs/jadx` e `reports/drs/.venv`.

## 2. Ambiente (reconstrução — importante)

- Waydroid roda em LXC. O CLI `waydroid` do Manjaro falha no python venv (sem `dbus`); use **`/usr/bin/python3 /usr/bin/waydroid ...`** (tem `python-dbus` do sistema).
- Melhor: `sudo lxc-attach -P /var/lib/waydroid/lxc -n waydroid -- /system/bin/sh -c '<cmd>'`.
  - `PATH` não vem setado: exporte `PATH=/system/bin:/vendor/bin:/system/xbin`.
  - Env Android: `ANDROID_ROOT=/system ANDROID_DATA=/data ANDROID_ART_ROOT=/apex/com.android.art TMPDIR=/data/local/tmp`.
- **frida-server NÃO funciona** nesta build (`frida_android_helper_service_start_vm: assertion failed`). Use `frida-inject`:
  - Frida 17 removeu o bridge Java embutido → use **16.7.19** (`frida-inject-16`, ~32 MB).
  - `frida-inject16 -e -p <pid> -s script.js` eternaliza (hooks persistem após o injetor sair).

## 3. Nomes DEX reais (jadx renomeia — confira sempre)

| jadx (arquivo) | DEX (frida) | Papel |
|---|---|---|
| `C4456bL0` / `C4459c` | `bL0` / `bL0$c` | Tela de garagem/lobby; `bL0$c.D()` = diálogo `L_USER_RESTRICTION` |
| `C4477bL2` | `bL2` | Proteção; `i1(byte[])` = checagem local de assinatura (`q.b(sig)`) |
| `C10629xy1` | `xy1` | Deny-all: `a(enum)` → `false` |
| `C8543qI0` | `qI0` | GameException (campo `b` = message) |
| `AbstractC7685n72` | `n72` | Tela base; `G0(PD1)` trata pacote de erro, `M0(exc,..)` mostra |
| `C8063oX2` | `oX2` | `a(exc,...)` monta o diálogo de erro (via `Hp0.R5`) |
| `C2153Hp0` | `Hp0` | `S5(exc)` → `K62.F0(exc.e())` localiza a mensagem |
| `C2670Mj2` | `Mj2` | Params de corrida; `l()` devolve o `byte[]` usado no `i1` |
| `TI0` | `TI0` | `onDisconnected()`: `T==true` reconecta; senão mostra `DISCONNECTED` |

Interface do controle de acesso: DEX `mobi.square.sr.android.d31`, método único `boolean a(d31$a)`;
enum `d31$a` tem 36 permissões (WORKSHOP, MARKET, ... ONLINE, RACE, EVENTS).
Implementações: `xy1.a()` → sempre false (deny-all); `W22.a()` → `!c.contains(aVar)`.

## 4. Fluxo da restrição (confirmado em runtime)

### a) UI (garagem)
`bL0$c.D()` → `D61.Q5("L_USER_RESTRICTION_TITLE","L_USER_RESTRICTION_MESSAGE")` → "The game functionality is limited".
Chamado pela cadeia `YJ0.q5()` (listener `RESTRICTION_NOTIFY`) → `FJ0.b.D()` → `bL0$c.D()`.

### b) Servidor (o "User is restricted")
Stack capturada:
```
K62.F0("USER_RESTRICTION") -> "User is restricted"
  Hp0.S5 -> V5 -> R5
  oX2.a(:64)
  n72.M0(:29) -> n72.G0(PD1) -> n72.i(PD1) -> c72.i
```
O servidor envia um pacote `GameException` com `errorMessage="USER_RESTRICTION"`; `n72.G0` parseia,
`M0` manda mostrar e `oX2.a` monta o diálogo. Texto de `errors_en.properties`:
`USER_RESTRICTION=User is restricted`.

### c) Desconexão
`TI0.onDisconnected()`: se `this.T` → reconecta (`K62.e1().t2(new C1612Cl1(D0()))`); senão →
`C2153Hp0.O5("DISCONNECTED", true)` → mostra "Disconnected".
Conexão de jogo = TCP porta **8992**. Após o pacote de restrição o servidor **fecha o socket**
(confirmado: não há mais `:2320` em `/proc/<pid>/net/tcp`).

### d) Checagem local de assinatura
~20 classes fazem `if (!X.i1(Mj2.l())) throw new qI0("USER_SIG_FAIL")`.
`bL2.i1(byte[])` → `q.b(bArr)`. Texto: `USER_SIG_FAIL=User signature is not true`.

## 5. Estado do servidor

- Login completo: `tcp_connect_called:8992` → `connect_pack_ok` → `check_version_ok` →
  `check_ban_ok status=OK` → `db_sync_done` → `get_user_ok` → `login_screen_transition qK0`.
- `Есть штраф=false` e `check_ban_ok=OK` — a conta **não está banida**.
- O jogo é **online** (TCP 8992 remoto, GPGS, Play Integrity `StandardIntegrity`). O "offline/100% bots"
  não se confirma: o backend manda a restrição.
- A restrição é anti-tamper do servidor (build re-assinada / Play Integrity). **Não é removível só no cliente.**

## 6. Bypass runtime que funciona (v4)

Script: `reports/drs/bypass_v4.js` (eternalizado) + launcher `reports/drs/drs_bypass.sh`.

Hooks (nomes DEX reais):
1. `bL2.i1(byte[])` → **true** — neutraliza a checagem local de assinatura (~20 `USER_SIG_FAIL`).
2. `xy1.a(d31$a)` → **true** — o deny-all passa a liberar tudo.
3. `W22.c` (HashSet estático, 7 entradas) → **limpo** — W22 libera tudo.
4. `bL0$c.D()` / `bL0$c.J()` → **no-op** — suprime `L_USER_RESTRICTION` / `L_USER_PENALTY`.
5. `n72.M0(qI0, boolean)` / `oX2.a(qI0,...)` → **suprime o `USER_RESTRICTION` do servidor** (sem diálogo,
   sem handler crítico). É isto que remove o popup "User is restricted".
6. `TI0.onDisconnected()` → força `T=true` antes do original → **reconecta** em vez de mostrar "Disconnected".

Verificado em runtime: `D61` diálogos = 0, `bL0$c.D` suprimido 4x, `n72.M0` suprimido 2x,
reconexão `attempt=2` volta para `qK0`, processo estável.

### Uso
```bash
cd reports/drs && ./drs_bypass.sh           # inicia o jogo e injeta (eterno)
cd reports/drs && ./drs_bypass.sh --no-start
```

### Pitfall que derrubou o jogo
Hooks em `OK2.G1()`/`b4()` devolvendo `null` causaram `NPE` em `GM.<init>` (SIGKILL). Por isso o bypass
**não mexe em `G1`/`b4`** — usa `xy1.a` + `W22.c` (sem risco de null).

## 7. Limite honesto

O que foi removido é a **manifestação no cliente** (popup + tela de "Disconnected" + logout).
O servidor continua mandando `USER_RESTRICTION` a cada conexão e fechando o socket. O auto-reconecta
mantém a sessão, mas se o backend bloquear corridas de fato, nenhum hook cliente resolve — só um
cliente legítimo (assinatura oficial + Play Integrity de dispositivo certificado) seria aceito.

## 8. Comandos de reprodução

```bash
# processo no container
sudo lxc-attach -P /var/lib/waydroid/lxc -n waydroid -- /system/bin/sh -c \
  'export PATH=/system/bin:/vendor/bin:/system/xbin; ps -A | grep "mobi.square.sr.android$"'

# anexar script de observacao (frida-inject 16)
sudo lxc-attach -P /var/lib/waydroid/lxc -n waydroid -- /system/bin/sh -c \
  'export PATH=/system/bin:/vendor/bin:/system/xbin; export ANDROID_ROOT=/system ANDROID_DATA=/data ANDROID_ART_ROOT=/apex/com.android.art TMPDIR=/data/local/tmp; \
   timeout 25 /data/local/tmp/frida-inject16 -p <pid> -s /data/local/tmp/state.js'

# logcat do app
sudo lxc-attach -P /var/lib/waydroid/lxc -n waydroid -- /system/bin/sh -c \
  'export PATH=/system/bin:/vendor/bin; logcat -d --pid <pid> -v brief | tail -40'
```

Ferramentas: `jadx` em `reports/drs/jadx`, venv `reports/drs/.venv` (androguard + frida-tools),
`frida-inject16` e `bypass_v4.js` em `/data/local/tmp` do container. Os 24 erros de decompilação do
jadx (`JADX_EXIT=1`) não impedem a análise: 16.982 fontes foram gerados e usados.
