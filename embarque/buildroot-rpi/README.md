# CDPlat-in3D — système embarqué Buildroot pour Raspberry Pi

Arbre externe Buildroot (`BR2_EXTERNAL`) qui produit une image de carte SD minimale :
noyau Linux dédié, BusyBox, eudev, SDL3, ALSA, Mesa (carrousel 3D), réseau, et `cdplayer`
lancé directement par `init`. L'affichage se fait **directement sur `/dev/fb0`** (framebuffer
du pilote DRM) : ni X11, ni Wayland. Seul le carrousel 3D passe par OpenGL ES (Mesa) et SDL sur KMS/DRM.

Cartes prises en charge : **Zero W, Zero 2 W, Pi 3B, Pi 4, Pi 5**.

> État : les cinq images (`rpi0w`, `rpi02w`, `rpi3`, `rpi4`, `rpi5`) se compilent (contrôle statique fait). **Aucune image n'a encore démarré,
> ni sur carte ni dans un émulateur.** Voir `docs/REALISATION_EMBARQUE.md` pour les choix, les
> mesures, les limites et la liste des vérifications à faire sur carte.
>
> Buildroot 2026.11 (`git clone --branch 2026.11 https://github.com/buildroot/buildroot.git`).
> Le `PATH` ne doit contenir aucune espace (sous WSL, le nettoyer avant `make`).

## Compiler une image

```bash
git clone https://github.com/buildroot/buildroot.git ~/buildroot
cd embarque/buildroot-rpi
./make-config.sh rpi4 ~/buildroot          # rpi0w | rpi02w | rpi3 | rpi4 | rpi5
make -C ~/cdplat-rpi-build/output-rpi4     # 1re compilation : 1 à 2 h
```

Image produite : `~/cdplat-rpi-build/output-rpi4/images/sdcard.img`, à écrire avec
Raspberry Pi Imager (« Utiliser une image personnalisée ») ou `dd`.

Le dossier de compilation est **hors du dépôt**, parce que le paquet copie toute la
racine du dépôt comme source. Pour le placer ailleurs : `CDPLAT_BUILD_DIR=/chemin`.

Recompiler seulement l'application après une modification du code :

```bash
make -C ~/cdplat-rpi-build/output-rpi4 cdplat-in3d-rebuild all
```

## Contenu

| Fichier | Rôle |
|---|---|
| `make-config.sh` | Part de la config Raspberry officielle de Buildroot et applique les fragments |
| `configs/common.fragment` | Paquets communs : SDL3 (sans pilote vidéo), ALSA, ffmpeg, FFTW, TagLib, libcdio, SQLite, WebP, curl… |
| `board/<carte>/buildroot.fragment` | Firmware Wi-Fi |
| `board/common/linux.fragment` | Noyau dédié : CD USB, FAT/exFAT, DRM et fbdev intégrés ; systèmes de fichiers, Wi-Fi et réseaux inutiles retirés |
| `board/common/cmdline.txt` | Démarrage silencieux, racine en lecture seule |
| `board/common/config-extra.txt` | Ajouté au `config.txt` : pas d'écran arc-en-ciel, pas de délai, bus I2C |
| `board/common/overlay/usr/sbin/cdplat-son` | Détecte une carte son I2S PCM5122 (Suptronics X400 en `0x4c`, HiFiBerry DAC+ en `0x4d`) et ne charge son pilote que si elle répond ; allume l'ampli casque TPA6133A2 (`0x60`) du X400 et active `unmute_amp` (GPIO22) par une variante de l'overlay construite dans l'image ; journal `/run/cdplat-son.log`. Un DAC sans I2C (PCM5102) est chargé si la sortie choisie est « DAC GPIO » |
| `board/common/overlay/` | `inittab`, lanceur, réseau, règles udev (montage USB, `/dev/cdrom`) |
| `board/common/post-build.sh` | Retire la console de connexion et les services inutiles |
| `board/common/post-image.sh`, `genimage.cfg.in` | Fabrique `sdcard.img` avec les trois partitions |
| `overlay/usr/sbin/cdplat-data-init` | Agrandit, vérifie et monte `/data` |
| `package/cdplat-splash/` | Écran d'attente du démarrage sur `/dev/fb0` ; images de `../splash/` (paysage et portrait) |
| `package/cdplat-in3d/` | Compile le dépôt avec CMake (`CDP_AUDIO_BACKEND=ALSA`, tests et outils désactivés, carrousel 3D activé) |
| `package/miniz/`, `package/json-schema-validator/` | Bibliothèques du pack d'interface absentes de Buildroot |
| `package/cdplat-cdpack/`, `package/cdplat-nlohmann-json/` | `cdpack` pour la machine de compilation (fabrique et signe le pack) ; construit `../cdpack-hote` |

## Carte SD : trois partitions

| # | Nom | Type | Accès | Contenu |
|---|---|---|---|---|
| 1 | boot | FAT | lecture seule | firmware, noyau, `config.txt`, `wpa_supplicant.conf` (modifiable depuis un PC) |
| 2 | rootfs | ext4 | **lecture seule** | système et application |
| 3 | data | ext4 | **écriture** | tout ce que le programme enregistre, monté sur `/data` |

La partition `data` est créée petite (64 Mo) puis **agrandie jusqu'à la fin de la carte
au premier démarrage**. À chaque démarrage, elle est vérifiée (`e2fsck`) pour réparer les
effets d'une coupure de courant. Si elle est irréparable, elle est reformatée. Si le montage
échoue, `/data` passe en RAM et l'appareil fonctionne quand même. Journal :
`/run/cdplat-data.log`.

Le programme range tout ce qu'il enregistre dans ses dossiers XDG, que le lanceur fait pointer
vers `/data` :

| Variable | Dossier | Exemples |
|---|---|---|
| `XDG_DATA_HOME` | `/data/data` | base `cdplat.db`, pochettes |
| `XDG_CONFIG_HOME` | `/data/config` | `usb.json` (adresse e-mail MusicBrainz), égaliseur, mémoires webradio |
| `XDG_CACHE_HOME` | `/data/cache` | volume, source et style courants, cache webradio. Au démarrage, `cdplat-launch` reprend le dernier volume réglé, zéro la première fois (`CDPLAT_IN3D_START_VOLUME=memoire`, niveau dans `/data/config/cdplat-in3d/volume`) |

## Fonctionnement au démarrage

1. Le noyau démarre sans texte, la racine est montée en lecture seule.
   `init` charge le pilote d'écran (`vc4`) et `cdplat-splash` affiche l'écran d'attente :
   l'image dont la disposition, les proportions et la taille sont les plus proches de
   l'écran. Au lancement de l'application, `cdplat-launch` attend que l'écran soit reconnu
   (40 s au plus), affiche l'image avec l'angle de rotation choisi et la laisse 3 secondes.
   Elle reste jusqu'à la première image de l'application. Un journal de diagnostic est écrit
   sur la partition de démarrage (`cdplat-diag.txt`, 1, 3 et 5 minutes après le lancement).
2. eudev crée `/dev/cdrom` et monte les clés USB dans `/run/media/<périphérique>`.
3. `cdplat-data-init` agrandit si besoin, vérifie et monte `/data`.
4. `init` lance `/usr/bin/cdplat-launch`, qui lance `cdplayer --fullscreen` avec le plugin
   `interface_unifiee`. Le lanceur relance l'appli si elle s'arrête.
5. Le réseau (Ethernet, Wi-Fi) démarre en arrière-plan, puis `ntpd` met l'horloge à l'heure
   (le Raspberry n'a pas d'horloge sauvegardée, et HTTPS exige une date juste).

## Récepteur infrarouge

Télécommande NEC. Récepteur alimenté en 3,3 V (borne 1), masse sur la borne 6, signal sur GPIO18
(borne 12). Avec une carte son I2S, GPIO18 porte l'horloge audio : le signal va sur **GPIO26
(borne 37)**. `cdplat-launch` propose `CDPLAT_IR_GPIO=26,25,17` : la première broche où un
récepteur est détecté au lancement est écoutée (récepteur intégré d'un X400 compris), à défaut 26.

Un récepteur USB brut (`/dev/lircN`) est aussi lu. Quand un capteur est détecté, le menu de la
roue crantée propose « Configurer la télécommande infrarouge » (lecteur CD allumé).

## Extinction

Sur Raspberry Pi, éteindre l'appareil par la touche marche arrête le système 5 secondes plus
tard, sauf remise en marche avant la fin du délai. Attendre la fin de l'arrêt avant de couper le
courant ; la remise en route demande de couper et rétablir l'alimentation.

## Analyseur de spectre

Sur le Zero W (ARMv6), l'analyseur de spectre est désactivé (`CDPLAT_IN3D_SPECTRUM=0`) : la
pochette sert de fond à l'afficheur, avec des matrices de points détachées par un contour sombre.

## Accès à distance

Les images ouvrent SSH et FTP avec le compte **`pi`**, mot de passe **`1234`** (nom réseau
`cdplat`). La connexion `root` est fermée ; `sudo` demande le même mot de passe. Le FTP arrive
directement sur les clés USB (`/run/media`), montées en écriture quand elles sont en FAT ou exFAT.

Ce mot de passe est trivial et le FTP circule en clair : réserver l'appareil à un réseau de
confiance, sans redirection de port depuis Internet. Attendre la fin d'un transfert avant de
couper le courant ou de retirer la clé.

## Sortie sonore

Au premier lancement, l'application demande la sortie : automatique, jack analogique, DAC USB,
DAC GPIO (I2S) ou HDMI. La **roue crantée** (à côté de Marche) rouvre ce choix. Il est enregistré dans
`/data/config/cdplat-in3d/audio.conf` (`sortie=auto|jack|usb|gpio|hdmi`), sur la partition
`data` : il reste après une coupure et après le remplacement de l'application ; réécrire la
carte SD l'efface. Une sortie choisie mais absente est remplacée par le choix automatique.
L'application redémarre quand la sortie change.

## Wi-Fi

La partition de démarrage (visible depuis un PC) contient `wpa_supplicant.conf` : y remplacer
le nom du réseau et le mot de passe. Écrire de nouveau l'image remet le fichier à zéro.

Le réseau se choisit aussi à l'écran (seulement si aucun câble Ethernet n'est actif) : **roue crantée**, « Réseau Wi-Fi », réseau dans la liste, puis
clé masquée, affichable avec la touche œil (8 à 63 caractères ; WPA2, WPA3 ou réseau ouvert). Il est enregistré dans
`/data/config/cdplat-in3d/wifi.conf` et passe avant ceux de la partition de démarrage. Si la
connexion échoue au bout de 20 s, l'ancien réglage est rétabli.

## Points de vigilance matériels

- **Zero W** : un seul cœur ARMv6, donc une interface légère et une résolution modeste.
- **Zero W / Zero 2 W** : un seul port micro-USB OTG, donc adaptateur OTG + hub USB alimenté
  pour le lecteur CD. Pas de prise jack : son par HDMI ou DAC I2S.
- **Pi 5** : pas de prise jack.
- **Lecteurs CD USB** : prévoir une alimentation séparée ou un hub alimenté.
