# Compilation croisée ARM64 sous WSL : résumé

Procédure complète et dépannage : [WSL_ARM64_GUIDE.md](WSL_ARM64_GUIDE.md).

## En bref

Depuis une Debian x86_64 (WSL 2 par exemple), avec le dépôt cloné dans le système de fichiers Linux :

```bash
tools/build_arm64_dev.sh
```

Depuis PowerShell :

```powershell
wsl -d Debian -- bash -lc 'cd ~/dev/CDPlat-in3D && tools/build_arm64_dev.sh'
```

Le script installe ce qui manque (paquets Debian arm64, vcpkg, `cdpack` hôte), puis compile le preset `linux-arm64-release` avec la clé de développement.

## Binaires produits

Dans `build/linux-arm64-release/` :

| Fichier | Rôle |
|---------|------|
| `cdplayer` | application principale |
| `plugins/player_champagne_gles.so` | interface 3D OpenGL ES |
| `interface.cdpack` | pack d'interface (clé de développement) |
| `usb_probe`, `cd_probe`, `webradio_probe`, `auto_pairing_test` | outils de diagnostic |

Ces binaires ne s'exécutent que sur la cible ARM64 (Raspberry Pi, Rock5, etc.), pas sous Windows ni sous WSL x86_64.

## Déploiement

```bash
scp build/linux-arm64-release/cdplayer user@cible:/home/user/
scp build/linux-arm64-release/plugins/player_champagne_gles.so user@cible:/home/user/
```

Le paquet officiel signé suit une autre procédure (`tools/build_debian_arm64.sh`, clé privée requise) : voir le guide.
