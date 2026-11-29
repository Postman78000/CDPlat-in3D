#!/usr/bin/env bash
set -euo pipefail


INSTALL_PREFIX="/usr/local"
CDPLAYER_BIN="$INSTALL_PREFIX/bin/cdplayer"
# Utilisation du DAC JCALLY USB par défaut si non spécifié
DEFAULT_ALSA_DEVICE="plughw:CARD=JCALLY,DEV=0"
DEFAULT_DEVICE="${CD_DEVICE:-/dev/cdrom}"
ALSA_DEVICE="${ALSA_DEVICE:-$DEFAULT_ALSA_DEVICE}"

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

print_success() { echo -e "${GREEN}✓ $1${NC}"; }
print_error() { echo -e "${RED}✗ $1${NC}"; }
print_warning() { echo -e "${YELLOW}⚠ $1${NC}"; }
print_info() { echo -e "${BLUE}ℹ $1${NC}"; }

ensure_executable() {
    local path="$1"

    [ -f "$path" ] || return 1
    [ -x "$path" ] || return 1
}

main() {
    echo "════════════════════════════════════════════════════════════"
    print_info "CD Player Interface - Debian Package Launcher"
    echo "════════════════════════════════════════════════════════════"
    echo

    if ! ensure_executable "$CDPLAYER_BIN"; then
        print_error "Installed binary not found or not executable: $CDPLAYER_BIN"
        print_info "Install the Debian package on the target machine first."
        exit 1
    fi

    print_success "Installed binary found: $CDPLAYER_BIN"

    if [ ! -e "$DEFAULT_DEVICE" ]; then
        print_warning "CD device not found: $DEFAULT_DEVICE"
    else
        print_success "Device available: $DEFAULT_DEVICE"
    fi

    echo
    print_info "Launching installed package binary (JCALLY DAC par défaut)"
    echo "Command: INTERFACE_LCD_ALSA_DEVICE=$ALSA_DEVICE $CDPLAYER_BIN $*"
    echo

    # Passe la variable d'environnement pour ALSA
    INTERFACE_LCD_ALSA_DEVICE="$ALSA_DEVICE" "$CDPLAYER_BIN" "$@"
}

main "$@"