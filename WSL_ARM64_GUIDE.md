# Guide : compilation croisée ARM64 (aarch64) depuis Debian ou WSL

Ce guide compile CDPlat-in3D pour aarch64 sur une Debian x86_64, par exemple sous WSL 2 depuis Windows.

## Prérequis

- Debian 13 (trixie) x86_64, ou WSL 2 avec une distribution Debian
- Un accès réseau (apt, clone de vcpkg et compilation de ses ports)
- Environ 5 Go d'espace disque

## Compilation

Cloner le dépôt **dans le système de fichiers Linux** (`~/dev`), pas sous `/mnt/c` : c'est beaucoup plus rapide.

```bash
git clone https://github.com/Postman78000/CDPlat-in3D ~/dev/CDPlat-in3D
cd ~/dev/CDPlat-in3D
tools/build_arm64_dev.sh
```

Depuis PowerShell :

```powershell
wsl -d Debian -- bash -lc 'cd ~/dev/CDPlat-in3D && tools/build_arm64_dev.sh'
```

Le script, relançable à volonté, fait chaque étape seulement si elle n'est pas déjà faite :

1. Installe les paquets Debian host et arm64 manquants (apt, `sudo` si vous n'êtes pas root).
2. Installe vcpkg dans `~/vcpkg` (`VCPKG_ROOT`), puis miniz, libsodium et json-schema-validator pour arm64 et x64. Ces bibliothèques n'existent sous forme de configs CMake que dans vcpkg.
3. Construit un `cdpack` x64 dans `~/build-host` (`HOST_BUILD_DIR`). La compilation croisée l'exige (`CDP_HOST_CDPACK`) pour fabriquer le pack d'interface.
4. Configure et compile le preset `linux-arm64-release`, sans les tests (ils ne peuvent pas s'exécuter sur l'hôte).

`tools/build_arm64_dev.sh --no-install` n'installe rien et s'arrête si une dépendance manque.

## Résultat

Dans `build/linux-arm64-release/` :

- `cdplayer` : application principale
- `plugins/interface_unifiee.so` et `styles/` : l'interface et ses styles
- `interface.cdpack` : pack d'interface, signé avec la clé de développement
- `usb_probe`, `cd_probe`, `webradio_probe`, `auto_pairing_test` : outils de diagnostic

Vérification : `file build/linux-arm64-release/cdplayer` doit indiquer `ARM aarch64`.

## Paquet officiel signé

Le paquet officiel utilise `tools/build_debian_arm64.sh` puis `build_deb_arm64.sh`. Ils exigent la clé privée de signature : `CDPLAT_IN3D_PACK_KEY` doit désigner son fichier. Le script de ce guide utilise la clé de développement, pour les essais.

## Transfert vers la cible

```bash
scp build/linux-arm64-release/cdplayer user@cible:/home/user/
scp build/linux-arm64-release/plugins/interface_unifiee.so user@cible:/home/user/
```

## Dépannage

- **`Could NOT find SQLite3` (ou WebP, TagLib, FFmpeg, SDL3)** : paquet de développement manquant. Relancer le script sans `--no-install`.
- **`Could not find ... miniz` / `unofficial-sodium`** : dépendances vcpkg absentes. Relancer le script.
- **`IMPORTED_LOCATION not set for imported target "unofficial-sodium::sodium"`** : `-D_VCPKG_INSTALLED_DIR` et `-DVCPKG_TARGET_TRIPLET` n'ont pas été passés à CMake (le script le fait).
- **`libsodium requires ... autoconf autoconf-archive automake libtoolize`** : installer ces paquets avec apt.
- **`set_tests_properties Can not find test`** : configurer avec `-DCDP_BUILD_TESTS=OFF`.

## Voir aussi

- [CMakePresets.json](CMakePresets.json) : preset `linux-arm64-release`
- [cmake/toolchains/debian-arm64.cmake](cmake/toolchains/debian-arm64.cmake) : fichier toolchain
- [tools/build_arm64_dev.sh](tools/build_arm64_dev.sh) : script de ce guide
