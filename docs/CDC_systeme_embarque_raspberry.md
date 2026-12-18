# Mission Claude Code : CDPlat-in3D en système embarqué sur Raspberry Pi

> Instructions destinées à Claude Code. Réponds, commente et écris les commits en français.

## 1. Objectif

Faire de CDPlat-in3D un **appareil dédié sur Raspberry Pi** : la carte démarre en
quelques secondes directement sur `cdplayer` en plein écran, sans bureau, X11 ni Wayland,
sur un système Linux minimal produit par Buildroot.

Aujourd'hui, l'application tourne déjà sur Raspberry Pi OS (Debian) avec SDL3, OpenGL ES 2,
ALSA et libcdio (voir `install_dependencies.sh` et les presets `linux-arm64-release` et
`linux-armhf-release`). Il s'agit donc surtout de **la faire compiler et fonctionner dans
l'image Buildroot** et d'**optimiser le démarrage**, pas de la réécrire.

## 2. Point de départ : `embarque/`

- `embarque/buildroot-rpi/` : arbre externe Buildroot (lire son `README.md` en premier).
  C'est un **brouillon** : les configurations se génèrent sans erreur pour les cinq cartes,
  mais **aucune image n'a été compilée ni démarrée**.
- `embarque/splash/` : écran d'attente CDPlat-in3D en 1920×1080, 1280×720 et 800×480.

Cartes visées :

| Carte | CPU | RAM | GPU / pilote Mesa | Config Buildroot |
|---|---|---|---|---|
| Zero W | ARMv6, 1 cœur | 512 Mo | VideoCore IV / vc4 | `rpi0w` (32 bits) |
| Zero 2 W | Cortex-A53, 4 cœurs | 512 Mo | VideoCore IV / vc4 | `rpi02w` (64 bits) |
| Pi 3B | Cortex-A53, 4 cœurs | 1 Go | VideoCore IV / vc4 | `rpi3` (64 bits) |
| Pi 4 | Cortex-A72, 4 cœurs | 1–8 Go | VideoCore VI / v3d | `rpi4` (64 bits) |
| Pi 5 | Cortex-A76, 4 cœurs | 2–16 Go | VideoCore VII / v3d | `rpi5` (64 bits) |

## 3. Méthode de travail

1. **Explorer avant de modifier.** Lis `CMakeLists.txt`, `cmake/*.cmake`, `main.cpp`,
   `core/platform_paths.cpp`, `style/sortie/`, `usb/platform/linux/` et
   `embarque/buildroot-rpi/`. Rends-moi ensuite un état des lieux et un plan.
   **Attends ma validation** avant toute refonte touchant plus de quelques fichiers.
2. **Ne rien casser.** Windows, Linux (Debian / Raspberry Pi OS) et Android doivent toujours
   compiler et passer leurs tests (`ctest --preset linux-debug`).
3. **Avancer par petites étapes vérifiables**, avec un commit par étape.
4. **Pas de nouvelle dépendance** sans m'en parler. Si un paquet manque dans Buildroot,
   le signaler et proposer soit un paquet dans `embarque/buildroot-rpi/package/`, soit une
   option CMake pour s'en passer.
5. Respecte le style, la norme C++ et les conventions du projet, et mets à jour
   `docs/traceability.md` si le projet l'exige pour ce type de changement.

## 4. Travaux

### 4.1 Compilation croisée dans Buildroot (priorité 1)

- Faire passer `make cdplat-in3d` pour au moins `rpi02w` et `rpi4`, puis pour les trois autres.
- Le paquet passe déjà :
  - `-DCDP_AUDIO_BACKEND=ALSA`
  - `-DCDP_CD_BACKEND=LIBCDIO`
  - `-DCDP_BUILD_TESTS=OFF` et `-DCDP_BUILD_TOOLS=OFF`
  - `-DCDP_WITH_BLUETOOTH=OFF` et `-DCDP_WITH_LIBDISCID=OFF`

  Il faut corriger ce qui casse sans toucher aux autres plateformes : recherche de ffmpeg
  dans `cmake/media.cmake` en compilation croisée, SDL3 trouvé via CMake ou pkg-config,
  FFTW, libcdio, libudev (eudev), WebP, etc.
- Vérifier que `cmake --install` produit bien :
  - `/usr/bin/cdplayer`
  - `/usr/lib/cdplat-in3d/plugins/interface_unifiee.so`
  - `/usr/share/cdplat-in3d/` (pack d'interface et styles)
- **Pack d'interface (`cmake/ui_pack.cmake`), point dur principal :**
  - Il exige `miniz`, `unofficial-sodium` et `nlohmann_json_schema_validator` en mode
    `CONFIG`, c'est-à-dire avec les noms de cibles de vcpkg.
  - Buildroot fournit `libsodium` mais sans ce fichier de config, et ne fournit ni `miniz`
    ni `json-schema-validator`.
  - En compilation croisée, il faut aussi `-DCDP_HOST_CDPACK=<cdpack de la machine>`.

  Solutions possibles, à me proposer avant de choisir :
  - (a) ajouter des paquets Buildroot dans `embarque/buildroot-rpi/package/` (`miniz`,
    `json-schema-validator`, et un paquet hôte `host-cdplat-cdpack` qui construit `cdpack`
    pour la machine et fabrique le pack) ;
  - (b) rendre `ui_pack.cmake` tolérant : repli sur `pkg-config` ou `find_library` pour
    sodium, et pack fabriqué en amont puis fourni au paquet.
- Autres dépendances absentes de Buildroot : `libdiscid` (le calcul interne suffit, déjà
  désactivé) et `miniaudio` (inutile avec le backend ALSA).

### 4.2 Affichage plein écran via SDL3 KMS/DRM (priorité 1)

- SDL3 est construit **uniquement avec le pilote KMS/DRM et OpenGL ES**.
  Le lanceur exporte `SDL_VIDEO_DRIVER=kmsdrm`.
- Vérifier que toute l'interface unifiée, pas seulement le carrousel
  (`style/sortie/carrousel_gles.cpp`), s'ouvre correctement sans gestionnaire de fenêtres :
  plein écran, résolution native, pas de curseur souris, synchro verticale.
- Sur Pi 4 et Pi 5, deux nœuds DRM existent (v3d pour le rendu, vc4 pour l'affichage).
  Vérifier que SDL choisit le bon, sinon le documenter (`SDL_HINT_KMSDRM_DEVICE_INDEX`
  ou équivalent).
- Gérer les écrans de 800×480 à 1920×1080 (ratios 5:3 et 16:9), ainsi que la rotation
  si un écran est monté en portrait.

### 4.3 Entrées

Sans X11, SDL3 lit les entrées par evdev via libudev (eudev est dans l'image). Vérifier :

- l'écran tactile, le clavier et la souris éventuelle ;
- la télécommande IR : `CDP_WITH_IR_GPIO` avec libgpiod2, ou `gpio-ir` du noyau ;
- le branchement à chaud.

### 4.4 Audio

- ALSA directement, sans PulseAudio ni PipeWire.
- Choix de la sortie (HDMI, jack, DAC I2S) par fichier de configuration ou variable
  d'environnement, avec un défaut sensé. Reprendre la logique des préréglages de `lanceur.sh`
  (`--alsa`, préréglage `jcally`…).

### 4.5 Sources

- **CD** : lecteur USB sur `/dev/cdrom` (lien créé par la règle udev de l'image).
- **USB** : la règle udev monte les clés en lecture seule dans `/run/media/<périphérique>`.
  Vérifier que `usb/platform/linux/linux_watcher.cpp` les détecte via `/proc/self/mountinfo`.
- **Webradio** : le réseau arrive **après** l'application. Pas de blocage ni d'erreur
  définitive : afficher « connexion… » et réessayer.

### 4.6 Données persistantes sur `/data` (priorité 2)

La racine reste **en lecture seule**. L'image contient déjà une partition `data` (ext4)
montée sur `/data`. Elle est agrandie au premier démarrage et vérifiée à chaque démarrage
par `overlay/usr/sbin/cdplat-data-init`. Le lanceur fait pointer `XDG_DATA_HOME`,
`XDG_CONFIG_HOME` et `XDG_CACHE_HOME` vers `/data/data`, `/data/config` et `/data/cache`.

À faire côté application :

- **Vérifier que tout ce qui est enregistré passe par ces dossiers** : adresse e-mail
  MusicBrainz (`usb.json`), base `cdplat.db`, pochettes, mémoires et état des webradios,
  égaliseur, volume, source, style, rotation, appareils préférés…
  Aucune écriture ailleurs (dossier de l'exécutable, `/etc`, `/usr/share`) : sur la racine en
  lecture seule, elle échouerait. Corriger toute exception.
- **Limiter l'usure de la carte SD** : pas d'écriture à chaque image ni à chaque cran de
  volume (regrouper, écrire après un délai), SQLite en mode WAL.
- **Survivre à une coupure de courant** : écrire les fichiers de réglages de façon atomique
  (fichier temporaire, `fsync`, puis `rename`), et laisser la base cohérente au redémarrage.
- Si `/data` est en RAM (repli de `cdplat-data-init`), l'appli doit fonctionner normalement.

### 4.7 Démarrage rapide (priorité 2)

- Afficher **le plus tôt possible** une première image : l'écran d'attente
  `embarque/splash/` à la résolution de l'écran, puis l'interface complète.
- Mesurer et journaliser sur stderr, en mode verbeux, le temps jusqu'à la première image
  et jusqu'à l'interface complète.
- Repérer ce qui ralentit le démarrage (chargement du pack, base SQLite, scan USB, réseau)
  et le passer en tâche de fond si possible.
- Objectif : interface affichée en **moins de 8 s** sur Pi 4 et moins de 15 s sur Zero 2 W,
  depuis la mise sous tension.

### 4.8 Petites cartes (priorité 3)

- Budget mémoire : nettement **moins de 300 Mo** sur les cartes à 512 Mo.
- Niveau de qualité réduit (carrousel, effets, taille des textures) choisi automatiquement
  selon `/proc/device-tree/model` et modifiable par configuration.
- Le Zero W (ARMv6, 1 cœur) est le cas limite : dire franchement si l'interface y reste
  utilisable.

## 5. Vérifications

1. **Sur PC Linux** : lancer `cdplayer` depuis une console texte (Ctrl+Alt+F3, sans session
   graphique) avec `SDL_VIDEO_DRIVER=kmsdrm`. C'est le banc de test le plus proche de
   l'appareil.
2. **Buildroot** :
   ```bash
   cd embarque/buildroot-rpi
   ./make-config.sh rpi02w ~/buildroot && make -C ~/cdplat-rpi-build/output-rpi02w
   ./make-config.sh rpi4   ~/buildroot && make -C ~/cdplat-rpi-build/output-rpi4
   ```
3. **Non-régression** : `cmake --preset linux-debug && cmake --build --preset linux-debug
   && ctest --preset linux-debug`. Les builds Windows et Android ne doivent pas être touchés.
4. Les essais sur carte réelle sont faits par moi : fournis une **liste de vérifications
   manuelles** à cocher (démarrage, affichage, son, CD, USB, webradio, coupure de courant).

## 6. Critères d'acceptation

- [ ] `sdcard.img` se construit pour `rpi02w` et `rpi4` (puis `rpi0w`, `rpi3`, `rpi5`).
- [ ] La carte démarre directement sur l'interface en plein écran, sans texte de démarrage visible.
- [ ] Le tactile ou le clavier pilote lecture, pause, pistes, volume et source.
- [ ] Les trois sources fonctionnent : CD, clé USB, et webradio même si le réseau arrive après.
- [ ] L'adresse e-mail, la base, les pochettes, les mémoires webradio et les réglages survivent à un redémarrage et à une coupure de courant ; rien n'est écrit hors de `/data`.
- [ ] Le temps jusqu'à la première image et jusqu'à l'interface est mesuré et respecte les objectifs du §4.7.
- [ ] Aucune régression sur les plateformes existantes ; les tests Linux passent.
- [ ] `embarque/buildroot-rpi/README.md` est à jour, et un `docs/REALISATION_EMBARQUE.md` décrit les choix, les mesures et les limites.

## 7. Compte rendu attendu à la fin de chaque étape

- Ce qui a été fait et les fichiers touchés.
- Ce qui a été testé, et comment (commandes, résultats, mesures).
- Ce qui reste à faire, les limites connues et les questions pour moi.
