#!/usr/bin/env bash
# Installé sous /usr/local/bin/cdplayer-launch : lance le lecteur en plein écran.
# L'interface 3D fonctionne sous Wayland, X11 ou directement en DRM/KMS ; le
# repli 2D (WebView) exige une session graphique.
# Variables : ALSA_DEVICE (sortie audio), CDPLAYER_WINDOWED=1 (fenêtre).
set -euo pipefail

CDPLAYER_BIN="/usr/local/bin/cdplayer"

if [ ! -x "$CDPLAYER_BIN" ]; then
    echo "Erreur : $CDPLAYER_BIN introuvable. Installez le paquet cdplat-in3d." >&2
    exit 1
fi

# DAC USB JCALLY s'il est branché, sinon la sortie ALSA par défaut
if [ -z "${ALSA_DEVICE:-}" ]; then
    if grep -qi "jcally" /proc/asound/cards 2>/dev/null; then
        ALSA_DEVICE="plughw:CARD=JCALLY,DEV=0"
    else
        ALSA_DEVICE="default"
    fi
fi
export CDPLAT_IN3D_ALSA_DEVICE="$ALSA_DEVICE"

ARGS=()
if [ -z "${DISPLAY:-}" ] && [ -z "${WAYLAND_DISPLAY:-}" ]; then
    # Sans session graphique, seul l'affichage 3D direct (DRM/KMS) est possible
    ARGS+=(--ui "${CDPLAT_IN3D_UI:-3d}")
fi
if [ "${CDPLAYER_WINDOWED:-0}" != "1" ]; then
    ARGS+=(--fullscreen)
fi

exec "$CDPLAYER_BIN" ${ARGS[@]+"${ARGS[@]}"} "$@"
