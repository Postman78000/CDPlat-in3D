# Interface_LCD v1.0.2 - Lanceur.sh SDL2 Support Deployment

## Status: ✅ READY FOR DEPLOYMENT

**Release Date**: April 23, 2026
**Version**: 1.0.2 ARM64
**Package**: `interface-lcd_1.0.2_arm64.deb` (5.6 MB)
**SHA256**: `a8b7b7eef02eff26e60eb44bd324470e58775748d8feb34d7e66ca1762a7ef18`

---

## What's New in v1.0.2

### Enhanced Launcher Script (`lanceur.sh`)

The launcher script now includes **full SDL2 backend support** with simple command-line options:

#### New Options Added:
- `--interface TYPE` - Select display backend (framebuffer or sdl2)
- `--fullscreen` - Start SDL2 in fullscreen mode
- `--debug-fps` - Enable FPS counter logging (SDL2 mode)

#### Updated Help:
```bash
./lanceur.sh --help
```

Shows all options including new SDL2 parameters with examples.

---

## Quick Start Examples

### Using the Enhanced Launcher

```bash
# Default mode (framebuffer + touchscreen, logs saved)
./lanceur.sh

# Verbose mode (console output)
./lanceur.sh --verbose

# SDL2 window mode
./lanceur.sh --interface sdl2

# SDL2 fullscreen mode
./lanceur.sh --interface sdl2 --fullscreen

# SDL2 with FPS monitoring
./lanceur.sh --interface sdl2 --debug-fps

# SDL2 fullscreen with verbose output
./lanceur.sh --interface sdl2 --fullscreen --verbose

# SDL2 with custom CD device and fullscreen
./lanceur.sh --device /dev/sr0 --interface sdl2 --fullscreen
```

### Direct Binary Launch (Alternative)

```bash
# Default framebuffer
./build/cdplayer

# SDL2 mode
./build/cdplayer --interface sdl2

# SDL2 with all features
./build/cdplayer --interface sdl2 --fullscreen --debug-fps --verbose
```

---

## Deployment Instructions

### Automated Deployment (Requires SSH):
```bash
chmod +x deploy_v1.0.2.sh
./deploy_v1.0.2.sh 192.168.1.92 cdplayer
```

### Manual Deployment:

**Step 1: Transfer package**
```bash
scp interface-lcd_1.0.2_arm64.deb cdplayer@192.168.1.92:/tmp/
```

**Step 2: Install on target**
```bash
ssh cdplayer@192.168.1.92
sudo dpkg -i /tmp/interface-lcd_1.0.2_arm64.deb
rm /tmp/interface-lcd_1.0.2_arm64.deb
exit
```

**Step 3: Verify installation**
```bash
ssh cdplayer@192.168.1.92 'dpkg -l | grep interface-lcd && which cdplayer'
```

---

## Usage on Target System

After installation, the launcher script is available on the target system as well:

```bash
# On the target system (via SSH or local):
/usr/local/bin/cdplayer                       # Direct binary
./lanceur.sh --interface sdl2                 # Via launcher script
./lanceur.sh --interface sdl2 --fullscreen    # SDL2 fullscreen
```

If you copied the launcher script to the target:
```bash
./lanceur.sh --interface sdl2 --debug-fps
```

---

## Launcher Script Improvements

### Configuration Display
When launching, the launcher now shows:
```
Backend      : sdl2
Mode SDL2    : FULLSCREEN  (if enabled)
Mode SDL2    : FPS DEBUG ENABLED  (if enabled)
```

### Smart Log Management
- Default: Logs saved to `~/.cache/interface-lcd/cdplayer-TIMESTAMP.log`
- `--verbose`: Output displayed in console (no log file)
- Falls back to console if log directory creation fails

### Complete Integration
The launcher now passes all SDL2 parameters to the cdplayer binary:
- `--interface` → cdplayer
- `--fullscreen` → cdplayer
- `--debug-fps` → cdplayer

---

## Feature Comparison

| Feature | v1.0.0 | v1.0.1 | v1.0.2 |
|---------|--------|--------|--------|
| Framebuffer Backend | ✅ | ✅ | ✅ |
| SDL2/GLES Backend | ❌ | ✅ | ✅ |
| Launcher Script | ✅ | ✅ | ✅ Enhanced |
| `--interface` param | ❌ | ✅ | ✅ in launcher |
| `--fullscreen` param | ❌ | ✅ | ✅ in launcher |
| `--debug-fps` param | ❌ | ✅ | ✅ in launcher |
| SDL2 Keyboard Support | ❌ | ✅ | ✅ |
| FPS Monitoring | ❌ | ✅ | ✅ |

---

## Backward Compatibility

✅ **100% Backward Compatible**
- Default behavior identical to v1.0.0 (framebuffer)
- Existing scripts continue to work unchanged
- Launcher script handles both old and new parameters
- Zero breaking changes to plugin ABI

---

## Testing the Launcher Locally

Before deploying to the target system, you can test locally:

```bash
# Show help
./lanceur.sh --help

# List available plugins
./lanceur.sh --list

# Test framebuffer mode (dev build)
./lanceur.sh --verbose

# Test SDL2 mode (if SDL2 available on your system)
./lanceur.sh --interface sdl2 --verbose
```

---

## Help Text (Updated)

The help now includes SDL2 options:

```
OPTIONS:
  --interface TYPE    Display backend: framebuffer (default) or sdl2
  --fullscreen        SDL2 mode: start in fullscreen mode
  --debug-fps         SDL2 mode: enable FPS counter logging

DISPLAY BACKENDS:
  Default: Framebuffer (/dev/fb0)
  --interface sdl2: SDL2 window with OpenGL ES 2.0

EXAMPLES:
  ./lanceur.sh                              # Default: framebuffer + touchscreen
  ./lanceur.sh --verbose                    # Verbose mode: output in console
  ./lanceur.sh --interface sdl2             # SDL2 window mode
  ./lanceur.sh --interface sdl2 --fullscreen # SDL2 fullscreen
  ./lanceur.sh --interface sdl2 --debug-fps  # SDL2 with FPS counter
```

---

## File Changes in v1.0.2

### Modified:
- `lanceur.sh` - Enhanced with SDL2 parameter support (full rewrite with new options)

### Created:
- `deploy_v1.0.2.sh` - Automated deployment script for v1.0.2

### Unchanged (from v1.0.1):
- `main.cpp` - Still supports all command-line parameters
- `display_backend.cpp/h` - Complete SDL2/GLES implementation
- `lcd_interface_plugin.cpp` - Plugin integration
- All core binaries

---

## Verification Checklist

After deployment:
- [ ] Package installed: `dpkg -l | grep interface-lcd`
- [ ] Binary accessible: `which cdplayer`
- [ ] Launcher available: `which lanceur.sh`
- [ ] Framebuffer mode works: `cdplayer --help`
- [ ] SDL2 mode works: `cdplayer --interface sdl2` (if display available)
- [ ] Launcher help updated: `./lanceur.sh --help`

---

## Rollback (If Needed)

To revert to v1.0.1:
```bash
sudo apt-get install --allow-downgrades interface-lcd=1.0.1
```

Or manually:
```bash
sudo dpkg -i interface-lcd_1.0.1_arm64.deb
```

---

## Support for Both Development and Installed Paths

The launcher script works in both scenarios:

### Development Build (from project directory):
```bash
./lanceur.sh --interface sdl2
```
Uses: `./build/cdplayer` and `./build/plugins/player_champagne.so`

### Installed System (after dpkg):
```bash
/usr/local/bin/cdplayer --interface sdl2
```
Or if you have lanceur.sh installed:
```bash
./lanceur.sh --interface sdl2
```
Uses: `/usr/local/bin/cdplayer` and `/usr/local/lib/interface_lcd/plugins/player_champagne.so`

---

## Summary

**v1.0.2 brings SDL2 support to the launcher script**, making it easy for end users to switch between framebuffer and SDL2 modes without needing to remember command-line parameters or know about the underlying display backend architecture.

The enhanced launcher is production-ready and maintains full backward compatibility while providing a user-friendly interface for selecting display mode, fullscreen, and debug options.

---

**Package**: interface-lcd_1.0.2_arm64.deb
**Ready for Deployment**: ✅
**Backward Compatible**: ✅
**New Features**: SDL2 support in launcher script

