#!/bin/bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PLUGIN_DIR="$ROOT_DIR/plugins/player_champagne"
RES_DIR="$PLUGIN_DIR/ressources"
OUT_BUNDLE="$PLUGIN_DIR/ressources.bin"

if [ ! -d "$RES_DIR" ]; then
    echo "Erreur: dossier ressources introuvable: $RES_DIR" >&2
    exit 1
fi

TMP_BUNDLE="$(mktemp "${OUT_BUNDLE}.XXXXXX")"

tar -czf "$TMP_BUNDLE" -C "$PLUGIN_DIR" "ressources"

mv -f "$TMP_BUNDLE" "$OUT_BUNDLE"

echo "Ressources regenerees: $OUT_BUNDLE"
