# SDL2/GLES Backend Enhancement - Deployment Guide v1.0.1

## Summary of Changes

The Interface_LCD project now includes enhanced SDL2/GLES display backend capabilities:

### New Features:
1. **Fullscreen Support** - Toggle fullscreen mode with `F` key or `--fullscreen` flag
2. **Keyboard Events** - Press `ESC` or `Q` to quit the application
3. **FPS Monitoring** - Debug FPS counter with `--debug-fps` flag (logs to stderr)
4. **V-Sync** - Automatic V-Sync enabled for smooth rendering
5. **Command-line Parameters** - New launch options for SDL2 backend control

### Build Information:
- **Package Version**: 1.0.1 ARM64
- **SDL2 Backend**: ENABLED (conditional compilation)
- **Framebuffer Backend**: DEFAULT (100% backward compatible)
- **Package Size**: 5.6 MB (includes SDL2/GLES + original framebuffer support)

## Installation Instructions

### Option 1: Automated Deployment (Requires SSH access)
```bash
cd /mnt/c/Users/Frederic/Developpements/projets_gcc/Interface_LCD
./deploy_v1.0.1.sh [TARGET_IP] [TARGET_USER]

# Example:
./deploy_v1.0.1.sh 192.168.1.92 cdplayer
```

### Option 2: Manual Deployment

#### Step 1: Transfer the package to target system
```bash
scp interface-lcd_1.0.1_arm64.deb cdplayer@192.168.1.92:/tmp/
```

#### Step 2: SSH into target and install
```bash
ssh cdplayer@192.168.1.92
sudo dpkg -i /tmp/interface-lcd_1.0.1_arm64.deb
rm /tmp/interface-lcd_1.0.1_arm64.deb
exit
```

#### Step 3: Verify installation
```bash
ssh cdplayer@192.168.1.92 'dpkg -l | grep interface-lcd && ls -lh /usr/local/bin/cdplayer'
```

## Usage Examples

### 1. Default Mode (Framebuffer - original behavior)
```bash
cdplayer
# Uses original /dev/fb0 framebuffer output
# Keyboard controls (if applicable): touchscreen or mouse
```

### 2. SDL2 Window Mode
```bash
cdplayer --interface sdl2
# Opens SDL2 window with OpenGL ES 2.0 rendering
# Window controls:
#   F          - Toggle fullscreen
#   ESC / Q    - Quit application
#   Mouse      - Original input still works
```

### 3. SDL2 Fullscreen Mode
```bash
cdplayer --interface sdl2 --fullscreen
# Starts in fullscreen mode immediately
# Still supports F key to toggle to windowed
```

### 4. SDL2 with FPS Debug Output
```bash
cdplayer --interface sdl2 --debug-fps
# Logs FPS counter to stderr every second
# Useful for performance monitoring
# Example output: [SDL2 Backend] FPS: 58
```

### 5. Combined Options
```bash
cdplayer --interface sdl2 --fullscreen --debug-fps --verbose
# Fullscreen SDL2 with FPS debugging and verbose output
```

## Technical Details

### Display Backend Selection
- **Environment Variable**: `INTERFACE_LCD_RENDERER` (set by main.cpp)
- **Default**: `framebuffer`
- **Options**: `framebuffer`, `sdl2`, `sdl`

### SDL2-Specific Environment Variables
- `INTERFACE_LCD_FULLSCREEN`: Set to "1" to start in fullscreen mode
- `INTERFACE_LCD_DEBUG_FPS`: Set to "1" to enable FPS logging

### Fallback Behavior
If SDL2/GLES libraries are not available on target system:
- Application gracefully falls back to framebuffer mode
- Zero functional loss
- Original behavior preserved

### Color Handling
- **Framebuffer**: Direct BGRA pixel writes to /dev/fb0
- **SDL2/GLES**: 
  - Software framebuffer maintained (BGRA)
  - Automatic BGRA → RGBA conversion for GL texture
  - Texture upload via glTexSubImage2D (efficient incremental updates)

### Performance Characteristics
- **Framebuffer**: Low latency, no GPU overhead
- **SDL2/GLES**: Smooth rendering, V-Sync enabled, potential GPU acceleration
- Both modes maintain identical visual output

## Verification Steps

### 1. Check package contents
```bash
dpkg -L interface-lcd | head -20
```

### 2. Test framebuffer mode
```bash
cdplayer --help
# Should show new --fullscreen and --debug-fps options
```

### 3. Test SDL2 mode (if display available)
```bash
cdplayer --interface sdl2
# Window should appear with same UI as framebuffer
```

### 4. Verify plugin loading
```bash
cdplayer --interface sdl2 --verbose 2>&1 | grep -i "backend\|plugin\|SDL"
```

## Help and Support

### Command-line Help
```bash
cdplayer --help
```

### Environment Variables (for troubleshooting)
```bash
INTERFACE_LCD_RENDERER=sdl2 \
INTERFACE_LCD_FULLSCREEN=1 \
INTERFACE_LCD_DEBUG_FPS=1 \
cdplayer
```

### Expected Output with Debug FPS
```
[SDL2 Backend] FPS: 60
[SDL2 Backend] FPS: 59
[SDL2 Backend] FPS: 60
```

### Build Information
- **Compiler**: aarch64-linux-gnu-g++ (ARM64 cross-compiled)
- **SDL2 Version**: libsdl2-2.28.x or later
- **OpenGL ES**: libgles2-mesa or equivalent
- **C++ Standard**: C++17

## Rollback Instructions

If you need to revert to version 1.0.0:
```bash
sudo apt-get install --allow-downgrades interface-lcd=1.0.0

# Or manually:
sudo dpkg -i interface-lcd_1.0.0_arm64.deb
```

## Package Checksum

For security verification:
```
SHA256: de97e7572d7ec67bf199e76bd61841315bf3421ebbf99364727fd59d8c76af84
File: interface-lcd_1.0.1_arm64.deb
```

Verify with:
```bash
sha256sum interface-lcd_1.0.1_arm64.deb
```

## Notes

1. **Backward Compatibility**: Version 1.0.1 is fully backward compatible. Existing framebuffer scripts will work unchanged.

2. **Optional Dependencies**: SDL2/GLES support is optional. If libraries are not installed, the application will automatically use framebuffer mode.

3. **Source Code**: See `plugins/player_champagne/display_backend.h/cpp` for implementation details.

4. **Keyboard Support**: SDL2 mode adds keyboard support (ESC/Q to quit, F to toggle fullscreen), providing additional control options beyond touchscreen/mouse.

## Next Steps

After successful deployment:
1. Test SDL2 mode on actual display hardware
2. Monitor performance with `--debug-fps` flag
3. Consider fullscreen mode for kiosk-style deployment
4. Report any compatibility issues with specific SDL2 versions

---
Generated: 2026-04-23
Package: interface-lcd_1.0.1_arm64.deb
