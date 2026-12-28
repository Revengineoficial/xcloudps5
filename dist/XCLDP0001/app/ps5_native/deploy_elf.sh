#!/usr/bin/env sh
# Envia xcloudps5_server.elf (single-ELF) para o elfldr do PS5 (porta 9021).
set -eu

PS5_IP="${1:-}"
if [ -z "$PS5_IP" ]; then
  echo "Uso: ./deploy_elf.sh <IP_DO_PS5>"
  exit 1
fi

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ELF_FILE="$SCRIPT_DIR/xcloudps5_server.elf"

if [ ! -f "$ELF_FILE" ]; then
  echo "[ERRO] $ELF_FILE nao encontrado."
  echo "Baixe na aba Releases do GitHub ou compile com: make ps5"
  exit 1
fi

echo "Enviando xcloudps5_server.elf para $PS5_IP:9021 ..."
nc -w 3 "$PS5_IP" 9021 < "$ELF_FILE"
echo "[OK] Abra no navegador do PS5 (ProsperoWeb/WebKit): http://127.0.0.1:8055"
