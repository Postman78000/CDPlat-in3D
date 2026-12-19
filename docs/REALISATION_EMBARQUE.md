# Système embarqué Raspberry Pi : réalisation

Compte rendu de la mission décrite dans `docs/CDC_systeme_embarque_raspberry.md`. Il dit ce qui est fait, ce qui a été vérifié, et ce qui ne l'a pas été. **Aucune image n'a encore démarré sur une carte, ni dans un émulateur** : tout ce qui touche à l'affichage, au son, aux entrées, au CD, à l'USB et au temps de démarrage reste à essayer sur le matériel.

## Ce qui est fait

- **Version.** L'arbre est repris sur la version 4.1.0 (interface unifiée à styles). Il ne dépend plus d'aucune ancienne interface.
- **Affichage : sortie directe sur `/dev/fb0`.** Sans serveur graphique, le programme écrit déjà directement sur le framebuffer Linux et lit ses entrées par evdev (`plugins/host_style/style_host.cpp`, `style/sortie/`). Mesa, EGL et le pilote SDL KMS/DRM ne servent qu'au carrousel 3D. Le noyau fournit `/dev/fb0` par l'émulation fbdev de son pilote DRM (`CONFIG_DRM_FBDEV_EMULATION`). Le lanceur fixe `CDPLAT_IN3D_OUTPUT=framebuffer`.
- **Écran d'attente.** `package/cdplat-splash` (C, en-têtes `stb` du dépôt, pas de nouvelle dépendance) écrit sur `/dev/fb0` celle des six images de `embarque/splash/` (1920×1080, 1280×720, 800×480 et leurs versions portrait) qui correspond le mieux à l'écran, et passe la console en mode graphique. La sortie framebuffer de l'application n'efface plus l'écran à l'ouverture mais à son premier dessin. Essayé sur PC avec un faux framebuffer ; non essayé sur carte. L'écran du firmware des Pi 4 et 5 (EEPROM), avant le noyau, n'est pas concerné.
- **Carrousel 3D.** Il est dans l'image : Mesa (`vc4`, plus `v3d` sur Pi 4 et 5), EGL, GLES et SDL3 KMS/DRM, `CDP_STYLE_CARROUSEL_3D=ON`. Il ouvre une fenêtre SDL le temps de son affichage.
- **Pack d'interface en compilation croisée.** `cmake/ui_pack.cmake` utilise `miniz`, `libsodium` et `nlohmann_json_schema_validator`. Buildroot ne fournit ni `miniz` ni `json-schema-validator` : l'arbre embarqué les ajoute (`package/miniz`, `package/json-schema-validator`, versions cible et hôte). `libsodium` n'a qu'un fichier pkg-config : `ui_pack.cmake` s'y replie quand la configuration vcpkg est absente (aucun effet sur Windows et Android). Le pack est fabriqué et signé par un `cdpack` de la machine de compilation, construit par `package/cdplat-cdpack` à partir de `embarque/cdpack-hote/CMakeLists.txt`, un petit projet qui ne reprend que les sources de l'outil.
- **Clé de signature du pack.** L'image est signée avec la clé de développement, produite à chaque compilation : la clé publique compilée dans le programme correspond au pack de cette image. Le pack d'une autre compilation ne s'y installerait pas. Pour une image signée avec la clé officielle, passer `-DCDP_UI_PACK_KEY=officielle` et fournir `CDPLAT_IN3D_PACK_KEY` (non faite ici).
- **Noyau dédié.** Le noyau Raspberry est générique ; `board/common/linux.fragment` retire ce que le programme n'utilise pas : systèmes de fichiers (bcachefs, btrfs, xfs, f2fs, NFS, CIFS...), Wi-Fi des autres fabricants que Broadcom, CAN, NFC, pare-feu, virtualisation, USB gadget, manettes... Il garde l'écran DRM et fbdev, l'audio ALSA, l'USB (CD et clés), ext4, FAT, exFAT, ISO9660 et UDF. Le noyau reste modulaire : un noyau tout intégré demande un essai de démarrage sur carte que je n'ai pas pu faire.
- **Données.** Racine en lecture seule, partition `/data` en écriture, agrandie au premier démarrage et vérifiée à chaque démarrage (`cdplat-data-init`). Les dossiers XDG du lanceur pointent vers `/data`.

## Mesures (carte `rpi02w`, Zero 2 W, 64 bits)

| | Noyau Raspberry générique | Noyau dédié |
|---|---|---|
| Image du noyau | 18,9 Mo | 17,1 Mo |
| Modules | 22 Mo | 12 Mo |
| Racine (`target`) | 117 Mo | 107 Mo |
| `sdcard.img` | | 671 Mo (racine 512 Mo, `/data` 64 Mo avant agrandissement) |

Contrôle statique de l'image `rpi02w` : `cdplayer`, `interface_unifiee.so`, le pack `interface.cdpack` signé et les styles sont installés, et toutes les bibliothèques demandées par `cdplayer` et le plugin sont présentes dans l'image.

## Ce qui n'est pas fait ni vérifié

- **Aucun démarrage**, donc aucune mesure du temps jusqu'à la première image ni jusqu'à l'interface : les objectifs du §4.7 (moins de 8 s sur Pi 4, moins de 15 s sur Zero 2 W) sont à vérifier sur carte. Rien n'est affirmé.
- **Aucune écriture hors de `/data` vérifiée.** À contrôler avec la racine en lecture seule (liste ci-dessous). Le programme passe par les dossiers XDG, mais ce n'est pas établi par essai.
- **Mémoire** : budget de moins de 300 Mo sur les cartes à 512 Mo non mesuré.
- **Zero W (ARMv6, 1 cœur)** : l'image `rpi0w` se compile (sdcard.img 671 Mo, cible 96 Mo, application 500 Ko, pack signé présent). Je ne dis rien de sa fluidité : rien n'a démarré.
- **`rpi02w`, `rpi3`, `rpi4`, `rpi5`** : les images se compilent (sdcard.img 671 Mo, cible 107 Mo), application et pack signé présents. Aucune n'a démarré.
- **AAC** : le décodeur par GStreamer n'est pas dans l'image. Les stations AAC ne fonctionnent que si le décodeur natif de FFmpeg est utilisé ; non vérifié.
- **Entrées** (tactile, clavier, souris, télécommande IR par GPIO) : non essayées.

## Vérifications manuelles à cocher sur carte

1. **Démarrage** : l'écran d'attente puis l'interface s'affichent en plein écran, sans texte de démarrage. Noter le temps jusqu'à chacune.
2. **Affichage** : résolution native, pas de curseur, bonne taille à 800×480 et en 1920×1080 ; rotation si l'écran est monté tourné.
3. **Son** : sortie voulue (HDMI, jack, DAC I2S) ; volume et égaliseur.
4. **Entrées** : tactile, clavier, souris ; télécommande IR si montée ; branchement à chaud.
5. **CD** : lecteur USB alimenté (hub), lecture d'un CD audio, éjection.
6. **USB** : clé FAT et exFAT détectées sous `/run/media/`, lecture, retrait à chaud.
7. **Webradio** : réseau branché après le démarrage : « connexion... » puis lecture, sans erreur définitive. Une station AAC.
8. **Persistance** : changer le style, saisir l'adresse e-mail MusicBrainz, régler le volume, puis redémarrer ; couper le courant en pleine lecture et vérifier le redémarrage.
9. **Écritures** : vérifier que rien n'est écrit hors de `/data` (racine en lecture seule) ; consulter `/run/cdplat-data.log`.
10. **Mémoire** : relever l'occupation (`free`) en lecture sur une carte à 512 Mo.
