#!/usr/bin/env bash
# Installé sous /usr/local/bin/cdplayer-launch : lance le lecteur en plein écran.
# L'interface WebView exige une session graphique (Wayland ou X11).
# Variables : ALSA_DEVICE (sortie audio), CDPLAYER_WINDOWED=1 (fenêtre).
set -euo pipefail

CDPLAYER_BIN="/usr/local/bin/cdplayer"

if [ ! -x "$CDPLAYER_BIN" ]; then
    echo "Erreur : $CDPLAYER_BIN introuvable. Installez le paquet interface-lcd." >&2
    exit 1
fi

if [ -z "${DISPLAY:-}" ] && [ -z "${WAYLAND_DISPLAY:-}" ]; then
    echo "Erreur : aucune session graphique (DISPLAY et WAYLAND_DISPLAY vides)." >&2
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
export INTERFACE_LCD_ALSA_DEVICE="$ALSA_DEVICE"

ARGS=()
if [ "${CDPLAYER_WINDOWED:-0}" != "1" ]; then
    ARGS+=(--fullscreen)
fi

exec "$CDPLAYER_BIN" ${ARGS[@]+"${ARGS[@]}"} "$@"
