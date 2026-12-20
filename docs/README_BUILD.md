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
  La roue crantée, à côté de Marche, ouvre le choix ; il est enregistré dans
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

## Raspberry Pi OS 32 bits, dont Pi Zero W (armhf ARMv6)

Le Pi Zero W (BCM2835) est ARMv6 avec VFP. Un armhf Debian standard est ARMv7 (Thumb-2) : un
binaire ou une bibliothèque de ce paquet y lève « Instruction illégale ». Raspberry Pi OS 32 bits
repose sur Raspbian, recompilé pour ARMv6 (`-march=armv6+fp`, hard-float).

**Choix : chroot Raspberry Pi OS sous QEMU utilisateur**, depuis un Debian 64 bits ou WSL, et non
compilation croisée avec sysroot. Raisons :

- Le compilateur croisé Debian (`arm-linux-gnueabihf-gcc`) est réglé pour ARMv7 et fournit lui-même
  `crt*.o` et `libgcc.a` en Thumb-2, liés dans tout exécutable : `-march=armv6` sur la ligne de
  commande ne suffit pas, il faudrait un sysroot *et* un compilateur croisé ARMv6 (clang avec lld,
  ou gcc de Raspberry Pi), le tout à maintenir.
- Dans le chroot, compilateur, libc, libgcc, en-têtes et bibliothèques sont ceux de la cible, aux
  mêmes versions que l'image installée : les dépendances calculées (§ suivant) sont exactes.
- Les bibliothèques statiques de vcpkg (miniz, libsodium, json-schema-validator) se compilent
  nativement, avec le triplet dédié `vcpkg-triplets/armv6-linux.cmake`.
- Coût : QEMU rend la compilation plusieurs fois plus lente (environ 40 minutes pour le projet,
  plus l'installation de vcpkg, avec 12 cœurs). Le système extrait occupe 3 Go.

Le système de fichiers vient de l'image officielle Raspberry Pi OS Lite 32 bits, dont le SHA-256
est contrôlé (`PIOS_IMAGE_URL` en fixe la date) ; ses dépôts, clés et signatures sont ceux de
l'image, rien n'est désactivé.

Prérequis sur l'hôte : `sudo apt-get install qemu-user-static qemu-user-binfmt xz-utils rsync
fdisk`. Sous WSL (sans systemd), `setup` enregistre `qemu-arm` dans binfmt_misc ; à refaire après
chaque redémarrage de WSL (la commande `run` le refait seule).

```bash
tools/pios_armhf.sh setup           # une fois : image, paquets de compilation, vcpkg armv6-linux
CDPLAT_IN3D_PACK_KEY=<clé privée officielle> ./build_deb_armhf.sh 4.2.0
```

Le dépôt est monté dans le chroot en `/work` ; la compilation écrit dans `build/linux-armv6-release/`
(propriétaire root) et le paquet `cdplat-in3d_<version>_armhf.deb` à la racine du dépôt. La clé
privée est montée en lecture seule dans le chroot le temps de la commande, jamais copiée.
`build_deb_armhf.sh` refuse tout objet qui ne soit pas ARMv6 (`readelf -A`, `Tag_CPU_arch: v6`).

Contrôle à la main :

```bash
readelf -A build/linux-armv6-release/cdplayer | grep -E 'CPU_arch|FP_arch|THUMB'
# Tag_CPU_arch: v6   Tag_FP_arch: VFPv2   Tag_THUMB_ISA_use: Thumb-1
QEMU_CPU=arm1176 tools/pios_armhf.sh run /work/build/linux-armv6-release/cdplayer --help
```

`QEMU_CPU=arm1176` émule le cœur du Pi Zero : une instruction ARMv7 y échoue immédiatement.

ARMv6 n'a pas d'instruction atomique 64 bits : le CMake le détecte et lie `libatomic` (paquet
`libatomic1`, ajouté seul aux dépendances). Rien ne change pour amd64, arm64 et ARMv7.

**Essais faits** : binaires et plugin `Tag_CPU_arch: v6`, `Thumb-1`, `VFPv2` ; `cdplayer --help`
sous `QEMU_CPU=arm1176` ; dépendances vérifiées dans le chroot ; rattrapage de première installation
essayé sur arm64 (Debian 13 sous QEMU, 15 bibliothèques installées) et sur armhf (cas « tout est
présent »). **Pas encore essayé** sur une vraie carte ARMv6.

**Ce qui n'est pas établi** : la fluidité sur Pi Zero W (un cœur à 1 GHz, 512 Mo) n'a pas été
mesurée ; QEMU ne donne aucune indication de performance. Voir le ticket « version économe Pi Zero ».

### Autre armhf (ARMv7, Orange Pi PC) : compilation croisée

Avec les dépendances `:armhf` installées (non essayé à ce jour), pour des cartes ARMv7 seulement :

```bash
cmake --preset linux-armhf-release
cmake --build --preset linux-armhf-release
./build_deb.sh 4.2.0 build/linux-armhf-release
```

## Dépendances du paquet et première installation

### Dépendances calculées

`build_deb.sh` n'écrit plus les `Depends` à la main : `dpkg-shlibdeps` les déduit des bibliothèques
liées (NEEDED) par `cdplayer`, les sondes, `interface_unifiee.so` et les bibliothèques embarquées,
avec le paquet et la version minimale de chaque bibliothèque **sur la machine de compilation**.
Elle doit donc porter les bibliothèques de la cible : paquets `-dev` de l'architecture visée
(amd64, arm64) ou chroot Raspberry Pi OS (armhf). Ajoutés à la main : `debconf` seulement.

Contrôle indépendant, à lancer sur une machine qui porte ces bibliothèques :

```bash
tools/verifier_dependances.sh cdplat-in3d_4.2.0_arm64.deb
tools/pios_armhf.sh run /work/tools/verifier_dependances.sh /work/cdplat-in3d_4.2.0_armhf.deb
```

Il relit les NEEDED de chaque binaire du `.deb`, trouve le paquet qui fournit chaque bibliothèque
(`dpkg -S`) et vérifie qu'il figure dans `Depends` ou parmi ses dépendances. Il ne voit pas ce que
le programme ouvre à l'exécution (`dlopen`) : SDL3 charge EGL et GLES elle-même, sans dépendance
(le pilote propriétaire de l'Orange Pi 4 Pro ne doit pas être masqué).

Avec `apt install ./cdplat-in3d_<version>_<arch>.deb` (ou `apt install` depuis un dépôt), apt
installe donc toutes les bibliothèques avant le paquet, sans question.

### Première installation silencieuse (`dpkg -i`, image ISO)

`dpkg -i` ne résout aucune dépendance : il refuse de configurer le paquet si elles manquent. Les
constructeurs d'image et les installations à la main le contournent (`dpkg -i --force-depends`,
ou paquet décompressé sans apt) ; le paquet embarque alors son propre rattrapage :

- le `postinst` ne touche jamais à apt (dpkg tient son verrou) : il pose le marqueur
  `/var/lib/cdplat-in3d/premiere-installation-a-faire` et, si systemd tourne, lance l'unité sans
  l'attendre ;
- `cdplat-in3d-premiere-installation.service` (activée par le paquet, conditionnée au marqueur,
  après `network-online.target`) exécute `/usr/lib/cdplat-in3d/premiere-installation` ;
- le script compare `Depends` à l'état de dpkg. Si tout est présent, il retire le marqueur et ne
  change rien. Sinon : `apt-get update` (jusqu'à 6 essais), puis `apt-get -f install --no-install-recommends`
  (répare le paquet en installant ses dépendances), sans fenêtre ni question (`DEBIAN_FRONTEND=noninteractive`, attente
  du verrou jusqu'à 15 minutes) ;
- journal : `/var/log/cdplat-in3d-install.log` ; sans réseau, le marqueur reste, l'unité réessaie
  toutes les 5 minutes (6 fois par heure au plus) puis au démarrage suivant.

`/usr/lib/cdplat-in3d/premiere-installation --verifier` liste les dépendances absentes sans rien
installer.

### Construire l'image ISO

1. Cas simple : dans le chroot de l'image, `apt-get install -y ./cdplat-in3d_<version>_armhf.deb`
   (réseau et dépôts Raspberry Pi OS disponibles) installe tout ; rien de plus à faire.
2. Image construite sans réseau, ou paquet posé par `dpkg -i --force-depends` : le `postinst` pose
   le marqueur, l'unité est déjà activée par le paquet. Au **premier démarrage avec réseau**
   (Wi-Fi configuré dans l'image, par exemple), les bibliothèques s'installent seules ; vérifier
   `/var/log/cdplat-in3d-install.log`.
3. Pour imposer l'installation au premier démarrage même si rien n'a été détecté :
   `touch /var/lib/cdplat-in3d/premiere-installation-a-faire` dans l'image.
4. Avant de graver : ne pas laisser dans l'image `/var/lib/apt/lists` vide si l'on compte sur
   cette voie (le script fait `apt-get update`, mais il lui faut du réseau) ; préférer le cas 1.

## Compilation croisée arm64 (WSL Debian)

```bash
./tools/setup_wsl_cross_compile.sh
cmake --preset linux-arm64-release
cmake --build --preset linux-arm64-release
./build_deb_arm64.sh 4.2.0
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
