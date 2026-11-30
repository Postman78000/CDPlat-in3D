# Deployment Guide - Manual ARM64 Package Deployment

## Quick Deployment

### Step 1: Package Ready
✅ Package created: `cdplat-in3d_1.0.0_arm64.deb` (3.8M)

### Step 2: Transfer to Target
Open your terminal on Windows and run:

```bash
# Option A: Using SCP (recommended)
scp cdplat-in3d_1.0.0_arm64.deb frederic@192.168.1.92:/tmp/

# Option B: Using PowerShell (if SSH is configured)
scp -o StrictHostKeyChecking=no "cdplat-in3d_1.0.0_arm64.deb" "frederic@192.168.1.92:/tmp/"
```

### Step 3: Install on Remote System
```bash
ssh frederic@192.168.1.92

# Then on the remote system:
sudo dpkg -i /tmp/cdplat-in3d_1.0.0_arm64.deb
```

## Verification

### Check installation:
```bash
ssh frederic@192.168.1.92 "dpkg -l | grep cdplat-in3d"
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
- Check dependencies: `dpkg -I /tmp/cdplat-in3d_1.0.0_arm64.deb`
- View missing packages: `dpkg --audit`
- Install dependencies: `sudo apt-get install -f`

### Permission denied:
- Ensure user is in sudoers: `sudo usermod -aG sudo frederic`
- Try without sudo if user is root

## Alternative: Using WSL scp with password

If you prefer automated transfer in WSL:

```bash
wsl bash -c "cd /path/to/CDPlat-in3D && bash deploy_arm64.sh 100695 frederic@192.168.1.92 1.0.0"
```

## Next Steps After Installation

### Start the application:
```bash
ssh frederic@192.168.1.92
/usr/local/bin/cdplayer-launch
```

### Monitor logs:
```bash
ssh frederic@192.168.1.92 "journalctl -f -u cdplat-in3d"
```

### Check installed files:
```bash
ssh frederic@192.168.1.92 "dpkg -L cdplat-in3d"
```

### Uninstall if needed:
```bash
ssh frederic@192.168.1.92 "sudo dpkg -r cdplat-in3d"
```

## Package Contents

Installed to:
- Executable: `/usr/local/bin/cdplayer`
- Launcher: `/usr/local/bin/cdplayer-launch`
- Plugin: `/usr/local/lib/cdplat-in3d/plugins/player_champagne.so`
- Resources: `/usr/local/lib/cdplat-in3d/plugins/player_champagne/ressources/`
- Config: `/etc/cdplat-in3d/plugins.conf`

## SSH Key Setup (Optional, for password-less login)

To avoid password prompts:

```bash
# On your Windows machine:
ssh-keygen -t ed25519 -f ~/.ssh/cdplat-in3d-key

# Copy public key to target:
scp ~/.ssh/cdplat-in3d-key.pub frederic@192.168.1.92:/tmp/

# On the target:
ssh frederic@192.168.1.92
mkdir -p ~/.ssh
cat /tmp/cdplat-in3d-key.pub >> ~/.ssh/authorized_keys
chmod 600 ~/.ssh/authorized_keys
exit

# Now login without password:
ssh -i ~/.ssh/cdplat-in3d-key frederic@192.168.1.92
```

## Support

For issues with the application, check:
- [../README.md](README.md) - Project documentation
- [../WSL_ARM64_GUIDE.md](WSL_ARM64_GUIDE.md) - Build guide
- [../build_deb_arm64.sh](build_deb_arm64.sh) - Package build script
