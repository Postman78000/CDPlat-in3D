# Deployment Guide - Manual ARM64 Package Deployment

## Quick Deployment

### Step 1: Package Ready
✅ Package created: `interface-lcd_1.0.0_arm64.deb` (3.8M)

### Step 2: Transfer to Target
Open your terminal on Windows and run:

```bash
# Option A: Using SCP (recommended)
scp interface-lcd_1.0.0_arm64.deb frederic@192.168.1.92:/tmp/

# Option B: Using PowerShell (if SSH is configured)
scp -o StrictHostKeyChecking=no "interface-lcd_1.0.0_arm64.deb" "frederic@192.168.1.92:/tmp/"
```

### Step 3: Install on Remote System
```bash
ssh frederic@192.168.1.92

# Then on the remote system:
sudo dpkg -i /tmp/interface-lcd_1.0.0_arm64.deb
```

## Verification

### Check installation:
```bash
ssh frederic@192.168.1.92 "dpkg -l | grep interface-lcd"
```

### Run the application:
```bash
ssh frederic@192.168.1.92 "/usr/local/bin/cdplayer --plugin player_champagne.so"
```

### Or with launcher script:
```bash
ssh frederic@192.168.1.92 "/usr/local/bin/cdplayer-launch"
```

## Troubleshooting

### SSH connection refused:
- Verify the IP address: `ping 192.168.1.92`
- Check SSH is running on target: `ssh -v frederic@192.168.1.92`
- Verify user exists: `id frederic` on the target

### Package installation errors:
- Check dependencies: `dpkg -I /tmp/interface-lcd_1.0.0_arm64.deb`
- View missing packages: `dpkg --audit`
- Install dependencies: `sudo apt-get install -f`

### Permission denied:
- Ensure user is in sudoers: `sudo usermod -aG sudo frederic`
- Try without sudo if user is root

## Alternative: Using WSL scp with password

If you prefer automated transfer in WSL:

```bash
wsl bash -c "cd /path/to/Interface_LCD && bash deploy_arm64.sh 100695 frederic@192.168.1.92 1.0.0"
```

## Next Steps After Installation

### Start the application:
```bash
ssh frederic@192.168.1.92
/usr/local/bin/cdplayer-launch
```

### Monitor logs:
```bash
ssh frederic@192.168.1.92 "journalctl -f -u interface-lcd"
```

### Check installed files:
```bash
ssh frederic@192.168.1.92 "dpkg -L interface-lcd"
```

### Uninstall if needed:
```bash
ssh frederic@192.168.1.92 "sudo dpkg -r interface-lcd"
```

## Package Contents

Installed to:
- Executable: `/usr/local/bin/cdplayer`
- Launcher: `/usr/local/bin/cdplayer-launch`
- Plugin: `/usr/local/lib/interface_lcd/plugins/player_champagne.so`
- Resources: `/usr/local/lib/interface_lcd/plugins/player_champagne/ressources/`
- Config: `/etc/interface_lcd/plugins.conf`

## SSH Key Setup (Optional, for password-less login)

To avoid password prompts:

```bash
# On your Windows machine:
ssh-keygen -t ed25519 -f ~/.ssh/interface-lcd-key

# Copy public key to target:
scp ~/.ssh/interface-lcd-key.pub frederic@192.168.1.92:/tmp/

# On the target:
ssh frederic@192.168.1.92
mkdir -p ~/.ssh
cat /tmp/interface-lcd-key.pub >> ~/.ssh/authorized_keys
chmod 600 ~/.ssh/authorized_keys
exit

# Now login without password:
ssh -i ~/.ssh/interface-lcd-key frederic@192.168.1.92
```

## Support

For issues with the application, check:
- [../README.md](README.md) - Project documentation
- [../WSL_ARM64_GUIDE.md](WSL_ARM64_GUIDE.md) - Build guide
- [../build_deb_arm64.sh](build_deb_arm64.sh) - Package build script
