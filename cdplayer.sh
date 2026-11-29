#!/bin/bash

# ============================================================================
# CD Player Interface - Advanced Launch Script with Plugin Management
# ============================================================================

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

# Configuration
DEFAULT_PLUGIN_NAME="player_champagne_web"
DEVICE="/dev/cdrom"
VERBOSE=false
LOG_FILE=""
ALSA_DEVICE="default"
JACK_ALSA_DEVICE="${JACK_ALSA_DEVICE:-plughw:0,0}"
AUDIO_PRESET="jcally"

# Paths (installed only)
INSTALL_PREFIX="/usr/local"
CDPLAYER_BIN="$INSTALL_PREFIX/bin/cdplayer"
PLUGIN_DIR="$INSTALL_PREFIX/lib/interface_lcd/plugins"
RESOURCE_BASE="$INSTALL_PREFIX/lib/interface_lcd/plugins"

PLUGIN_PATH="$PLUGIN_DIR/${DEFAULT_PLUGIN_NAME}.so"

# Functions
print_success() { echo -e "${GREEN}✓ $1${NC}"; }
print_error() { echo -e "${RED}✗ $1${NC}"; }
print_warning() { echo -e "${YELLOW}⚠ $1${NC}"; }
print_info() { echo -e "${BLUE}ℹ $1${NC}"; }

# Cursor management functions
hide_cursor() {
    setterm -cursor off 2>/dev/null || tput civis 2>/dev/null || echo -e "\e[?25l" 2>/dev/null || true
}

show_cursor() {
    setterm -cursor on 2>/dev/null || tput cnorm 2>/dev/null || echo -e "\e[?25h" 2>/dev/null || true
}

# Ensure cursor is shown on exit (trap)
trap show_cursor EXIT INT TERM

show_help() {
    cat << EOF
${BLUE}═══════════════════════════════════════════════════════════════${NC}
${BLUE}║${NC}          CD PLAYER INTERFACE - Plugin System                ${BLUE}║${NC}
${BLUE}═══════════════════════════════════════════════════════════════${NC}

${GREEN}USAGE:${NC}
  $(basename "$0") [OPTION]

${GREEN}OPTIONS:${NC}
  (no option)         Launch with default plugin (${DEFAULT_PLUGIN_NAME})
    -v, --verbose       Launch in verbose mode (logs to ~/.cache/interface-lcd/cdplayer-YYYYMMDD-HHMMSS.log)
  --list, -l          List all available plugins
  --plugin, -p NAME   Launch with specific plugin
        --alsa-device ALSA  Force ALSA output (custom ALSA device string)
        --jack-audio        Force onboard jack output (${JACK_ALSA_DEVICE})
    --device PATH       Specify CD-ROM device (default: /dev/cdrom)
    --touchscreen PATH  Specify touchscreen device (default: auto-detect)
        --mouse             Force mouse input (ignore touchscreen)
  --help, -h          Show this help message

${GREEN}EXAMPLES:${NC}
  $(basename "$0")                              # Default plugin
  $(basename "$0") --verbose                    # Verbose mode with logging
  $(basename "$0") --list                       # List plugins
  $(basename "$0") --plugin ${DEFAULT_PLUGIN_NAME}  # Specific plugin
        $(basename "$0") --jack-audio                # Force onboard jack output
        $(basename "$0") --alsa-device plughw:1,0    # Force custom ALSA output
    $(basename "$0") --device /dev/sr0            # Custom CD device
    $(basename "$0") --touchscreen /dev/input/event0  # Touchscreen device
    $(basename "$0") --mouse                      # Force mouse input

${BLUE}═══════════════════════════════════════════════════════════════${NC}
EOF
}

list_plugins() {
    echo ""
    echo -e "${BLUE}═══════════════════════════════════════════════════════════════${NC}"
    echo -e "${BLUE}║${NC}          Available Plugins                                  ${BLUE}║${NC}"
    echo -e "${BLUE}═══════════════════════════════════════════════════════════════${NC}"
    echo ""
    
    [ ! -d "$PLUGIN_DIR" ] && { print_error "Plugins directory not found"; return 1; }
    
    local found=0
        for plugin in $(find "$PLUGIN_DIR" -maxdepth 1 -name "*.so" 2>/dev/null); do
        [ -f "$plugin" ] || continue
        local pname=$(basename "$plugin" .so)
        local marker=""
        [ "$pname" = "$DEFAULT_PLUGIN_NAME" ] && marker=" ${GREEN}(DEFAULT)${NC}"
        echo -e "${GREEN}✓${NC} ${pname}${marker}"
        found=$((found + 1))
    done
    
    [ $found -eq 0 ] && { print_error "No plugins found"; return 1; }
    
    echo ""
    echo -e "Found ${GREEN}$found${NC} plugin(s)"
    echo -e "Usage: $(basename "$0") --plugin <name>"
    echo -e "${BLUE}═══════════════════════════════════════════════════════════════${NC}"
    echo ""
}

# Parse arguments
FORCE_MOUSE=false
TOUCHSCREEN_DEVICE=""

while [[ $# -gt 0 ]]; do
    case $1 in
        --help|-h) show_help; exit 0 ;;
        -v|--verbose) VERBOSE=true; shift ;;
        --list|-l) list_plugins; exit 0 ;;
        --plugin|-p) DEFAULT_PLUGIN_NAME="$2"; PLUGIN_PATH="$PLUGIN_DIR/${DEFAULT_PLUGIN_NAME}.so"; shift 2 ;;
        --alsa-device) ALSA_DEVICE="$2"; AUDIO_PRESET="custom"; shift 2 ;;
        --jack-audio) ALSA_DEVICE="$JACK_ALSA_DEVICE"; AUDIO_PRESET="jack"; shift ;;
        --device) DEVICE="$2"; shift 2 ;;
        --touchscreen) TOUCHSCREEN_DEVICE="$2"; shift 2 ;;
        --mouse) FORCE_MOUSE=true; shift ;;
        *) print_error "Unknown option: $1"; show_help; exit 1 ;;
    esac
done

# Header
echo -e "${BLUE}"
echo "╔════════════════════════════════════════════════════════════════╗"
echo "║          CD PLAYER INTERFACE - Plugin Architecture             ║"
echo "╚════════════════════════════════════════════════════════════════╝"
echo -e "${NC}"
echo ""
echo "Vérifications pré-lancement..."
echo ""

# Verify executable
[ ! -f "$CDPLAYER_BIN" ] && { print_error "Executable not found: $CDPLAYER_BIN"; exit 1; }
print_success "Exécutable trouvé"

# Verify plugin
[ ! -f "$PLUGIN_PATH" ] && { print_error "Plugin not found: $PLUGIN_PATH"; echo ""; list_plugins; exit 1; }
print_success "Plugin trouvé"

# Check CD device
if [ ! -e "$DEVICE" ]; then
    print_warning "Périphérique CD-ROM non trouvé: $DEVICE"
    echo "            Continuation sans CD-ROM physique..."
else
    print_success "Périphérique CD-ROM détecté: $DEVICE"
fi

echo ""
echo "─────────────────────────────────────────────────────────────────"
echo ""
print_info "Lancement du programme..."
echo ""
echo "  Exécutable   : $CDPLAYER_BIN"
echo "  Plugin       : $PLUGIN_PATH"
echo "  CD-ROM       : $DEVICE"
echo "  ALSA output  : $ALSA_DEVICE ($AUDIO_PRESET)"
if [ -n "$TOUCHSCREEN_DEVICE" ]; then
    echo "  Touchscreen  : $TOUCHSCREEN_DEVICE"
else
    echo "  Touchscreen  : auto-detect"
fi
echo ""
echo "─────────────────────────────────────────────────────────────────"
echo ""

# Setup logging if verbose mode is enabled
if [ "$VERBOSE" = true ]; then
    # Ensure cache directory exists
    CACHE_DIR="$HOME/.cache/interface-lcd"
    if [ ! -d "$CACHE_DIR" ]; then
        mkdir -p "$CACHE_DIR" 2>/dev/null || {
            print_warning "Impossible de créer le répertoire .cache"
            VERBOSE=false
        }
    fi
    
    if [ "$VERBOSE" = true ]; then
        # Create dated log file
        LOG_TIMESTAMP=$(date +"%Y%m%d-%H%M%S")
        LOG_FILE="$CACHE_DIR/cdplayer-${LOG_TIMESTAMP}.log"
        print_info "Mode verbeux activé"
        print_info "Les logs seront sauvegardés dans: $LOG_FILE"
        echo ""
    fi
fi

# Launch program
if [ "$VERBOSE" = true ] && [ -n "$LOG_FILE" ]; then
    # Verbose mode: redirect all output to log file and console
    print_info "Redirection de la sortie vers le fichier log..."
    echo ""
    
    # Create log file with header
    {
        echo "========================================="
        echo "CD Player Interface - Log"
        echo "Date: $(date)"
        echo "========================================="
        echo ""
        echo "Command: $CDPLAYER_BIN --plugin $PLUGIN_PATH --device $DEVICE"
        echo ""
        echo "========================================="
        echo ""
    } > "$LOG_FILE"
    
    # Run program and tee output to both console and log
    CMD_ARGS=("--plugin" "$PLUGIN_PATH" "--device" "$DEVICE")
    [ -n "$TOUCHSCREEN_DEVICE" ] && CMD_ARGS+=("--touchscreen" "$TOUCHSCREEN_DEVICE")
    [ "$FORCE_MOUSE" = true ] && CMD_ARGS+=("--mouse")
    INTERFACE_LCD_ALSA_DEVICE="$ALSA_DEVICE" "$CDPLAYER_BIN" "${CMD_ARGS[@]}" 2>&1 | tee -a "$LOG_FILE"
    EXIT_CODE=${PIPESTATUS[0]}
else
    # Normal mode: no logging, just run
    CMD_ARGS=("--plugin" "$PLUGIN_PATH" "--device" "$DEVICE")
    [ -n "$TOUCHSCREEN_DEVICE" ] && CMD_ARGS+=("--touchscreen" "$TOUCHSCREEN_DEVICE")
    [ "$FORCE_MOUSE" = true ] && CMD_ARGS+=("--mouse")
    INTERFACE_LCD_ALSA_DEVICE="$ALSA_DEVICE" "$CDPLAYER_BIN" "${CMD_ARGS[@]}"
    EXIT_CODE=$?
fi

echo ""
echo "─────────────────────────────────────────────────────────────────"
echo ""

if [ "$VERBOSE" = true ] && [ -n "$LOG_FILE" ]; then
    print_success "Programme terminé"
    print_info "Logs sauvegardés dans: $LOG_FILE"
    [ $EXIT_CODE -eq 0 ] && print_success "Programme terminé normalement" || print_warning "Programme terminé avec code: $EXIT_CODE"
else
    [ $EXIT_CODE -eq 0 ] && print_success "Programme terminé normalement" || print_warning "Programme terminé avec code: $EXIT_CODE"
fi
#clear
exit $EXIT_CODE
