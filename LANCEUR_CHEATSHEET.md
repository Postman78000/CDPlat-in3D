# Lanceur SDL2 - Déploiement sur 192.168.1.92

## ✅ DÉPLOIEMENT RÉUSSI

**Date**: April 23, 2026  
**Système**: frederic@192.168.1.92  
**Fichiers déployés**: 2

---

## Fichiers Disponibles sur la Cible

### 1. `~/lanceur` (Recommandé)
- **Type**: Script system-aware
- **Mode**: Détecte automatiquement le contexte (système vs développement)
- **Chemin**: `/home/frederic/lanceur`
- **Permissions**: `rwxrwxr-x`
- **Taille**: 11 KB

**À utiliser pour**:
- Lancer depuis le home directory
- Mode système (utilise `/usr/local/bin/cdplayer`)
- Pas besoin d'être dans le répertoire du projet

### 2. `~/lanceur.sh` (Héritage)
- **Type**: Script développement original
- **Mode**: Cherche les fichiers dans `./build/`
- **Chemin**: `/home/frederic/lanceur.sh`
- **Permissions**: `rwxrwxr-x`
- **Taille**: 10 KB

**À utiliser pour**:
- Mode développement (si build/ accessible)
- Référence pour l'implémentation originale

---

## Utilisation du Lanceur

### Depuis la Cible (via SSH)

```bash
# Afficher l'aide
ssh frederic@192.168.1.92 '~/lanceur --help'

# SDL2 mode (défaut: framebuffer)
ssh frederic@192.168.1.92 '~/lanceur --interface sdl2'

# SDL2 fullscreen
ssh frederic@192.168.1.92 '~/lanceur --interface sdl2 --fullscreen'

# SDL2 avec FPS debug
ssh frederic@192.168.1.92 '~/lanceur --interface sdl2 --debug-fps'

# SDL2 verbeux
ssh frederic@192.168.1.92 '~/lanceur --interface sdl2 --verbose'

# Lister les plugins disponibles
ssh frederic@192.168.1.92 '~/lanceur --list'

# Mode souris au lieu de touchscreen
ssh frederic@192.168.1.92 '~/lanceur --mouse'

# Combinaisons d'options
ssh frederic@192.168.1.92 '~/lanceur --interface sdl2 --fullscreen --debug-fps --verbose'
```

### Depuis la Cible (Local - SSH Terminal)

```bash
# Depuis le terminal de la cible (après SSH)
~/lanceur --interface sdl2

# Avec options
~/lanceur --interface sdl2 --fullscreen

# Verbose mode
~/lanceur --verbose --interface sdl2
```

---

## Commandes Rapides

### SDL2 en Plein Écran (Raccourci)
```bash
ssh frederic@192.168.1.92 '~/lanceur --interface sdl2 --fullscreen'
```

### SDL2 avec Monitoring FPS
```bash
ssh frederic@192.168.1.92 '~/lanceur --interface sdl2 --debug-fps --verbose'
```

### Mode Framebuffer (Défaut Original)
```bash
ssh frederic@192.168.1.92 '~/lanceur'
```

### Mode Développement (si applicable)
```bash
ssh frederic@192.168.1.92 '~/lanceur.sh'
```

---

## Options Disponibles

### Interface / Display Backend
- `--interface framebuffer` - Mode framebuffer (défaut)
- `--interface sdl2` - Mode SDL2 avec OpenGL ES 2.0

### Mode SDL2 (optionnel)
- `--fullscreen` - Démarrer en plein écran (bascule avec F)
- `--debug-fps` - Afficher le compteur FPS (stderr)

### Entrée / Input
- `--mouse` - Mode souris exclusif (défaut: touchscreen)
- `--touchscreen PATH` - Chemin du device touchscreen

### Autres
- `--device PATH` - Device CD-ROM personnalisé (défaut: /dev/cdrom)
- `--verbose` - Afficher la sortie en console (pas de log file)
- `--help` - Afficher l'aide
- `--list` - Lister les plugins disponibles

---

## Configuration Détectée

Le `~/lanceur` (system-aware) détecte automatiquement:

```
Mode: system
Exécutable: /usr/local/bin/cdplayer
Backend: framebuffer (défaut) ou sdl2
Plugins: /usr/local/lib/interface_lcd/plugins/
```

### Affichage au Lancement
```
Mode: system
Démarrage de l'interface LCD...

Configuration:
  Exécutable   : /usr/local/bin/cdplayer
  Appareil     : /dev/cdrom
  Mode entrée  : TOUCHSCREEN (défaut)
  Backend      : sdl2
  Mode SDL2    : FULLSCREEN
  Mode SDL2    : FPS DEBUG ENABLED
```

---

## Contrôles Clavier (SDL2)

Quand SDL2 est en mode fenêtré/fullscreen:

| Touche | Action |
|--------|--------|
| **F** | Basculer fullscreen/fenêtré |
| **ESC** | Quitter l'application |
| **Q** | Quitter l'application |

---

## Vérifications Rapides

### Vérifier Installation
```bash
ssh frederic@192.168.1.92 'dpkg -l | grep interface-lcd'
```

### Vérifier Binaire
```bash
ssh frederic@192.168.1.92 'which cdplayer && file /usr/local/bin/cdplayer'
```

### Vérifier Lanceur
```bash
ssh frederic@192.168.1.92 'ls -lh ~/lanceur ~/lanceur.sh'
```

### Test Aide
```bash
ssh frederic@192.168.1.92 '~/lanceur --help'
```

---

## Fichiers Locaux Associés

Dans le répertoire de développement (Windows):

```
interface-lcd_1.0.2_arm64.deb      (paquet déployé)
lanceur.sh                         (original)
lanceur-system.sh                  (system-aware, renommé à ~/lanceur)
deploy_v1.0.2.sh                   (script de déploiement)
RELEASE_NOTES_v1.0.2.md            (notes de version)
SDL2_DEPLOYMENT_REPORT.md          (rapport précédent)
DEPLOYMENT_GUIDE_v1.0.1.md         (guide déploiement v1.0.1)
```

---

## Logs et Debugging

### Mode Verbeux (Affiche les Logs)
```bash
ssh frederic@192.168.1.92 '~/lanceur --interface sdl2 --verbose'
```

### FPS Debug
```bash
ssh frederic@192.168.1.92 '~/lanceur --interface sdl2 --debug-fps'
```

Les logs FPS s'affichent sur stderr:
```
[SDL2 Backend] FPS: 59
[SDL2 Backend] FPS: 60
[SDL2 Backend] FPS: 58
```

---

## Fichiers Système sur la Cible

Après déploiement du paquet v1.0.2:

```
/usr/local/bin/cdplayer                      (executable, ARM64)
/usr/local/lib/interface_lcd/plugins/
└── player_champagne.so                      (plugin, ARM64)
└── player_champagne/
    ├── ressources/                          (images, fonts, configs)
    └── ressources.bin                       (ressources bundlées)
```

---

## Dépannage

### Lanceur ne fonctionne pas
```bash
# Vérifier que cdplayer existe
ssh frederic@192.168.1.92 'which cdplayer'

# Vérifier les permissions du lanceur
ssh frederic@192.168.1.92 'ls -lh ~/lanceur'

# Essayer directement cdplayer
ssh frederic@192.168.1.92 '/usr/local/bin/cdplayer --interface sdl2'
```

### Pas d'affichage SDL2
```bash
# Vérifier SDL2 est installé
ssh frederic@192.168.1.92 'dpkg -l | grep libsdl2'

# Vérifier GLES2 est installé
ssh frederic@192.168.1.92 'dpkg -l | grep libgles2'
```

### Processus bloqué
```bash
# Arrêter l'application
ssh frederic@192.168.1.92 'pkill -9 cdplayer'
```

---

## Résumé

| Élément | Status | Location |
|--------|--------|----------|
| **Lanceur SDL2** | ✅ | ~/lanceur |
| **Lanceur Original** | ✅ | ~/lanceur.sh |
| **Binaire** | ✅ | /usr/local/bin/cdplayer |
| **Plugin** | ✅ | /usr/local/lib/interface_lcd/plugins/ |
| **Configuration** | ✅ | /etc/interface_lcd/ |

**Prêt pour utilisation complète!** 🚀

---

**Généré**: April 23, 2026  
**System**: Interface_LCD v1.0.2  
**Target**: frederic@192.168.1.92
