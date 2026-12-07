# Cahier des charges — Version Android du tuner et du lecteur USB

5 décembre 2026 · version 1.0, établie à partir du code de CDPlat-in3D 3.4.0 (branche `main`)

## Comment lire ce document

Chaque exigence porte un identifiant à citer dans le code, les commits et les tests, comme dans les autres cahiers :

- **EF-AND-nn** : exigence fonctionnelle ;
- **ENF-AND-nn** : exigence non fonctionnelle.

Le préfixe `AND` évite toute collision avec les identifiants existants (`EF-SRC`, `EF-PLY`, `EF-CFG`…). Une exigence d'un autre cahier reprise telle quelle sur Android garde son identifiant d'origine ; ce cahier ne décrit que ce qui change ou s'ajoute.

Trois repères :

- **[Constat]** : fait relevé dans le code actuel, avec le fichier ;
- **[H1…]** : hypothèse prise faute de précision dans la demande, **à confirmer** (§17.2) ;
- **[À mesurer]** : valeur de départ, à vérifier sur appareil réel.

En cas de contradiction entre ce document et le code existant, poser la question avant d'avancer.

## 1. Contexte et objectifs

CDPlat-in3D est aujourd'hui une application de bureau (Windows, Debian x64 et ARM) qui présente trois appareils en 3D : lecteur de CD, tuner de radio Internet et lecteur USB. Le cœur est en C++17, l'interface 3D en OpenGL ES 2.0 par SDL3, et l'apparence est décrite en JSON dans un pack signé (`.cdpack`).

Le but est de publier une **application Android** qui reprend **le tuner et le lecteur USB**, avec leurs façades 3D, en **réutilisant le code existant** plutôt qu'en le réécrivant.

Objectifs mesurables :

1. Au moins **80 % du code C++ des modules tuner, USB, interface 3D et pack** est compilé tel quel pour Android ; le reste passe par des interfaces déjà présentes ou par une couche Android isolée (§5).
2. Les tests unitaires hors ligne des modules réutilisés passent **à l'identique** sur un émulateur Android (§16).
3. Le tuner joue un flux MP3 et un flux AAC, écran éteint, avec les commandes sur l'écran de verrouillage.
4. Le lecteur USB joue une bibliothèque de 10 000 titres sur une clé USB branchée en OTG, avec le même enchaînement sans blanc que sur bureau.
5. Le rendu des façades sur Android est **identique au pixel près** (écart moyen dans les tolérances des tests de rendu actuels) à celui du bureau pour une même taille de scène.
6. La version bureau n'est **ni modifiée dans son comportement ni dégradée** : tous ses tests restent verts.

## 2. Périmètre

### 2.1 Dans le périmètre

- Tuner de radio Internet : annuaire Radio Browser, pays, recherche par premières lettres, mémoires, trois façades et leurs finitions, afficheurs, vu-mètres, décodeur manquant.
- Lecteur USB : clé USB en OTG, dossier du téléphone choisi par l'utilisateur, scan et bibliothèque, navigation, modes, enchaînement sans blanc, ReplayGain, reprise, pochettes locales et en ligne.
- Égaliseur 31 bandes (fenêtre, presets, application sur la sortie son).
- Bascule entre les deux appareils par la mini-chaîne.
- Formats standard (1024 × 600) et compact (1920 × 300), main droite ou gauche ; mode pile réduit aux deux appareils **[H1]**.
- Français et anglais.
- Lecture en arrière-plan, notification et commandes multimédia du système.

### 2.2 Hors périmètre

- **Lecteur de CD** : un téléphone ou une tablette n'a pas de lecteur optique ; la touche CD des façades est masquée.
- **Bluetooth piloté par l'application** et **télécommande infrarouge** : la sortie Bluetooth est celle du système Android ; la touche Bluetooth ouvre les réglages Bluetooth du système **[H2]**.
- Interface web de secours (`player_champagne_web`, `radio_web`, `usb_web`) : non portée, la 3D est obligatoire **[H3]**.
- Partages réseau SMB : hors version 1 Android **[H4]**.
- Android TV, Android Auto, montres : hors version 1 (Android Auto reste possible ensuite grâce à la `MediaSession`, §8.3).

## 3. État actuel du code

| Sujet | Constat | Fichier |
|---|---|---|
| Rendu 3D | OpenGL ES 2.0 par SDL3 ; ANGLE seulement sous Windows | `plugins/common/gles_core/`, `vcpkg.json` |
| Hôte des appareils | Boucle SDL, bascule, pile, fenêtre d'égaliseur | `plugins/host_gles/gles_host.cpp` |
| Appareils 3D | Interface `IAppliance3d` ; tuner et USB dans des plugins distincts | `plugins/common/host/appliance3d.h`, `plugins/radio_gles/`, `plugins/usb_gles/` |
| Plugins | Bibliothèques dynamiques chargées par `createPlugin`/`destroyPlugin` | `core/plugin_interface.h`, `core/plugin_loader.*` |
| Bascule | `SourceSwitcher` : cibles « cd », « radio », « usb » | `plugins/common/host/source_switcher.h` |
| Apparence | Pack `.cdpack` signé (libsodium), JSON validés par schéma | `cmake/ui_pack.cmake`, `plugins/common/ui_pack/` |
| Chemins | `settingsDir()`, `cacheDir()`, `executableDir()`, `findPlugin()` | `core/platform_paths.h` |
| Sortie son du tuner | `AudioOutput` 44,1 kHz 16 bits sur miniaudio | `radio/device_sink.cpp`, `src/AudioOutput.cpp` |
| Sortie son USB | `IPcmOutput` flottant au taux natif, sur miniaudio | `core/pcm_output.h`, `src/PcmOutput.cpp` |
| AAC | Chaîne de décodeurs essayés dans l'ordre : Media Foundation (Windows), GStreamer et libav (Linux) | `plugins/common/aac/` |
| Réseau du tuner | `queryNetwork()` : hors ligne, Ethernet ou Wi-Fi et sa qualité | `radio/network_status.h` |
| Clés USB | `IDeviceWatcher` (Windows, Linux), `IFolderPicker` | `usb/sources/`, `usb/platform/{win32,linux}/` |
| Lecture des fichiers USB | `IFileBackend` (open, read, seek, close) lu par un fil d'E/S, puis AVIO de FFmpeg | `usb/io/buffered_reader.h`, `usb/audio/track_source.cpp` |
| Formats USB | Liste d'extensions et liste blanche des démultiplexeurs FFmpeg | `usb/library/formats.cpp`, `usb/audio/track_source.cpp` |
| Scan | `std::filesystem::directory_iterator` | `usb/library/scanner.cpp`, `usb/sources/folder_tools.cpp`, `usb/ui/local_cover.cpp` |
| Étiquettes | `TagLib::FileRef` ouvert par chemin | `usb/library/tag_reader.cpp` |
| Bibliothèque | SQLite | `usb/store/` |
| Spectre | FFTW (GPL) | `core/audio_spectrum_analyzer.cpp` |
| Égaliseur | DSP commun, réglages dans `egaliseur.json` et `egaliseur_preset.json` | `core/equalizer.*`, `plugins/common/gles_core/eq_overlay.*` |
| Questions d'installation | Langue, affichage (format, main, écran), finition, façade du tuner, pays, contact pour les pochettes | `installer/*.nsh`, `installer/debian/` |
| Dépendances | vcpkg : curl (SSL), nlohmann-json, fftw3, libwebp, ffmpeg (Windows), miniaudio, taglib, sqlite3, miniz, libsodium, json-schema-validator, sdl3, glm | `vcpkg.json` |
| Compilation croisée | Chaînes Debian ARM64 et ARMHF ; tests sautés en compilation croisée sans émulateur | `cmake/toolchains/`, `CMakeLists.txt` |

## 4. Hypothèses

- **[H1]** Le mode pile affiche les deux appareils (tuner, USB) superposés, dans une scène de 1920 × 680 au plus, réservé aux tablettes en paysage.
- **[H2]** La touche Bluetooth ouvre les réglages Bluetooth du système plutôt que la fenêtre de choix de sortie.
- **[H3]** Pas d'interface 2D de secours : tout appareil Android visé a OpenGL ES 2.0.
- **[H4]** Les partages SMB sont reportés ; les sources sont la clé USB et un dossier choisi du stockage du téléphone.
- **[H5]** Android 9 (API 28) au minimum : AAudio et les canaux de notification (API 26), mais aussi `getrandom` (libsodium) et `iconv` (TagLib), absents de la bibliothèque C avant l'API 28. Constat du jalon A0, qui relève le minimum de 26 à 28.
- **[H6]** Distribution par Google Play et par APK signé dans les releases GitHub, comme le setup Windows.
- **[H7]** Application en un seul module : tuner et USB dans le même APK, choisis au premier lancement comme sur bureau.
- **[H8]** Pas de publicité, pas de mesure d'audience, pas de compte utilisateur.
- **[H9]** Les touches de volume du téléphone règlent le volume multimédia du système ; le volume de la façade reste celui de l'application.

## 5. Architecture

### 5.1 Principe

Le code C++ reste unique. Android est une **nouvelle plateforme** au même titre que Windows et Linux : ce qui dépend du système passe derrière les interfaces existantes, et une couche Android (Kotlin, plus un peu de JNI) ne fait que ce que le C++ ne peut pas faire seul.

```text
┌─────────────────────────── APK ───────────────────────────┐
│ Kotlin                                                     │
│  CdplatActivity (dérive de SDLActivity)                    │
│  PlaybackService (service au premier plan, MediaSession)  │
│  StorageBridge (SAF, volumes, permissions)                 │
│  NetworkBridge (ConnectivityManager)                       │
│        ▲ JNI (cdpandroid::)                                │
├────────┼───────────────────────────────────────────────────┤
│ libmain.so (C++17, lié statiquement)                       │
│  hôte GLES ─ appareils tuner et USB ─ fenêtre égaliseur    │
│  cdp_radio_engine, cdp_usb_*, cdp_aac, cdp_ui_pack…        │
│  plateforme Android : chemins, réseau, AAC MediaCodec,     │
│  sources SAF, sortie AAudio (miniaudio)                    │
│  SDL3, FFmpeg, TagLib, SQLite, curl, libsodium…            │
└────────────────────────────────────────────────────────────┘
```

### 5.2 Réutilisation des modules

| Module | Sort sur Android |
|---|---|
| `cdp_gles_core`, `cdp_radio_gles_*`, `cdp_usb_surface`, rendu USB | Réutilisés tels quels |
| `cdp_ui_pack`, `cdp_ui_shared`, schémas, textes | Réutilisés ; le pack est lu dans les assets |
| `cdp_radio_engine`, `cdp_radio_ui`, `cdp_radio_surface` | Réutilisés ; `queryNetwork()` reçoit une implémentation Android |
| `cdp_usb_library`, `cdp_usb_store`, `cdp_usb_ui`, `cdp_usb_audio` | Réutilisés ; scan et ouverture des fichiers passent par l'abstraction de §10.3 |
| `cdp_usb_sources` | Nouvelle implémentation `IDeviceWatcher` et `IFolderPicker` pour Android |
| `cdp_aac` | Nouveau décodeur `mediacodec` dans la fabrique |
| `core/equalizer`, `core/volume_law.h` | Réutilisés |
| `core/audio_spectrum_analyzer` | Réutilisé ; FFTW remplacé ou conservé selon §15 |
| `core/platform_paths` | Branche Android |
| `core/plugin_loader` | Non utilisé : liaison statique (§5.3) |
| Lecteur de CD, Bluetooth, infrarouge, interfaces web | Non compilés |

### 5.3 Exigences d'architecture

- **EF-AND-01** Le code C++ commun n'est **pas dupliqué** : toute différence Android passe par une interface existante, une unité de compilation `*_android.cpp`, ou une branche `#if defined(__ANDROID__)` limitée à la couche plateforme.
- **EF-AND-02** Sur Android, les appareils et l'hôte sont **liés statiquement** dans `libmain.so`. Un registre remplace `findPlugin()` : la liste des appareils disponibles est connue à la compilation.
- **EF-AND-03** La couche Kotlin ne contient **aucune logique métier** : ni décision de lecture, ni mise en page, ni texte affiché. Les textes de la notification viennent des fichiers `ui/messages/*.json` par le C++.
- **EF-AND-04** Les appels JNI sont regroupés dans un module `platform/android/` avec une seule classe d'accès à `JNIEnv` (`SDL_GetAndroidJNIEnv()`), sans référence globale perdue.
- **ENF-AND-01** Un module Android ne doit pas casser la compilation des autres plateformes : la CI construit Windows, Debian x64 et Android à chaque commit.

## 6. Construction et livraison

- **EF-AND-05** Un preset CMake `android-arm64-release` (et `android-x86_64-debug` pour l'émulateur) utilise le NDK et vcpkg avec les triplets `arm64-android` et `x64-android`.
- **EF-AND-06** Un projet Gradle `android/` reprend le modèle Android de SDL3 ; il appelle CMake par `externalNativeBuild` et place le `.cdpack` dans les assets.
- **EF-AND-07** ABI livrées : `arm64-v8a` (obligatoire) et `x86_64` (émulateurs, Chromebook). `armeabi-v7a` seulement si la cible §4 l'exige **[À confirmer]**.
- **EF-AND-08** Les dépendances vcpkg sont les mêmes que sur bureau, sauf ANGLE (inutile) ; FFmpeg est construit pour Android avec les mêmes options restreintes (avcodec, avformat, swresample, sans décodeur AAC).
- **EF-AND-09** Le pack d'interface est signé à la construction comme sur bureau, avec la clé de développement par défaut ; la clé officielle n'est utilisée que par le script de publication (§14).
- **EF-AND-10** Un script `publish_android.ps1` (ou une option du script existant) produit l'AAB pour Google Play et l'APK signé pour les releases GitHub, avec `SHA256SUMS.txt`, et suit les mêmes règles que `publish_windows.ps1` : version tirée de `CMakeLists.txt`, commit poussé, notification des collaborateurs.
- **EF-AND-11** `versionName` vaut la version du projet (x.y.z) et `versionCode` en est dérivé (`x*10000 + y*100 + z`).
- **ENF-AND-02** Les bibliothèques natives sont alignées sur des pages de **16 Ko** (exigence de Google Play pour les cibles récentes).
- **ENF-AND-03** `targetSdk` suit l'exigence de Google Play en vigueur à la date de publication ; `minSdk` = 28 **[H5]**.
- **ENF-AND-04** Taille de l'APK `arm64-v8a` : 40 Mo au plus **[À mesurer]** ; les textures du pack sont en WebP comme sur bureau.

## 7. Application Android : activité et cycle de vie

- **EF-AND-12** L'activité principale dérive de `SDLActivity` ; elle est en plein écran immersif, sans barre d'état ni de navigation visibles hors geste de l'utilisateur.
- **EF-AND-13** Mise en arrière-plan (`onPause`/`onStop`) : le rendu s'arrête et le contexte OpenGL peut être perdu ; la **lecture continue** dans le service (§8). Au retour, l'hôte recrée les ressources GL (textures, maillages, programmes) sans relire la bibliothèque ni couper le son.
- **EF-AND-14** Rotation et changement de taille (multifenêtre, écran pliable) : la scène est recadrée par `Viewport::fit` sans redémarrer l'activité (`configChanges` déclarés) ; le format standard ou compact est choisi selon §9.2.
- **EF-AND-15** La touche ou le geste **Retour** ferme, dans l'ordre : la fenêtre ouverte (égaliseur, pays, recherche, liste), puis le mode pile ou la bascule en cours ; sinon l'application passe en arrière-plan sans arrêter la lecture. Un appui long sur Marche reste le moyen d'arrêter. Réalisation du jalon A1 (provisoire) : le Retour (touche `SDLK_AC_BACK`) ferme l'égaliseur ou, sinon, quitte l'application, faute de service d'arrière-plan avant le jalon A3.
- **EF-AND-16** Un arrêt de l'application par le système (mémoire) ne perd ni réglages ni position de lecture : ils sont enregistrés à chaque changement, comme sur bureau (reprise EF-PLY existante).

## 8. Lecture en arrière-plan et intégration au système

### 8.1 Service

- **EF-AND-17** Un service au premier plan de type `mediaPlayback` tient la lecture tant qu'un appareil joue ; il s'arrête quand l'appareil passe en pause depuis plus de 10 minutes ou en veille **[À confirmer]**.
- **EF-AND-18** Le moteur audio C++ ne dépend pas de l'activité : il vit dans le processus tant que le service tourne. L'activité ne fait que l'afficher.

### 8.2 Notification

- **EF-AND-19** La notification multimédia affiche le nom de la station (tuner) ou titre, artiste et pochette (USB), avec Précédent, Lecture/Pause, Suivant et Arrêt.
- **EF-AND-20** La permission de notification (Android 13 et plus) est demandée au premier lancement d'une lecture, avec une explication issue des fichiers de textes ; un refus n'empêche pas la lecture au premier plan.

### 8.3 MediaSession et focus audio

- **EF-AND-21** Une `MediaSession` publie l'état et les métadonnées ; les commandes du casque, de la montre, de l'écran de verrouillage et de la voiture sont transmises au moteur comme les touches de la façade.
- **EF-AND-22** Focus audio : perte définitive → pause ; perte passagère (appel) → pause puis reprise ; atténuation permise → volume réduit de moitié puis rétabli.
- **EF-AND-23** Débranchement du casque ou déconnexion Bluetooth (`ACTION_AUDIO_BECOMING_NOISY`) → pause immédiate.
- **EF-AND-24** Le tuner en direct n'annonce pas de durée ; le lecteur USB annonce durée et position pour la barre de progression du système.

## 9. Interface

### 9.1 Rendu et façades

- **EF-AND-25** Les façades du tuner (trois) et du lecteur USB, leurs finitions et leurs animations sont celles du pack, sans code de dessin propre à Android.
- **EF-AND-26** La touche CD est masquée sur Android ; la touche Bluetooth est également retirée de toutes les mises en page (décision : pas de Bluetooth piloté par l'application, EF-AND-69). Le masquage passe par le pack (élément `disabled` ou variante de mise en page), pas par du code.
- **EF-AND-27** La bascule tuner ↔ USB garde la séquence de la mini-chaîne ; elle est déclenchée par la touche de la façade (USB ou Tuner). En mode dynamique, les boîtiers ont l'épaisseur d'un smartphone, en proportion du grand côté de leur façade (`depth_ratio_telephone` de `commun/sequences.json`, 5 %), et non la profondeur d'un appareil de salon.

### 9.2 Formats et orientation

| Appareil et orientation | Format | Mode |
|---|---|---|
| Tablette paysage | Les deux appareils empilés (mode pile), chacun étendu en hauteur pour remplir l'écran | Pile |
| Téléphone paysage, écran de 2:1 ou plus | Disposition large 1080 × 480 (§9.3), étendue à la proportion de l'écran | Simple |
| Autre paysage (par exemple 16:9) | Standard 1024 × 600, étendu à la proportion de l'écran | Simple |
| Téléphone ou tablette portrait | Mise en page portrait 600 × 1024 (§9.3), étendue à la proportion de l'écran | Simple |

Décision de l'auteur du 2026-12-05 : l'empilement des deux appareils n'a lieu que sur une tablette en paysage ; partout ailleurs un seul appareil est affiché, à la proportion de l'écran (hypothèse H1 tranchée).

- **EF-AND-28** Le format est dynamique : à chaque changement de taille de la fenêtre (démarrage, rotation, multifenêtre), l'hôte choisit la forme (pile, large, standard, portrait) d'après le rapport de l'écran et le type d'appareil (`SDL_IsTablet()`), puis étend la scène à la proportion exacte de l'écran, de sorte que toute la surface disponible soit occupée. Le changement de forme ne coupe ni la station ni le morceau en cours. Le choix de la main (droite, gauche) est repris du bureau. Sur bureau, les variables `CDPLAT_IN3D_DYNAMIC=1` (active le mode dynamique), `CDPLAT_IN3D_WINDOW=LARGEURxHAUTEUR` (taille de la fenêtre) et `CDPLAT_IN3D_TABLET=1` (simule une tablette) permettent de l'essayer.
- **EF-AND-63** Adaptation à la proportion de l'écran (`plugins/common/gles_core/layout_fit.h`) : le format de base est agrandi dans une seule direction (`fitFormat`) ; les éléments sont ensuite déplacés sans jamais être déformés ni redimensionnés (`fitLayout`). Hauteur en plus : les rangées s'écartent régulièrement, la première restant en haut et la dernière en bas ; largeur en plus : la mise en page est centrée. Les vis suivent le coin le plus proche ; un élément posé dans une plaque ou un afficheur reste avec lui. Les touches, afficheurs et plaques gardent donc leur taille et leur proportion ; l'agrandissement vers l'écran vient du facteur d'échelle de la fenêtre, et les écarts ne font que croître (aucun recouvrement nouveau).
- **EF-AND-29** Encoches et coins arrondis : la scène est cadrée dans la zone sûre (`WindowInsets`), le fond de l'appareil remplissant le reste.

### 9.3 Mises en page portrait et large

- **EF-AND-30** Un nouveau format **portrait** de 460 × 1000 unités est ajouté au pack pour le tuner et le lecteur USB, sous la forme de nouveaux fichiers `ui/appareils/{tuner,usb}/portrait.json` validés par schéma, comme les formats existants. Il réutilise les types d'éléments existants (touches, afficheur, curseur ou bouton de volume…) ; seul le placement change. Le passage du portrait au paysage suit la rotation de l'écran (verrou de rotation du téléphone respecté) et change la façade sans arrêter la station ni le morceau en cours. Pour les petits écrans, les touches sont plus grandes (environ 120 × 110 unités, en quatre colonnes) ; l'essai sur bureau se fait par les variables de l'EF-AND-28. L'égaliseur du format portrait (EF-AND-66) défile horizontalement.
- **EF-AND-31** Le format portrait ajoute la valeur `portrait` à `SceneFormat` et aux tests de mise en page (pas de chevauchement, tailles minimales, textes non codés en dur), comme pour le format compact.
- **EF-AND-64** Une disposition **large** de 844 × 390 unités (`ui/appareils/{tuner,usb}/wide.json`, `LayoutShape::Wide`) sert aux téléphones allongés en paysage (rapport d'au moins 2:1) : afficheur à gauche, grosses touches à droite (environ 116 × 100 unités). Mêmes éléments et mêmes commandes que le format standard, sans touche CD ; les popups et l'égaliseur tiennent dans cette scène. Tests : `test_radio_wide_layout`, `test_usb_wide_layout`, `test_radio_wide_render`.
- **EF-AND-65** Les mises en page portrait et large sont contrôlées comme le format standard : éléments dans la scène, sans recouvrement, zones tactiles minimales, mêmes commandes, textes tirés des fichiers de messages. L'adaptation à une proportion quelconque (EF-AND-63) est contrôlée par `test_layout_fit` sur toutes les mises en page et un éventail de proportions d'écran : éléments dans la scène, sans recouvrement, tailles inchangées, ordre conservé.
- **EF-AND-66** Égaliseur au format portrait : les 31 colonnes ont une largeur de 46 unités et défilent horizontalement ; un glissé du doigt sur la bande située sous les curseurs fait défiler les colonnes (barre de défilement affichée), un glissé vertical sur une colonne règle le curseur. La bande suivie est centrée à l'ouverture, et le clavier la garde visible.
- **EF-AND-67** Styles d'égaliseur : un bouton « Styles » ouvre une liste de dix styles de musique (rock, pop, jazz, classique, danse, hip-hop, métal, blues, country, électro). Un appui applique la courbe (31 bandes, interpolées sur l'échelle des fréquences à partir de courbes de référence à 10 bandes), active l'égaliseur et enregistre les réglages. Les courbes sont embarquées (`core/equalizer.cpp`), donc disponibles hors ligne ; les noms viennent des fichiers de messages (`egaliseur.style.*`). Retour ou Échap ferme la liste avant la fenêtre.
- **ENF-AND-05** Le format portrait est soumis à l'auteur sur image avant validation **[À ajuster sur image]**.

### 9.4 Tactile

- **EF-AND-32** Toutes les commandes sont utilisables au doigt : zone de contact de 7 mm au moins (environ 44 dp), étendue au-delà du dessin de la touche si besoin, sans changer le rendu.
- **EF-AND-33** Les gestes existants (appui, appui long des mémoires, glissé des curseurs, molette de l'égaliseur) sont conservés ; la molette est remplacée par le glissé vertical dans l'égaliseur.
- **EF-AND-34** La saisie de texte (recherche par premières lettres) utilise le clavier de la façade, pas le clavier du système.
- **EF-AND-35** Retour haptique léger à l'appui d'une touche, désactivable dans les réglages.

## 10. Lecteur USB sur Android

### 10.1 Sources

- **EF-AND-36** Source **clé USB** : une clé en OTG est détectée à son branchement (événements de montage des volumes). Au premier branchement d'une clé, l'utilisateur accorde l'accès par le sélecteur du système (`ACTION_OPEN_DOCUMENT_TREE`, positionné sur la racine de la clé) ; l'autorisation est conservée (`takePersistableUriPermission`) et rattachée à l'identifiant du volume.
- **EF-AND-37** Source **dossier du téléphone** : l'utilisateur choisit un dossier par le même sélecteur ; c'est l'équivalent Android de la clé virtuelle (`IFolderPicker`). Réalisation du jalon A4 (provisoire) : `CdplatActivity` lance `ACTION_OPEN_DOCUMENT_TREE`, convertit l'identifiant du dossier en chemin de fichier (`primary:Musique` devient `/storage/emulated/0/Musique`, un volume amovible `/storage/<volume>/…`) et le code natif, appelé par JNI (`core/android_bridge.*`), le reçoit par `IFolderPicker::pick`.
- **EF-AND-38** Accès aux fichiers. Cible du cahier : aucune permission large, l'accès passant uniquement par les dossiers choisis (`DocumentsContract`, EF-AND-41 à EF-AND-44). Provisoire, tant que ces abstractions n'existent pas : le scan et la lecture se font par chemin de fichier, ce qui demande l'accès à tous les fichiers (`MANAGE_EXTERNAL_STORAGE` à partir d'Android 11, `READ_EXTERNAL_STORAGE` avant), demandé au premier choix d'un dossier. Cette permission est incompatible avec une diffusion sur Google Play et sera retirée avec le jalon A4.
- **EF-AND-39** Retrait de la clé : même comportement que sur bureau (arrêt propre, animation de retrait, fil d'E/S abandonné sans blocage), déclenché par l'événement de démontage.
- **EF-AND-40** L'animation d'insertion de la clé est jouée au branchement physique, une fois l'accès accordé.

### 10.2 Implémentations Android des interfaces existantes

| Interface | Implémentation Android |
|---|---|
| `IDeviceWatcher` | Volumes amovibles de `StorageManager`, événements de montage relayés par JNI |
| `IFolderPicker` | Sélecteur de dossier du système, résultat rendu de façon asynchrone |
| `IFileBackend` | Descripteur de fichier obtenu par `ContentResolver.openFileDescriptor(uri, "r")`, lu par `pread` |

### 10.3 Chemins et documents

- **EF-AND-41** Une abstraction `MediaLocation` remplace `std::filesystem::path` là où un fichier de la source est désigné : chemin natif sur bureau, URI de document plus chemin relatif d'affichage sur Android. La base SQLite stocke le chemin relatif, comme aujourd'hui.
- **EF-AND-42** Le parcours des dossiers (`scanner.cpp`, `folder_tools.cpp`, `local_cover.cpp`) passe par une interface `IDirectoryLister` : `std::filesystem` sur bureau, requêtes `DocumentsContract` (enfants d'un document, en une requête par dossier) sur Android.
- **EF-AND-43** La lecture des étiquettes passe par un `TagLib::IOStream` branché sur `IFileBackend`, au lieu de `TagLib::FileRef` par chemin.
- **EF-AND-44** Le décodage n'est pas modifié : il lit déjà par AVIO au-dessus de `IFileBackend` (`track_source.cpp`) ; seule la fabrique de backend change.
- **EF-AND-45** Les formats acceptés et la liste blanche des démultiplexeurs sont ceux du bureau (`formats.cpp`, `kFormats`).

### 10.4 Scan

- **ENF-AND-06** Scan initial de 10 000 titres sur clé USB 3 branchée en OTG : 3 minutes au plus sur un appareil de milieu de gamme **[À mesurer]** ; les premiers dossiers sont jouables avant la fin du scan (exigences de scan existantes).
- **ENF-AND-07** Un rescan incrémental sans changement : 20 s au plus pour 10 000 titres **[À mesurer]**.

### 10.5 Pochettes

- **EF-AND-46** Pochettes locales et en ligne (MusicBrainz, Cover Art Archive) comme sur bureau, cache dans `cacheDir()` Android ; l'adresse de contact exigée par MusicBrainz est demandée au premier lancement (§12) au lieu de l'installeur.

## 11. Tuner sur Android

- **EF-AND-47** Annuaire, pays, recherche, mémoires et lecture : code du tuner réutilisé sans changement fonctionnel.
- **EF-AND-48** `queryNetwork()` Android : type de liaison (Wi-Fi, Ethernet, **mobile**, hors ligne) et qualité du Wi-Fi par `ConnectivityManager`. La liaison mobile est ajoutée à `LinkType` et affichée avec un texte des fichiers de messages. Réalisation : `CdplatActivity.networkType()` et `wifiPercent()`, appelés par JNI (`core/android_bridge.*`) ; `/proc/net/wireless` est interdit aux applications Android.
- **EF-AND-68** HTTPS sur Android : OpenSSL n'a pas de magasin de certificats par défaut. libcurl est dirigée vers le magasin du système (`CURLOPT_CAPATH`, `core/curl_certificates.h` : `/apex/com.android.conscrypt/cacerts` à partir d'Android 14, sinon `/system/etc/security/cacerts`) ; FFmpeg est compilé avec OpenSSL (fonction `openssl` du paquet `ffmpeg` pour Android). Le répertoire du système porte des noms hachés à l'ancienne (`01419da9.0`) que la recherche par répertoire d'OpenSSL 3 ne retrouve pas : `SSL_CERT_DIR` est donc inopérant. Au démarrage, les certificats du système sont réunis dans un fichier PEM (`core/system_certificates.h`, `cacerts.pem` du dossier cache) que le lecteur passe à FFmpeg par son option `ca_file` (`SSL_CERT_FILE` le désigne aussi). La vérification des certificats n'est jamais désactivée. Sans cela, l'annuaire et les flux `https://` échouent et le tuner paraît hors ligne.
- **EF-AND-69** Disposition propre à Android, conforme aux maquettes (portrait 460 × 1000 et large 844 × 390, un fichier de maquette par appareil et par forme) :
  - ni touche Bluetooth, ni touche CD, ni plaque, ni vis, ni port USB : les onglets **USB** et **RADIO** (pastille allumée sur l'appareil en cours) et la touche de marche forment la rangée du haut ; l'onglet USB ouvre le choix de la source ;
  - **lecteur USB** : afficheur « riche » en lecture (ligne `PISTE 01/14` et format, pochette dans l'afficheur avec la légende `POCHETTE` quand il n'y en a pas, artiste, titre, album, témoins `RG`, spectre, progression avec temps écoulé et temps restant), liste **À SUIVRE** (numéro, titre, durée des pistes qui suivent), touches de lecture puis modes `ALÉA`, `RÉPÉT.`, `DOSS.` et `EQ`, touche muet, curseur de volume **horizontal** et valeur numérique du volume ; les autres écrans (navigation, sources, erreurs) gardent l'afficheur à matrice de points ;
  - **tuner** : vignette de la station dans l'afficheur (nom, titre sur deux lignes, détails, analyseur), huit mémoires en **tuiles** (numéro, vignette, nom abrégé en `…`, cadre en pointillés et « Libre » quand elle est vide, légende `MÉMOIRES · appui long = enregistrer`), touches de lecture, modes `RECH.`, `PAYS`, `GENRE` (première station du genre suivant de la bande) et `EQ`, même curseur de volume ; les trois façades partagent cette disposition, avec leurs couleurs et finitions ;
  - les textes viennent des fichiers de messages ; les popups du tuner (pays, recherche, décodeur) occupent la scène dans les deux formes (test `test_*_layout`, rendus `test_usb_android_render`, `test_radio_portrait_render`, `test_radio_wide_render`).
- **EF-AND-49** Sur liaison mobile, un réglage « Lecture sur réseau mobile » (activé par défaut) peut l'interdire ; dans ce cas l'afficheur l'indique et la lecture attend le Wi-Fi.
- **EF-AND-50** AAC : un décodeur `mediacodec` (NDK `AMediaCodec`, LC, HE-AAC et HE-AAC v2) est ajouté à la fabrique de `cdp_aac` et placé en tête de l'ordre par défaut sur Android. Le message « décodeur manquant » ne doit jamais apparaître sur un appareil certifié Google.
- **EF-AND-51** Certificats TLS : libcurl utilise un fichier de certificats embarqué dans l'APK (mis à jour à chaque version) ou le magasin du système **[À trancher, §17.2]**.
- **EF-AND-52** Changement de réseau en cours de lecture (Wi-Fi ↔ mobile) : reprise du flux sans action de l'utilisateur, avec la tolérance de coupure existante.
- **ENF-AND-08** Aucune requête réelle à Radio Browser dans les tests automatiques : annuaire factice et état isolé, comme sur bureau.

## 12. Réglages, premier lancement et données

- **EF-AND-53** Les questions posées par l'installeur sur bureau sont posées dans un **assistant de premier lancement** dessiné dans la scène (pas d'écran Android natif) : langue, appareil de départ, format et main, finition, façade du tuner, pays, adresse de contact pour les pochettes (facultative).
- **EF-AND-54** Ces réglages sont modifiables ensuite par un écran de réglages accessible depuis la façade (appui long sur Marche ou touche dédiée **[À confirmer]**).
- **EF-AND-55** Emplacements : `settingsDir()` = stockage interne de l'application (`SDL_GetPrefPath`), `cacheDir()` = dossier de cache Android ; les noms de fichiers (`usb.json`, `egaliseur.json`, `source.json`…) sont ceux du bureau.
- **EF-AND-56** Les réglages et la bibliothèque sont inclus dans la sauvegarde Android ; le cache des pochettes en est exclu.
- **EF-AND-57** Les variables d'environnement de test (`CDPLAT_IN3D_STATE_DIR`, `CDPLAT_IN3D_RADIO_SERVER`…) restent utilisables par les tests sur émulateur.

## 13. Son

- **EF-AND-58** Sortie du tuner (`AudioOutput`) et du lecteur USB (`IPcmOutput`) par miniaudio avec AAudio, repli OpenSL ES ; taux natif du périphérique pour l'USB, comme sur bureau.
- **EF-AND-59** L'égaliseur, le ReplayGain, la loi de volume et le spectre sont appliqués comme sur bureau. Le volume de la façade est le volume de l'application ; les touches de volume du téléphone règlent le volume multimédia du système **[H9]**.
- **EF-AND-60** Enchaînement sans blanc et changement de périphérique (casque branché, Bluetooth) sans coupure supérieure à 300 ms **[À mesurer]**.
- **ENF-AND-09** Latence de commande (appui sur Lecture/Pause → effet audible) : 150 ms au plus.

## 14. Pack d'interface et sécurité

- **EF-AND-61** Le `.cdpack` est lu dans les assets de l'APK ; sa signature est vérifiée au démarrage comme sur bureau. Un pack invalide affiche l'erreur existante et l'application ne démarre pas l'appareil concerné.
- **EF-AND-62** Le rechargement à chaud de l'interface (Ctrl+R) n'existe qu'en version de développement, depuis un dossier poussé par `adb`.
- **ENF-AND-10** La clé privée officielle n'est jamais dans le dépôt, l'APK ou les journaux ; elle est fournie au script de publication par variable d'environnement, comme sur bureau.
- **ENF-AND-11** Fichiers de la clé USB : non fiables (exigences de sécurité existantes) ; seuls les démultiplexeurs annoncés sont utilisés, et aucun fichier de la clé n'est exécuté ni chargé comme code.
- **ENF-AND-12** Réseau : HTTPS obligatoire sauf pour les flux radio en HTTP (déclarés par une configuration de sécurité réseau limitée aux flux audio) **[À confirmer]**.

## 15. Licences et Google Play

- **ENF-AND-13** FFTW est sous GPL : soit l'application entière est distribuée sous une licence compatible avec le code source publié, soit FFTW est remplacé par une FFT sous licence permissive (pffft ou kissfft) derrière l'interface de `audio_spectrum_analyzer` **[À trancher, §17.2]**.
- **ENF-AND-14** FFmpeg (LGPL) est livré en bibliothèques partagées dans l'APK, sans décodeur AAC ni composant GPL ; les avis de licence de `THIRD_PARTY.md` sont affichés dans l'écran « À propos ».
- **ENF-AND-15** Fiche Google Play : politique de confidentialité publiée (aucune donnée collectée ; requêtes vers Radio Browser, MusicBrainz et Cover Art Archive détaillées), formulaire de sécurité des données rempli en conséquence.
- **ENF-AND-16** Aucune donnée personnelle (adresse de contact comprise) ne quitte l'appareil, sauf l'adresse de contact dans l'en-tête des requêtes MusicBrainz, avec l'accord de l'utilisateur.

## 16. Exigences non fonctionnelles

### 16.1 Performances

- **ENF-AND-17** 60 images/s en lecture sur un appareil de milieu de gamme de 2023 ; 30 images/s au moins sur un appareil d'entrée de gamme **[À mesurer]**. La qualité basse existante est choisie automatiquement si la cadence tombe sous 30.
- **ENF-AND-18** Démarrage à froid jusqu'à la façade affichée : 3 s au plus **[À mesurer]**.
- **ENF-AND-19** Mémoire : 300 Mo au plus au premier plan, 120 Mo en arrière-plan avec rendu arrêté **[À mesurer]**.

### 16.2 Batterie

- **ENF-AND-20** Écran éteint, aucun rendu ni minuterie d'animation : seuls le décodage, le réseau et la sortie son tournent.
- **ENF-AND-21** Écran allumé et lecture en pause : la cadence de rendu tombe à celle des animations en cours (aucune image si rien ne bouge).

### 16.3 Robustesse

- **ENF-AND-22** Aucun blocage du fil principal (« L'application ne répond pas ») : les appels JNI vers le stockage et le réseau ne sont jamais faits sur le fil de rendu.
- **ENF-AND-23** Les plantages natifs sont consignés dans le journal de l'application (`runtime_log`) avec la pile, lisible depuis l'écran « À propos » et exportable.

### 16.4 Accessibilité

- **ENF-AND-24** Chaque touche de la façade a une description lue par TalkBack (texte issu des fichiers de messages), exposée par un arbre d'accessibilité virtuel au-dessus de la vue SDL **[À confirmer : version 1 ou suivante]**.

## 17. Tests, jalons et décisions

### 17.1 Tests et critères d'acceptation

- **ENF-AND-25** Les tests unitaires hors ligne des modules réutilisés (égaliseur, tuner, USB, pack, mises en page) tournent sur émulateur `x86_64` par `adb`, lancés par `ctest` avec un émulateur de compilation croisée ; ils doivent tous passer.
- **ENF-AND-26** Les tests de rendu tournent sur l'émulateur avec GPU ; les références sont celles du bureau, avec la tolérance du rendu logiciel.
- **ENF-AND-27** Nouveaux tests : backend de fichiers sur descripteur, lister de dossiers `DocumentsContract` (sur émulateur, dossier préparé), décodeur `mediacodec` sur flux AAC de test, mises en page portrait et large (chevauchements, tailles minimales, textes), adaptation à la proportion de l'écran (`test_layout_fit`), égaliseur en portrait et styles, retour arrière (§7).
- **ENF-AND-28** Scénarios manuels sur au moins un téléphone et une tablette réels : clé OTG branchée puis retirée en lecture, appel entrant, casque débranché, Bluetooth, passage Wi-Fi → mobile, écran éteint 30 minutes, rotation, multifenêtre.
- **ENF-AND-29** Une matrice de traçabilité est générée pour ce cahier par `tools/gen_traceability.py` (nouveau profil `android`).

### 17.2 Points à trancher

| Point | Choix proposés | Proposition |
|---|---|---|
| FFTW (GPL) | Garder et publier les sources ; ou remplacer par pffft | Remplacer : un seul module touché, licence plus simple sur Play |
| Certificats TLS | Fichier embarqué ; ou magasin du système | **Tranché** : magasin du système, pour libcurl et FFmpeg (EF-AND-68) |
| Volume | Volume de l'application ; ou volume du système synchronisé | Volume système piloté par la façade, plus naturel sur téléphone |
| Mode pile | Deux appareils ; ou supprimé sur Android | **Tranché (2026-12-05)** : deux appareils sur tablette paysage uniquement |
| Bluetooth | Masqué ; ou ouvre les réglages du système | Ouvre les réglages du système |
| Accès aux réglages | Appui long sur Marche ; ou touche dédiée | Touche dédiée près de la touche EQ |
| SMB | Version 1 ; ou plus tard | Plus tard |
| Hypothèses H1 à H9 | — | À confirmer une par une |

### 17.3 Jalons

| Jalon | Contenu | Critère de fin |
|---|---|---|
| A0 | Preset CMake, triplets vcpkg, compilation des bibliothèques sans interface | Tests hors ligne verts sur émulateur |
| A1 | Projet Gradle, `libmain.so`, hôte GLES, tuner affiché | Façade du tuner rendue, contacts fonctionnels |
| A2 | Son AAudio, réseau, AAC `mediacodec`, TLS | Flux MP3 et AAC joués |
| A3 | Service, notification, `MediaSession`, focus audio | Lecture écran éteint, commandes du casque |
| A4 | Lecteur USB : `IDirectoryLister`, `IFileBackend`, TagLib IOStream, volumes OTG | Bibliothèque de 10 000 titres scannée et jouée |
| A5 | Format portrait, assistant de premier lancement, réglages | Validation sur image par l'auteur |
| A6 | Licences, « À propos », fiche Play, script de publication | AAB accepté en test interne sur Google Play |

### 17.4 Risques

| Risque | Effet | Parade |
|---|---|---|
| Lenteur du Storage Access Framework | Scan long sur grosses bibliothèques | Requêtes groupées par dossier, scan incrémental, mesure dès A4 |
| Fabricants qui tuent les services | Lecture coupée en arrière-plan | Service `mediaPlayback` conforme, guide de réglage de l'économie d'énergie |
| Perte du contexte GL | Écran noir au retour | Recréation testée dès A1 (EF-AND-13) |
| Dépendance vcpkg qui ne compile pas pour Android | Retard de A0 | Port overlay dans `vcpkg-overlay/`, comme pour le bureau |
| Façades conçues pour le paysage | Mauvaise lisibilité en portrait | Format portrait dédié (§9.3), soumis sur image |
| Diversité des GPU | Défauts de rendu sur certains appareils | Qualité basse automatique, tests sur deux GPU différents |
