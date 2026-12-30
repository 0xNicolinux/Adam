#!/bin/sh
# Põe o jogo no menu de aplicativos deste usuário. Com --remover, tira.
# O atalho aponta para esta pasta: se ela mudar de lugar, rode de novo.
set -eu
pasta=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
nome=$(cat "$pasta/jogo/.adam/name")
menu="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
atalho="$menu/adam-$(printf %s "$nome" | tr ' /' '--').desktop"

if [ "${1:-}" = "--remover" ]; then
  rm -f -- "$atalho"
  echo "$nome saiu do menu."
  exit 0
fi

# Dentro das aspas de Exec, a barra e o cifrão levam barras, e o % dobra.
programa=$(printf %s "$pasta/$nome" | sed 's/[\\"`$]/\\\\&/g; s/%/%%/g')
mkdir -p -- "$menu"
{
  echo "[Desktop Entry]"
  echo "Type=Application"
  printf 'Name=%s\n' "$nome"
  printf 'Exec="%s"\n' "$programa"
  if [ -f "$pasta/jogo/icon.png" ]; then printf 'Icon=%s\n' "$pasta/jogo/icon.png"; fi
  echo "Categories=Game;"
} > "$atalho"
echo "$nome está no menu de aplicativos."
