# Guide WSL Cross-Compilation ARM64

## Vue d'ensemble

Ce guide explique comment compiler Interface_LCD pour ARM64 using WSL (Windows Subsystem for Linux) depuis Windows.

## Prérequis

- Windows 10 ou 11 avec WSL2 installé
- Distribution Debian configurée dans WSL
- Projet Interface_LCD cloné

## Configuration initiale (une seule fois)

Le script de setup est déjà exécuté. Pour reconvertir (si besoin):

```powershell
wsl --distribution Debian --user root bash -c "cd /mnt/c/Users/Frederic/Developpements/projets_gcc/Interface_LCD && bash tools/setup_wsl_cross_compile.sh"
```

Cela installe tous les outils et bibliothèques ARM64 nécessaires dans Debian.

## Compilation rapide

### Option 1 : Utiliser le script PowerShell (recommandé)

Depuis PowerShell dans le répertoire du projet:

```powershell
# Configuration initiale
.\build_wsl_arm64.ps1 configure

# Compiler
.\build_wsl_arm64.ps1 build

# Nettoyer
.\build_wsl_arm64.ps1 clean

# Recompiler complètement
.\build_wsl_arm64.ps1 rebuild

# Ouvrir un shell WSL
.\build_wsl_arm64.ps1 shell
```

### Option 2 : Commandes directes dans PowerShell

```powershell
# Configuration
wsl bash -c "cd /mnt/c/Users/Frederic/Developpements/projets_gcc/Interface_LCD && cmake -S . -B build-arm64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/debian-arm64.cmake"

# Compilation
wsl bash -c "cd /mnt/c/Users/Frederic/Developpements/projets_gcc/Interface_LCD && cmake --build build-arm64"
```

### Option 3 : Depuis WSL directement

```bash
cd /mnt/c/Users/Frederic/Developpements/projets_gcc/Interface_LCD
cmake -S . -B build-arm64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/debian-arm64.cmake
cmake --build build-arm64
```

## Fichiers générés

Les binaires compilés se trouvent dans `build-arm64/`:

- `build-arm64/cdplayer` - Application principale (ARM64)
- `build-arm64/plugins/player_champagne.so` - Plugin interface (ARM64)
- `build-arm64/plugin_harness` - Test harness (ARM64)
- `build-arm64/auto_pairing_test` - Test Bluetooth (ARM64)

## Transfert vers cible ARM64

Une fois compilé, vous pouvez copier les binaires vers votre cible ARM64 (Raspberry Pi, Rock5, etc.):

```bash
# Copier les fichiers compilés
scp build-arm64/cdplayer user@target:/home/user/
scp build-arm64/plugins/player_champagne.so user@target:/home/user/

# Sur la cible
chmod +x cdplayer
./cdplayer --plugin player_champagne.so
```

## Dépannage

### Erreur : "aarch64-linux-gnu-g++-not-found"

Les compilateurs cross-compilation ne sont pas installés. Réexécutez le setup:

```powershell
wsl --distribution Debian --user root bash -c "cd /mnt/c/Users/Frederic/Developpements/projets_gcc/Interface_LCD && bash tools/setup_wsl_cross_compile.sh"
```

### Erreur : "Ninja not found"

Ninja n'est pas installé dans WSL:

```bash
sudo apt-get update && sudo apt-get install -y ninja-build
```

### Erreur lors du linkage de bibliothèques ARM64

Les dépendances ARM64 ne sont pas installées:

```bash
sudo dpkg --add-architecture arm64
sudo apt-get update
sudo apt-get install -y libpng-dev:arm64 libjpeg-dev:arm64 libasound2-dev:arm64 libssl-dev:arm64
```

## Configuration avancée

### Modifier les options de compilation

Éditez le CMakeLists.txt ou passez des options à CMake:

```bash
cmake -S . -B build-arm64 \
  -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/debian-arm64.cmake \
  -DENABLE_DEBUG=OFF \
  -DCMAKE_BUILD_TYPE=Release
```

### Utiliser make au lieu de Ninja

```bash
cmake -S . -B build-arm64 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/debian-arm64.cmake
cmake --build build-arm64 -- -j$(nproc)
```

## Archéologie des chemins

Le projet Interface_LCD est disponible sur la cible ARM64 à:
- `/usr/local/bin/cdplayer`
- `/usr/local/lib/interface_lcd/plugins/`

Les binaires compilés via WSL peuvent être déployés sur cette cible pour test/développement.

## Voir aussi

- [CMakeLists.txt](CMakeLists.txt) - Configuration de compilation
- [cmake/toolchains/debian-arm64.cmake](cmake/toolchains/debian-arm64.cmake) - Fichier toolchain
- [tools/setup_wsl_cross_compile.sh](tools/setup_wsl_cross_compile.sh) - Script de setup
