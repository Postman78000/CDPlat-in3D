#!/bin/bash

# ============================================================================
# CD Player Interface - Advanced Launch Script with Plugin Management
# ============================================================================
# This version works both in development mode and system-installed mode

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
DEFAULT_PLUGIN_NAME="player_champagne_web"
DEVICE="/dev/cdrom"
VERBOSE=false
LOG_FILE=""
DEFAULT_ALSA_DEVICE="plughw:CARD=JCALLY,DEV=0"
ALSA_DEVICE="${ALSA_DEVICE:-$DEFAULT_ALSA_DEVICE}"
JACK_ALSA_DEVICE="${JACK_ALSA_DEVICE:-plughw:0,0}"
AUDIO_PRESET="jcally"

# Paths detection: prefer local repository builds on development machines
if [ "$PACKAGED_LAUNCHER" = "true" ] || [ "$USE_SYSTEM_INSTALL" = "true" ]; then
    CDPLAYER_BIN="/usr/local/bin/cdplayer"
    PLUGIN_DIR="/usr/local/lib/interface_lcd/plugins"
    RESOURCE_BASE="/usr/local/lib/interface_lcd/plugins"
    MODE="system"
elif [ -f "$SCRIPT_DIR/build/cdplayer" ]; then
    BUILD_DIR="$SCRIPT_DIR/build"
    CDPLAYER_BIN="$BUILD_DIR/cdplayer"
    PLUGIN_DIR="$BUILD_DIR/plugins"
    RESOURCE_BASE="$SCRIPT_DIR/plugins"
    MODE="development"
elif [ -f "$SCRIPT_DIR/build-arm64/cdplayer" ]; then
    BUILD_DIR="$SCRIPT_DIR/build-arm64"
    CDPLAYER_BIN="$BUILD_DIR/cdplayer"
    PLUGIN_DIR="$BUILD_DIR/plugins"
    RESOURCE_BASE="$SCRIPT_DIR/plugins"
    MODE="development"
else
    echo "Error: no local compiled cdplayer found in this repository"
    echo "  - Expected: $SCRIPT_DIR/build/cdplayer"
    echo "  - Or:       $SCRIPT_DIR/build-arm64/cdplayer"
    echo "  - To force the installed package: USE_SYSTEM_INSTALL=true $0"
    exit 1
fi

PLUGIN_PATH="$PLUGIN_DIR/${DEFAULT_PLUGIN_NAME}.so"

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
    (no option)         Launch with default plugin (${DEFAULT_PLUGIN_NAME}) in touchscreen mode (logs to file)
    -v, --verbose       Launch in verbose mode (output displayed in console)
  --list, -l          List all available plugins
  --plugin, -p NAME   Launch with specific plugin
    --alsa-device ALSA  Force ALSA output (custom ALSA device string)
    --jack-audio        Force onboard jack output (${JACK_ALSA_DEVICE})
  --device PATH       Specify CD-ROM device (default: /dev/cdrom)
  --touchscreen PATH  Specify touchscreen device (default: auto-detect)
  --mouse             Enable mouse mode (default: touchscreen mode)
  --interface TYPE    Display backend: framebuffer (default) or sdl2
  --fullscreen        SDL2 mode: start in fullscreen mode
  --debug-fps         SDL2 mode: enable FPS counter logging
  --help, -h          Show this help message

${GREEN}INPUT MODES:${NC}
  Default: Touchscreen mode (even if mouse is connected)
  --mouse: Exclusive mouse mode (touchscreen disabled)

${GREEN}DISPLAY BACKENDS:${NC}
  Default: Framebuffer (/dev/fb0)
  --interface sdl2: SDL2 window with OpenGL ES 2.0

${GREEN}EXAMPLES:${NC}
  $(basename "$0")                              # Default: framebuffer + touchscreen
  $(basename "$0") --verbose                    # Verbose mode: output in console
  $(basename "$0") --interface sdl2             # SDL2 window mode
  $(basename "$0") --interface sdl2 --fullscreen # SDL2 fullscreen
  $(basename "$0") --interface sdl2 --debug-fps  # SDL2 with FPS counter
    $(basename "$0") --jack-audio                # Force onboard jack output
    $(basename "$0") --alsa-device plughw:1,0    # Force custom ALSA output
  $(basename "$0") --list                       # List plugins
  $(basename "$0") --device /dev/sr0            # Custom CD device
  $(basename "$0") --mouse                      # Use mouse mode instead of touchscreen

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
# INPUT MODE: Default is touchscreen, mouse only if explicitly requested
FORCE_MOUSE=false
TOUCHSCREEN_DEVICE=""
INTERFACE_TYPE="framebuffer"
FULLSCREEN=false
DEBUG_FPS=false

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
        --mouse) 
            FORCE_MOUSE=true
            print_info "Mode souris explicitement demandé (--mouse)"
            shift 
            ;;
        --interface) 
            INTERFACE_TYPE="$2"
            print_info "Interface sélectionnée: $INTERFACE_TYPE"
            shift 2 
            ;;
        --fullscreen) 
            FULLSCREEN=true
            print_info "Mode plein écran SDL2 activé"
            shift 
            ;;
        --debug-fps) 
            DEBUG_FPS=true
            print_info "Compteur FPS SDL2 activé"
            shift 
            ;;
        *) print_error "Unknown option: $1"; show_help; exit 1 ;;
    esac
done

# Only setup logging for development mode
if [ "$MODE" = "development" ]; then
    # Logging mode
    CACHE_DIR="$HOME/.cache/interface-lcd"
    LOG_TIMESTAMP=$(date +"%Y%m%d-%H%M%S")
    LOG_FILE="$CACHE_DIR/cdplayer-${LOG_TIMESTAMP}.log"

    if [ "$VERBOSE" = false ]; then
        mkdir -p "$CACHE_DIR" 2>/dev/null || {
            print_warning "Impossible de créer le répertoire cache des logs"
            print_warning "Bascule en mode console (--verbose implicite)"
            VERBOSE=true
        }
    fi
fi

# Verification
[ ! -f "$CDPLAYER_BIN" ] && { print_error "Executable not found: $CDPLAYER_BIN"; exit 1; }
ensure_executable "$CDPLAYER_BIN" || { print_error "Executable is not runnable: $CDPLAYER_BIN"; exit 1; }

if [ "$MODE" = "development" ] && [ ! -f "$PLUGIN_PATH" ]; then 
    print_error "Plugin not found: $PLUGIN_PATH"
    exit 1
fi

# Display startup banner
echo ""
echo -e "${BLUE}═══════════════════════════════════════════════════════════════${NC}"
echo -e "${BLUE}║${NC}          CD PLAYER INTERFACE - Plugin Architecture             ${BLUE}║${NC}"
echo -e "${BLUE}═══════════════════════════════════════════════════════════════${NC}"
echo ""
echo "Mode: $MODE"
echo "Démarrage de l'interface LCD..."
echo ""
echo "Configuration:"
echo "  Exécutable   : $CDPLAYER_BIN"
if [ "$MODE" = "development" ]; then
    echo "  Plugin       : $(basename $PLUGIN_PATH)"
fi
echo "  Appareil     : $DEVICE"
echo "  ALSA output  : $ALSA_DEVICE ($AUDIO_PRESET)"
echo ""

if [ "$FORCE_MOUSE" = true ]; then
    echo -e "  ${YELLOW}Mode entrée  : SOURIS (--mouse)${NC}"
else
    echo -e "  ${GREEN}Mode entrée  : TOUCHSCREEN (défaut)${NC}"
fi

if [ -n "$TOUCHSCREEN_DEVICE" ]; then
    echo "  Touchscreen  : $TOUCHSCREEN_DEVICE"
else
    echo "  Touchscreen  : auto-detect"
fi

echo "  Backend      : $INTERFACE_TYPE"
if [ "$FULLSCREEN" = true ]; then
    echo -e "  ${YELLOW}Mode SDL2    : FULLSCREEN${NC}"
fi
if [ "$DEBUG_FPS" = true ]; then
    echo -e "  ${YELLOW}Mode SDL2    : FPS DEBUG ENABLED${NC}"
fi
echo ""
echo "─────────────────────────────────────────────────────────────────"
echo ""

# Logging mode information
if [ "$MODE" = "development" ]; then
    if [ "$VERBOSE" = true ]; then
        print_info "Mode verbeux activé: sortie affichée dans la console"
        echo ""
    else
        print_info "Sortie redirigée vers le fichier log: $LOG_FILE"
        echo ""
    fi
fi

# Hide terminal cursor while framebuffer UI is running
hide_cursor

# Launch program
CMD_ARGS=()

# Add plugin path only in development mode
if [ "$MODE" = "development" ]; then
    CMD_ARGS+=("--plugin" "$PLUGIN_PATH")
fi

CMD_ARGS+=("--device" "$DEVICE")
[ -n "$TOUCHSCREEN_DEVICE" ] && CMD_ARGS+=("--touchscreen" "$TOUCHSCREEN_DEVICE")
[ "$FORCE_MOUSE" = true ] && CMD_ARGS+=("--mouse")
[ "$INTERFACE_TYPE" != "framebuffer" ] && CMD_ARGS+=("--interface" "$INTERFACE_TYPE")
[ "$FULLSCREEN" = true ] && CMD_ARGS+=("--fullscreen")
[ "$DEBUG_FPS" = true ] && CMD_ARGS+=("--debug-fps")

if [ "$MODE" = "development" ]; then
    if [ "$VERBOSE" = true ]; then
        INTERFACE_LCD_ALSA_DEVICE="$ALSA_DEVICE" "$CDPLAYER_BIN" "${CMD_ARGS[@]}"
        EXIT_CODE=$?
    else
        INTERFACE_LCD_ALSA_DEVICE="$ALSA_DEVICE" "$CDPLAYER_BIN" "${CMD_ARGS[@]}" > "$LOG_FILE" 2>&1
        EXIT_CODE=$?
    fi
else
    # System mode: always verbose by default
    INTERFACE_LCD_ALSA_DEVICE="$ALSA_DEVICE" "$CDPLAYER_BIN" "${CMD_ARGS[@]}"
    EXIT_CODE=$?
fi

echo ""
echo "─────────────────────────────────────────────────────────────────"
echo ""

if [ "$MODE" = "development" ] && [ "$VERBOSE" = false ]; then
    print_info "Logs sauvegardés dans: $LOG_FILE"
fi

# Show exit code
if [ $EXIT_CODE -eq 0 ]; then
    print_success "Application fermée normalement"
else
    print_error "Application fermée avec le code: $EXIT_CODE"
fi

exit $EXIT_CODE
