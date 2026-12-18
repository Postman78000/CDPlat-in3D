# Construire CDPlat-in3D

Un seul code source ; les différences entre systèmes sont choisies à la
compilation (macros `CDP_*`, voir `core/platform.h`).

## Debian 13 / Raspberry Pi OS 64 bits (natif)

```bash
./install_dependencies.sh
cmake --preset linux-release
cmake --build --preset linux-release
./build/linux-release/cdplayer --fullscreen
```

Tests : `cmake --preset linux-debug && cmake --build --preset linux-debug && ctest --preset linux-debug`.
Recherche de fuites : presets `linux-asan`.

### Machine déjà équipée pour la compilation croisée arm64
Quand les paquets `-dev:arm64` sont installés, deux conflits Debian empêchent
`install_dependencies.sh` d'aboutir :
- `libcdio-dev` (et paranoia) amd64 **désinstallerait** les versions arm64.
  Installer à la place `libcdio19t64 libcdio-cdda2t64 libcdio-paranoia2t64` :
  les en-têtes des paquets arm64 servent aux deux architectures.
- `libpsl-dev` échoue sur une page de manuel différente selon l'architecture :
  ajouter à `apt-get`
  `-o Dpkg::Options::=--path-exclude=/usr/share/man/man3/libpsl.3.gz`.

Toujours ajouter `--no-remove`.

## Tuner de web radios

Construit par défaut (`-DCDP_BUILD_RADIO=OFF` pour s'en passer).
Description : [CDC_tuner_webradio_3D.md](CDC_tuner_webradio_3D.md).

- Debian : `sudo apt-get install libavformat-dev libavcodec-dev libavutil-dev
  libswresample-dev`. En compilation croisée, il faut les paquets de
  l'architecture cible.
- Windows : FFmpeg est compilé par le port de surcharge `vcpkg-overlay/ffmpeg`,
  **sans aucun décodeur AAC** (vérifié par le test `test_codecs_fournis`).
- AAC : décodé par le système (Media Foundation) ou par une bibliothèque
  installée par l'utilisateur ; aucune n'est fournie.
- Diagnostic : `webradio_probe --decodeurs --reseau`, puis
  `webradio_probe --pays FR --ecouter 1`.

## Lecteur USB

Construit par défaut (`-DCDP_BUILD_USB=OFF` pour s'en passer). Il demande les
mêmes bibliothèques FFmpeg que le tuner, plus TagLib 2.x et SQLite. Suivi :
[REALISATION_USB.md](REALISATION_USB.md).

- Debian : `sudo apt-get install libtag1-dev libsqlite3-dev libudev-dev`. Sans droits
  d'administrateur, extraire `libtag-dev` avec `apt-get download` et `dpkg -x`,
  puis `-DCDP_TAGLIB_ROOT=<dossier>` (comme `CDP_FFMPEG_ROOT`).
- Windows : `taglib` et `sqlite3` viennent de vcpkg.
- Essai : `usb_probe --scan <dossier> [--detail] [--base index.db]` ; `usb_probe --cles
  [--surveiller 60]` pour les clés USB et les clés virtuelles.

## Interface

Une seule interface, à styles, sur Windows, Linux, Raspberry Pi et Android (sans
lecteur de CD). Cahier des charges :
[Interface unifiée à styles](Cahier%20des%20charges%20%E2%80%94%20Interface%20unifi%C3%A9e%20%C3%A0%20styles.md).

- **Styles** : un dossier par style dans `styles/`, copié à côté de l'exécutable.
  Un appui long hors de toute touche ouvre le choix ; il est enregistré dans
  `style.txt` du dossier d'état. `CDPLAT_IN3D_STYLE_DIR` en impose un.
- **Carrousel des pochettes** : en 3D ; `CDPLAT_IN3D_CARROUSEL=plat` le désactive.
- **Raspberry Pi sans session graphique** : `CDPLAT_IN3D_OUTPUT=framebuffer`.

Debian : `sudo apt-get install libgles-dev libegl-dev libsdl3-dev libwebp-dev`.
Si `libsdl3-dev` n'existe pas sur la distribution, SDL 3.2.10 est téléchargée et
compilée par CMake, puis livrée dans le paquet. Il faut alors, **avant** la
configuration, les en-têtes des affichages voulus (`libdrm-dev`, `libgbm-dev`
pour DRM/KMS, `libwayland-dev`, `wayland-protocols`, `libxkbcommon-dev` pour
Wayland, `libudev-dev` pour les entrées) : un affichage dont les en-têtes
manquent est silencieusement absent. Vérifier dans la sortie de configuration
que `kmsdrm` et `wayland` sont activés.

Compilation croisée : installer les mêmes paquets pour l'architecture cible
(`libsdl3-dev:arm64` ou `:armhf`).

Windows : SDL3 et ANGLE viennent de vcpkg (la première configuration compile
ANGLE, environ 8 minutes). earcut, stb et la police sont dans `third_party/`.

### Textes et réglages partagés (pack `interface.cdpack`)

Les textes, les raccourcis clavier, les durées et la description des appareils
viennent du dossier `ui/`, emballé par l'outil `cdpack` en `interface.cdpack` et
`interface.cdpack.sha256`, installés à côté de l'exécutable (Windows) ou dans
`share/cdplat-in3d/` (Linux). Guide : [ui/LISEZMOI.md](../ui/LISEZMOI.md).

- **Clés de signature** : `-DCDP_UI_PACK_KEY=developpement` (défaut) produit une clé dans le dossier de
  build ; `officielle` exige `keys/interface_pack_officielle.pub` (commitée) et la variable
  `CDPLAT_IN3D_PACK_KEY` (chemin de la clé privée, jamais dans le dépôt). Paire : `cdpack keygen -o <préfixe>`.
- **Langue** : `--lang fr|en`, `CDPLAT_IN3D_LANG`, réglage d'installation, langue du système.
- **Tests** : `test_ui_*` (pack, signature, rechargement, textes). Traçabilité :
  `python tools/gen_traceability.py --profile ui`.

## Service sans session graphique

Le service `cdplat-in3d-kms.service` est fourni mais non activé ; ses prérequis
sont en tête du fichier.

## Compilation croisée armhf (Orange Pi PC)

Avec les dépendances `:armhf` installées (non essayé à ce jour) :

```bash
cmake --preset linux-armhf-release
cmake --build --preset linux-armhf-release
./build_deb.sh 4.0.1 build/linux-armhf-release
```

## Compilation croisée arm64 (WSL Debian)

```bash
./tools/setup_wsl_cross_compile.sh
cmake --preset linux-arm64-release
cmake --build --preset linux-arm64-release
./build_deb_arm64.sh 4.0.1
```

Pour exécuter les tests avec qemu, ajouter à la configuration
`-DCMAKE_CROSSCOMPILING_EMULATOR=/usr/bin/qemu-aarch64`.

## Windows 10 / 11 (MSVC)

Prérequis : Visual Studio ou Build Tools 2022 avec la charge « Développement
Desktop en C++ » (CMake, Ninja et vcpkg inclus).

Depuis un « Developer PowerShell for VS 2022 » :

```powershell
$env:VCPKG_ROOT = "$env:VSINSTALLDIR\VC\vcpkg"
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
cd build\windows-msvc-release
cpack -G ZIP          # cdplat-in3d-<version>-win64.zip
```

La première configuration compile les dépendances vcpkg (plusieurs minutes).
Pour déboguer : presets `windows-msvc-debug` puis
`ctest --preset windows-msvc-debug`.

L'exécutable et le plugin doivent venir du même build : des objets `std::` et
le runtime C++ dynamique traversent la frontière entre eux.

## Setup Windows et publication

Prérequis en plus : NSIS (`winget install --id NSIS.NSIS --exact`) et, pour
publier, GitHub CLI connecté (`gh auth login`). PowerShell 7.

```powershell
.\publish_windows.ps1                         # setup.exe, zip et empreintes dans dist\<version>
.\publish_windows.ps1 -Publish -PreRelease    # et publication dans les releases GitHub
```

- La version vient de `project(... VERSION x.y.z)` dans `CMakeLists.txt`. Avec
  `-Publish`, si elle est déjà publiée ou dépassée, le script passe au correctif
  suivant, met à jour `CMakeLists.txt` et `vcpkg.json`, puis commite et pousse.
  `-Version` et `-Replace` désactivent cette incrémentation.
- `-Publish` exige un arbre propre et un commit poussé ; la release indique ce commit.
- Une release existante n'est modifiée qu'avec `-Replace`.
- La publication ne modifie, dans `README.md` sur la branche par défaut, que la
  section située entre les repères `version:debut` et `version:fin`.
- `-ReleasesRepo` choisit un autre dépôt ; `-CreateRepo` le crée, toujours privé.
  Avant de rendre un dépôt public, traiter la licence GPL de FFTW.
- `-PerUser` produit un setup d'essai sans droits administrateur.
- Le setup n'est pas signé, mais le pack d'interface l'est : le script exige `keys\interface_pack_officielle.pub`
  et la variable `CDPLAT_IN3D_PACK_KEY` (clé privée officielle) avant de compiler, puis vérifie la signature du pack livré.

## Utilisation

| Option | Effet |
|---|---|
| `--device <chemin>` | Lecteur CD (`/dev/sr0`, `E:`) ; détecté par défaut |
| `--fullscreen` | Plein écran |
| `--source <cd\|radio\|usb>` | Appareil affiché au démarrage |
| `--lang <fr\|en>` | Langue |
| `--screenshot <fichier>` | Capture de l'interface, puis arrêt |
| `--plugin <chemin>` | Autre plugin d'interface |
| `--verbose` | Journal détaillé |

Les raccourcis clavier sont dans `ui/commun/clavier.json`.

Base de données (CD, bibliothèque USB, web radios, pochettes) : `~/.local/share/cdplat-in3d/cdplat.db` (Linux),
`%LOCALAPPDATA%\CDPlat-in3D\data\cdplat.db` (Windows). Elle survit à la désinstallation ; pour
la supprimer volontairement, fermer le programme et effacer ce dossier `data`.
Journal et cache : `~/.cache/cdplat-in3d/` (Linux),
`%LOCALAPPDATA%\CDPlat-in3D\cache\` (Windows).

Variables d'environnement : `CDPLAT_IN3D_ALSA_DEVICE` (sortie ALSA),
`CDPLAT_IN3D_USER_AGENT` (identifiant envoyé à MusicBrainz, par exemple pour
y ajouter un contact).

## Diagnostic du lecteur CD

`cd_probe [périphérique] [--musicbrainz]` affiche la table des matières et le
Disc ID, lit quelques secteurs et vérifie l'ordre des octets. Lecture seule,
sans son. Sous Windows, si l'ouverture échoue avec l'erreur 5 (accès refusé),
essayer depuis un terminal administrateur pour savoir s'il s'agit d'un droit
d'accès.

## Windows : fonctions indisponibles
Bluetooth et télécommande infrarouge (l'interface le signale), serveur SPP.
