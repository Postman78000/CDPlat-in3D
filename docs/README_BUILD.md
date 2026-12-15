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

Sans `libwebkit2gtk-4.1-dev` et `libgtk-3-dev`, tout se construit sauf
l'interface web (message « Interface WebView : non construite »).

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

## Lecteur USB (en cours de développement)

Construit par défaut (`-DCDP_BUILD_USB=OFF` pour s'en passer). Il demande les
mêmes bibliothèques FFmpeg que le tuner, plus TagLib 2.x et SQLite. Aux jalons J1
à J3, il n'existe que le moteur audio, la bibliothèque (scan, métadonnées, base,
file de lecture) et l'outil `usb_probe`, qui n'est pas joint aux paquets. Suivi :
[REALISATION_USB.md](REALISATION_USB.md).

- Debian : `sudo apt-get install libtag1-dev libsqlite3-dev libudev-dev`. Sans droits
  d'administrateur, extraire `libtag-dev` avec `apt-get download` et `dpkg -x`,
  puis `-DCDP_TAGLIB_ROOT=<dossier>` (comme `CDP_FFMPEG_ROOT`).
- Windows : `taglib` et `sqlite3` viennent de vcpkg.
- Essai : `usb_probe --scan <dossier> [--detail] [--base index.db]` ; `usb_probe --cles
  [--surveiller 60]` pour les clés USB et les clés virtuelles.

## Interface 3D (OpenGL ES)

Construite par défaut (`-DCDP_BUILD_GLES_PLUGIN=OFF` pour s'en passer).
Description : [CDC_migration_interface_3D.md](CDC_migration_interface_3D.md),
état : [REALISATION_3D.md](REALISATION_3D.md).

Debian : `sudo apt-get install libglm-dev libgles-dev libegl-dev libsdl3-dev`.
Les deux interfaces demandent aussi `libwebp-dev` (pochettes WebP).

### Interface définie en JSON (pack `interface.cdpack`)

Tout l'aspect de l'interface 3D vient du dossier `ui/`, emballé par l'outil `cdpack` (cible CMake `ui_pack`,
construite avec le reste) en `interface.cdpack` et `interface.cdpack.sha256`. Le pack est installé à
côté de l'exécutable (Windows) ou dans `share/cdplat-in3d/` (Linux). Un pack absent, mal signé ou invalide
empêche la 3D de démarrer. Guide du programmeur : [ui/LISEZMOI.md](../ui/LISEZMOI.md).

- **Clés de signature** : `-DCDP_UI_PACK_KEY=developpement` (défaut) produit une clé dans le dossier de
  build ; `officielle` exige `keys/interface_pack_officielle.pub` (commitée) et la variable
  `CDPLAT_IN3D_PACK_KEY` (chemin de la clé privée, jamais dans le dépôt). Paire : `cdpack keygen -o <préfixe>`.
- **Essai sans recompiler** : `cdplayer --ui-source ui` (rechargement à chaud, Ctrl+R).
- **Langue** : `--lang fr|en`, `CDPLAT_IN3D_LANG`, réglage d'installation, langue du système.
- **Outil d'export des images** : `-DCDP_BUILD_EXPORT_TOOLS=ON` compile `tools/export_textures`
  (régénération des images de `ui/images`) ; inutile au build courant.
- **Tests** : `test_ui_*` (pack, signature, rechargement, textes, installation) et `test_no_hardcoded_ui`
  (aucun texte, couleur ni constante d'apparence en dur). Traçabilité : `python tools/gen_traceability.py --profile ui`.

### Finitions de la façade

Métal brossé champagne (par défaut), argenté ou noir. Priorité : option
`--finish champagne|argent|noir` (ou variable `CDPLAT_IN3D_FINISH`), puis choix
fait à l'installation, puis champagne.

| Installation | Choix | Fichier écrit |
|---|---|---|
| Windows (`setup.exe`) | Page de l'installeur ; en silencieux `/S /FINITION=noir` | `finition.txt` à côté de `cdplayer.exe` |
| Paquet `.deb` | Question debconf ; ensuite `sudo dpkg-reconfigure cdplat-in3d` | `/etc/cdplat-in3d/finition` |
| Version portable | Aucun : champagne, ou `--finish` | — |

Les textures (`resources/images`) sont produites par `brushed_metal.py`
(NumPy et Pillow requis, seulement pour les régénérer) :
`python brushed_metal.py 2048 resources/images`.
Si `libsdl3-dev` n'existe pas sur la distribution, SDL 3.2.10 est téléchargée et
compilée par CMake, puis livrée dans le paquet. Il faut alors, **avant** la
configuration, les en-têtes des affichages voulus (`libdrm-dev`, `libgbm-dev`
pour DRM/KMS, `libwayland-dev`, `wayland-protocols`, `libxkbcommon-dev` pour
Wayland, `libudev-dev` pour les entrées) : un affichage dont les en-têtes
manquent est silencieusement absent. Vérifier dans la sortie de configuration
que `kmsdrm` et `wayland` sont activés.

Compilation croisée : installer les mêmes paquets pour l'architecture cible
(`libsdl3-dev:arm64` ou `:armhf`).

Windows : SDL3, GLM et ANGLE viennent de vcpkg (la première configuration
compile ANGLE, environ 8 minutes). earcut, stb et la police sont dans
`third_party/`.

```text
cdplayer --ui auto|3d|2d      # auto : 3D, sinon interface web (défaut)
         --quality auto|low|medium|high
         --reduce-motion      # seul l'enfoncement des boutons reste animé
         --debug-fps          # statistiques en surimpression
         --screenshot f.png   # capture de l'interface 3D, puis arrêt
```

Variables équivalentes : `CDPLAT_IN3D_UI`, `CDPLAT_IN3D_QUALITY`,
`CDPLAT_IN3D_REDUCE_MOTION`, `CDPLAT_IN3D_DEBUG_FPS`. Les réglages visuels sont
dans la section facultative `scene3d` de `ressources.json` (§6 du cahier des
charges).

### Type d'écran et main (mode pile)

Sur un écran 16/9 ou 16/10, l'interface 3D affiche les trois appareils (lecteur de
CD, tuner, lecteur USB) compacts et superposés, dans une scène de 1920 × 1080
unités ; sur un écran 4/3, un seul appareil de 1024 × 600 est affiché, comme en
3.2.x. Le choix n'est pas détecté : il se règle, du plus fort au plus faible,
par `--ecran 4-3|16-9|16-10` et `--main droite|gauche`, les variables
`CDPLAT_IN3D_ECRAN` et `CDPLAT_IN3D_MAIN`, le fichier `affichage.json` du
dossier des réglages (`{"ecran": "16-9", "main": "gauche"}`), puis
`affichage.conf` écrit par l'installeur (`ecran=` et `main=`). Sans réglage :
4/3, droite. « Droite » place les commandes à gauche et les afficheurs à droite ;
« gauche » échange les deux blocs, sans jamais retourner les textes.

Installeurs : `setup.exe /S /ECRAN=16-9 /MAIN=droite` (Windows, pages « Type
d'écran » et « Main dominante » sinon) ; questions debconf `cdplat-in3d/ecran`
et `cdplat-in3d/main` (Linux, `dpkg-reconfigure cdplat-in3d`).
`CDPLAT_IN3D_FORMAT=compact` force le format compact pour un essai.

Tests : `test_compact_layout`, `test_usb_compact_layout`,
`test_radio_compact_layout` (mises en page), `test_compact_render`,
`test_usb_compact_render`, `test_radio_compact_render` (images de
`tests/references/compact/`), `test_stack_compact` (pile, pieds, pointage,
séquence), `test_display_settings` et `test_installer_display` (réglages et
installeurs). Après un changement visuel voulu, contrôler les captures
(`--output dossier`) puis régénérer avec `--update`. Cahier des charges :
`docs/Cahier des charges — Format compact et mode pile.md`.

Sans session graphique (DRM/KMS), le service
`cdplat-in3d-kms.service` est fourni mais non activé ; ses prérequis sont en
tête du fichier.

Tests : `test_gles_render` compare le rendu aux images de
`tests/references/3d/` et `test_gles_plugin` pilote le plugin par des
événements SDL ; les deux sont ignorés sans OpenGL ES. Sous Linux sans écran :
`SDL_VIDEO_DRIVER=offscreen ctest ...`. Après un changement visuel voulu,
contrôler les captures (`test_gles_render --output dossier`) puis régénérer les
références avec `test_gles_render --update`.

## Compilation croisée armhf (Orange Pi PC)

Avec les dépendances `:armhf` installées (non essayé à ce jour) :

```bash
cmake --preset linux-armhf-release
cmake --build --preset linux-armhf-release
./build_deb.sh 2.0.2 build/linux-armhf-release
```

`build_deb.sh` exige aussi l'interface web (WebKitGTK `:armhf`), qui sert de repli.

## Compilation croisée arm64 (WSL Debian)

```bash
./tools/setup_wsl_cross_compile.sh
cmake --preset linux-arm64-release
cmake --build --preset linux-arm64-release
./build_deb_arm64.sh 2.0.0
```

Pour exécuter les tests avec qemu, ajouter à la configuration
`-DCMAKE_CROSSCOMPILING_EMULATOR=/usr/bin/qemu-aarch64`.

## Windows 10 / 11 (MSVC)

Prérequis : Visual Studio ou Build Tools 2022 avec la charge « Développement
Desktop en C++ » (CMake, Ninja et vcpkg inclus). Le runtime WebView2 est
préinstallé sous Windows 11.

Depuis un « Developer PowerShell for VS 2022 » :

```powershell
$env:VCPKG_ROOT = "$env:VSINSTALLDIR\VC\vcpkg"
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
cd build\windows-msvc-release
cpack -G ZIP          # cdplat-in3d-<version>-win64.zip
```

La première configuration compile les dépendances vcpkg (plusieurs minutes) et
télécharge `webview`. Pour déboguer : presets `windows-msvc-debug` puis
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
| `--fullscreen` | Plein écran (touche **F** pour basculer) |
| `--webroot <dir>` | Dossier de l'interface web |
| `--plugin <chemin>` | Autre plugin d'interface |
| `--verbose` | Journal détaillé ; active les touches de test L, M, R |

Clavier : **Ctrl+Q** quitte, **Espace** lecture/pause, **E** éjecte, touches
multimédia prises en charge.

Base de données (CD, bibliothèque USB, web radios, pochettes) : `~/.local/share/cdplat-in3d/cdplat.db` (Linux),
`%LOCALAPPDATA%\CDPlat-in3D\data\cdplat.db` (Windows). Elle survit à la désinstallation ; pour
la supprimer volontairement, fermer le programme et effacer ce dossier `data`.
Journal et cache : `~/.cache/cdplat-in3d/` (Linux),
`%LOCALAPPDATA%\CDPlat-in3D\cache\` (Windows). WebView2 place en plus son
profil sous `%APPDATA%`.

Variables d'environnement : `CDPLAT_IN3D_ALSA_DEVICE` (sortie ALSA),
`CDPLAT_IN3D_USER_AGENT` (identifiant envoyé à MusicBrainz, par exemple pour
y ajouter un contact).

## Diagnostic du lecteur CD

`cd_probe [périphérique] [--musicbrainz]` affiche la table des matières et le
Disc ID, lit quelques secteurs et vérifie l'ordre des octets. Lecture seule,
sans son. Sous Windows, si l'ouverture échoue avec l'erreur 5 (accès refusé),
essayer depuis un terminal administrateur pour savoir s'il s'agit d'un droit
d'accès.

## Export des éléments 2D de l'interface 3D (outil de développement)

`export_2d` rend la façade 3D avec le vrai moteur de rendu, hors écran, et enregistre les images
dont une interface 2D en framebuffer (Raspberry Pi) a besoin. Il n'est ni installé ni mis dans les
paquets. Il demande un contexte OpenGL ES 2.0 (une fenêtre cachée suffit) et se construit avec
`-DCDP_BUILD_EXPORT_TOOLS=ON` (Windows ou Linux).

```
export_2d --ui ui --sortie <dossier> [--appareil cd,tuner,usb] [--facade 1,2,3]
          [--finition champagne,argent,noir,acajou|toutes] [--orientation paysage,portrait]
          [--rapport 16x9,4x3] [--definition 4k,2k5,fhd,petit] [--verifier] [--liste]
```

- **Un seul appareil à l'écran** : les touches USB, TUNER et CD de l'interface changent d'appareil. Chaque
  appareil a donc ses propres images, **plein écran** : la mise en page est étendue à la proportion de
  l'écran (16/9 ou 4/3), sans bandes noires et sans déformation.
- **Appareils** : lecteur de CD (paysage et portrait), tuner de web radios (3 façades, paysage et portrait), lecteur
  USB (paysage et portrait). Le tuner et l'USB demandent `-DCDP_BUILD_RADIO=ON` et `-DCDP_BUILD_USB=ON`.
  La mise en page portrait du lecteur de CD (600×1024) n'existe pas dans l'application : l'outil la compose
  à partir de la mise en page paysage (mêmes tailles d'éléments, positions de haut en bas : tiroir, sources,
  Bluetooth/EQ/volume, afficheur, pochette, deux rangées de touches).
  Les mises en page portrait du tuner et de l'USB (téléphone, deux onglets USB et RADIO) reçoivent un
  troisième onglet CD, de même largeur, ajouté par l'outil (les fichiers du pack ne changent pas).
- **Définitions** : en 16/9, `4k` 3840×2160 (référence), `2k5` 2560×1440, `fhd` 1920×1080 ; en 4/3,
  2880×2160, 1920×1440 et 1440×1080. `petit` est rendu directement à sa taille (1024×600 en 16/9,
  1024×768 en 4/3). En portrait, largeur et hauteur sont échangées (600×1024). Les définitions plus
  petites que la 4K sont déduites de la référence par réduction (moyenne par surface), jamais
  redimensionnées sur le Raspberry.
- **Dossier de sortie** : `<sortie>/<appareil>[_f<façade>]/<finition>/<orientation>_<rapport>/<définition>/`.
- **Contenu d'une définition** :
  - `fond.png` : façade au repos, appareil éteint (afficheur éteint, touches éteintes) ;
  - `allume.png` : ce qui change à la mise sous tension (touches et voyants actifs). Les afficheurs
    gardent leur fond éteint : leur contenu (texte, spectre, vumètres, pochette) est animé en 2D par
    l'interface ;
  - `<touche>_eteint|on|enfonce|desactive.png` : chaque touche, recadrée, y compris les touches de
    source USB, TUNER et CD ;
  - `volume_000.png` à `volume_100.png` : la poignée du volume, par pas de 10 ;
  - `popup_*.png` : la façade avec chaque fenêtre ouverte ;
  - **pièces d'animation** (affichages animés en 2D par l'interface, sans animation 3D) :
    - `<vumètre>_NN.png` (24 images, -20 à +3 dB) et `cadran_NN.png` (21 positions) : l'aiguille à chaque
      valeur, recadrée ; `allume.png` est le fond sans aiguille (médiane de trois positions) ;
    - `analyseur_allume.png`, `signal_allume.png`, `<barre de voyants>_allume.png` : la zone avec toutes
      ses cellules allumées ; `description.json` donne, par colonne, la position de chaque cellule
      (écran). Pour allumer une cellule, copier son rectangle de l'image allumée (origine : coin de
      `rect`) sur le fond, où toutes les cellules sont éteintes ;
    - afficheur à points (tuner, lecteur USB, CD) : le fond est allumé et vide ; `zones.afficheur` du tuner et
      de l'USB donne la fenêtre, la
      couleur, la marge et, par ligne, l'ordonnée et le pas des points (caractères 5x7 espacés d'un
      point, voir `plugins/common/gles_core/surface.cpp`) ;
  - `description.json` : rectangle de chaque image en pixels de la définition (le coin supérieur
    gauche de l'image se pose à `x`, `y` sur `fond.png`), états, zones des afficheurs et de chaque
    élément de la mise en page (type, commande), et la liste de ce qui n'est pas exporté.
- **Principe** : chaque image est un rectangle recadré de l'image complète. Poser les images voulues
  sur `fond.png` redonne le rendu 3D. `--verifier` le prouve : il allume tout, recompose depuis les
  fichiers écrits et exige un écart moyen sous 0,25 niveau sur 255 (mesuré : moins de 0,001 pour le CD et le tuner, jusqu'à 0,14 pour l'USB, dont les rectangles de touches voisines se chevauchent).
- **Tiroir du lecteur de CD** : trois images entières (pas des rectangles recadrés), le lecteur reculé et
  tourné comme dans la séquence de chargement : `recul.png` (tiroir rentré), `tiroir_ouvert.png` et
  `tiroir_ouvert_disque.png`. Vu de face, un tiroir sorti ne montre que sa façade : le plateau n'apparaît
  que lecteur tourné. Ces images servent d'écrans de transition ; la façade de face, tiroir fermé, est
  `fond.png`.
- **Rendu** : mouvements réduits (états finaux, sans séquence de démarrage ni tiroir), caméra au
  repos. Le GPU varie d'un niveau d'une image à l'autre : les écarts d'un niveau sont ignorés.
- `export_2d --liste` donne, par appareil, ce qui n'est pas exporté (images intermédiaires du tiroir, texte des
  afficheurs, spectre, vumètres, pochette, listes des popups) : l'interface 2D le dessine elle-même.
- Essai : `ctest -R test_export_2d` (1024×600, vérifié ; ignoré sans OpenGL ES).

## Interface 2D (framebuffer, sans OpenGL) — plugin `player_champagne_fb2d`
Affiche l'appareil à partir des images de `export_2d` (voir ci-dessus), directement dans `/dev/fb0`
sous Linux (16 ou 32 bits, écran tactile et souris par evdev, curseur logiciel) ou dans une fenêtre
SDL. Pas de 3D : seuls les éléments vivants (voyants, volume, texte, spectre, pochette) sont redessinés,
et seules les zones modifiées. Le lecteur de CD et le tuner sont faits (`--source radio` pour
démarrer sur le tuner) ; le lecteur USB est encore à venir. Construit avec le reste
(`player_champagne_fb2d`, non installé).

```
cdplayer --plugin plugins/player_champagne_fb2d.so --images <dossier de l'export> [--finish champagne]
         [--resolution <LxH|nom>] [--orientation <paysage|portrait>]
```
- **Choix de l'image** (`plugins/fb2d/definition_choice.cpp`) : l'orientation vient de la forme de l'écran
  (framebuffer : mode réel lu par ioctl ; fenêtre : 1024×600 sauf `--resolution`), puis la plus grande
  image qui y tient entière ; à surface égale, la proportion la plus proche. Rien n'est agrandi ni
  réduit : une image plus petite que l'écran est centrée. Si aucune ne tient, la plus petite est prise
  et rognée par les bords. La raison du choix est écrite dans le journal (`[FB2D]`).
- `--resolution` : `1920x1080` remplace le mode lu sur l'écran (ou donne la taille de la fenêtre) ;
  un nom de définition (`fhd`, `2k5`, `4k`, `petit`) impose cette définition. `--orientation` impose
  paysage ou portrait. `--images` accepte aussi le dossier d'une seule définition.
- **Mode pile** (cahier « Format compact et mode pile ») : sur un écran en paysage de 1280 de large au
  moins, en 16/9 ou 16/10, les trois appareils sont superposés sur leurs pieds dans une scène de
  1920×1080 unités (USB en haut, tuner, lecteur de CD en bas) ; un seul appareil reste en marche (le
  dernier allumé). Les écrans 4/3 et 5/3, les petits écrans (1024×600) et le portrait montrent un
  appareil à la fois. Les images viennent de `export_2d --rapport pile` (un dossier
  `paysage_pile/<définition>` par appareil : 3840×600, 2560×400, 1920×300 ou 1024×160) ; sur un écran
  plus haut que la pile (16/10), des bandes de fond l'entourent. Sans ces images, l'interface montre
  un appareil à la fois. Le lecteur USB n'est encore qu'une façade éteinte.
- **Mise en page** : l'interface recalcule la mise en page du lecteur de CD d'après `description.json`
  (portrait, puis format de la scène) avec le même code que l'export
  (`plugins/player_champagne_gles/core/cd_layout.h`) : touches, afficheurs, pochette et zones tactiles
  tombent sur les images.
- **Essais** : `ctest -R fb2d` (choix sur une arborescence factice, quatre variantes exportées —
  paysage et portrait, 16/9 et 4/3 — chargées et pilotées avec un moteur factice).
- Sous une console Linux, le programme passe la console en mode graphique, rallume l'écran et
  rafraîchit l'image entière chaque seconde, pour ne pas être recouvert par le texte.

## Windows : fonctions indisponibles
Bluetooth et télécommande infrarouge (l'interface le signale), serveur SPP.

## Ancienne interface framebuffer (Linux)
`-DCDP_BUILD_LEGACY_FB_PLUGIN=ON`, puis `--plugin .../player_champagne.so`.
Le paquet `ressources.bin` se régénère avec `./regenerate_ressources.sh`.
