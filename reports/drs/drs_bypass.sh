#!/usr/bin/env bash
# Aplica o bypass runtime do Drag Racing: Streets (mobi.square.sr.android) no Waydroid.
#
# O jogo e Java/libGDX (nao Unity). A restricao "User is restricted" chega como
# pacote de erro do servidor e e exibida por n72.M0; o bypass instala hooks via
# frida-inject no processo do jogo:
#   bL2.i1(byte[])          -> true   (checagem local de assinatura)
#   xy1.a(d31$a)            -> true   (deny-all passa a liberar)
#   W22.c                   -> limpo  (sem recursos restritos)
#   bL0$c.D/J               -> no-op  (dialogos L_USER_RESTRICTION/L_USER_PENALTY)
#   n72.M0 / oX2.a          -> suprime o erro USER_RESTRICTION do servidor (sem popup/logout)
#
# Uso:  ./drs_bypass.sh            (inicia o jogo se preciso e injeta)
#       ./drs_bypass.sh --no-start (injeta no processo que ja estiver rodando)
set -u

PKG=mobi.square.sr.android
ACT="$PKG/.AndroidLauncher"
DIR="$(cd "$(dirname "$0")" && pwd)"
DATA=/home/gullin/.local/share/waydroid/data
TMP="$DATA/local/tmp"
LXC=(sudo lxc-attach -P /var/lib/waydroid/lxc -n waydroid -- /system/bin/sh -c)
ENVX='export PATH=/system/bin:/vendor/bin:/system/xbin; export ANDROID_ROOT=/system; export ANDROID_DATA=/data; export ANDROID_ART_ROOT=/apex/com.android.art; export TMPDIR=/data/local/tmp'

run() { "${LXC[@]}" "$ENVX; $1"; }

echo "[1/4] Enviando frida-inject e script para o container..."
sudo mkdir -p "$TMP"
sudo cp "$DIR/frida-inject16" "$TMP/frida-inject16"
sudo chmod 755 "$TMP/frida-inject16"
sudo cp "$DIR/bypass_v4.js" "$TMP/bypass_v4.js"

if [ "${1:-}" != "--no-start" ]; then
  echo "[2/4] Iniciando $PKG..."
  run "am start -n $ACT" >/dev/null 2>&1
else
  echo "[2/4] Usando o processo ja em execucao."
fi

echo "[3/4] Aguardando o PID do jogo..."
PID=""
for _ in $(seq 1 60); do
  PID=$(run "ps -A | grep \"$PKG\$\" | awk '{print \$2}'" 2>/dev/null | tr -d '\r' | head -1)
  [ -n "$PID" ] && break
  sleep 1
done
if [ -z "$PID" ]; then
  echo "ERRO: processo $PKG nao apareceu." >&2
  exit 1
fi
echo "      PID=$PID"

echo "[4/4] Injetando bypass (eternalizado)..."
run "/data/local/tmp/frida-inject16 -e -p $PID -s /data/local/tmp/bypass_v4.js"

echo "Pronto. O popup 'User is restricted' nao deve mais aparecer e o cliente nao desconecta."
