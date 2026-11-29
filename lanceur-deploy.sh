#!/bin/bash

# ============================================================================
# CD Player Interface - Deployment Launcher
# ============================================================================

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PACKAGED_LAUNCHER="${PACKAGED_LAUNCHER:-false}"
USE_SYSTEM_INSTALL="${USE_SYSTEM_INSTALL:-false}"

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

# Configuration
if [ "$PACKAGED_LAUNCHER" = "true" ] || [ "$USE_SYSTEM_INSTALL" = "true" ]; then
    MODE="system"
    CDPLAYER_BIN="/usr/local/bin/cdplayer"
elif [ -f "$SCRIPT_DIR/build/cdplayer" ]; then
    MODE="development"
    CDPLAYER_BIN="$SCRIPT_DIR/build/cdplayer"
elif [ -f "$SCRIPT_DIR/build-arm64/cdplayer" ]; then
    MODE="development"
    CDPLAYER_BIN="$SCRIPT_DIR/build-arm64/cdplayer"
else
    print_error "No local compiled cdplayer found"
    echo "  - Expected: $SCRIPT_DIR/build/cdplayer"
    echo "  - Or:       $SCRIPT_DIR/build-arm64/cdplayer"
    echo "  - To force the installed package: USE_SYSTEM_INSTALL=true $0"
    exit 1
fi

DEVICE="${CD_DEVICE:-/dev/cdrom}"
# Utilisation du DAC JCALLY USB par défaut si non spécifié
DEFAULT_ALSA_DEVICE="plughw:CARD=JCALLY,DEV=0"
ALSA_DEVICE="${ALSA_DEVICE:-$DEFAULT_ALSA_DEVICE}"
LOG_DIR="${XDG_RUNTIME_DIR:-.}"
LOG_FILE="$LOG_DIR/cdplayer-$(date +%Y%m%d-%H%M%S).log"

# Functions
print_success() { echo -e "${GREEN}✓ $1${NC}"; }
print_error() { echo -e "${RED}✗ $1${NC}"; }
print_warning() { echo -e "${YELLOW}⚠ $1${NC}"; }
print_info() { echo -e "${BLUE}ℹ $1${NC}"; }

ensure_executable() {
    local path="$1"

    if [ ! -f "$path" ]; then
        return 1
    fi

    if [ ! -x "$path" ] && [ -w "$path" ]; then
        chmod a+x "$path" 2>/dev/null || true
    fi

    [ -x "$path" ]
}

# Cursor management
hide_cursor() {
    setterm -cursor off 2>/dev/null || tput civis 2>/dev/null || echo -e "\e[?25l" 2>/dev/null || true
}

show_cursor() {
    setterm -cursor on 2>/dev/null || tput cnorm 2>/dev/null || echo -e "\e[?25h" 2>/dev/null || true
}

# Ensure cursor is shown on exit
trap show_cursor EXIT INT TERM

# Main logic
main() {
    echo "════════════════════════════════════════════════════════════"
    print_info "CD Player Interface Launcher"
    echo "════════════════════════════════════════════════════════════"
    echo

    # Check if binary exists
    if [ ! -f "$CDPLAYER_BIN" ]; then
        print_error "Binary not found: $CDPLAYER_BIN"
        print_info "Build the project first or force the installed package with USE_SYSTEM_INSTALL=true"
        exit 1
    fi
    ensure_executable "$CDPLAYER_BIN" || { print_error "Binary is not runnable: $CDPLAYER_BIN"; exit 1; }
    print_success "Binary found: $CDPLAYER_BIN"

    # Check device if provided
    if [ -n "${DEVICE}" ] && [ ! -e "$DEVICE" ]; then
        print_warning "CD device not found: $DEVICE (running in simulation mode)"
    else
        print_success "Device available: $DEVICE"
    fi

    echo
    print_info "Starting CD Player Interface..."
    echo "Mode: $MODE"
    echo "Logs: $LOG_FILE"
    echo "────────────────────────────────────────────────────────────"
    echo

    hide_cursor

    # Lancement avec la variable d'environnement pour ALSA (JCALLY par défaut)
    INTERFACE_LCD_ALSA_DEVICE="$ALSA_DEVICE" "$CDPLAYER_BIN" 2>&1 | tee "$LOG_FILE"
}

main "$@"
