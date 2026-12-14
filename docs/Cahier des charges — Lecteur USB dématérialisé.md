# Cahier des charges — Lecteur USB dématérialisé

Dec 1, 2026 · @Frédéric OBELLIANNE · version 2.1, complétée à partir du code de CDPlat-in3D 3.1.0

## Comment lire ce document

Chaque exigence porte un identifiant (EF = fonctionnelle, ENF = non fonctionnelle) à citer dans le code, les commits et les tests. Les identifiants de la version 1 sont conservés ; les nouveaux prennent les numéros suivants.

Deux repères distinguent l'origine des ajouts :

- **[Décision D1…]** : choix fait par l'auteur (§14.1) ;
- **[P1…]** : proposition ajoutée en complétant le document, **à confirmer** (§14.2). L'auteur doit la confirmer ou la changer avant le jalon indiqué au §14.2.

En cas de contradiction entre ce document et le code existant, poser la question avant d'avancer (§13).

## 1. Contexte et objectifs

L'objectif est d'ajouter à CDPlat-in3D un lecteur de musique dématérialisée sur clé USB, en C++17 et OpenGL ES, pour Windows et Linux. Dans le rack virtuel, il se place au-dessus du tuner de web radios, lui-même au-dessus du lecteur de CD. Ce document s'adresse à une IA de développement de type Claude Sonnet.

Le nouvel appareil reprend la physionomie du lecteur de CD existant, mais sans disque. Le support est une clé USB :

- **physique** : une vraie clé USB branchée sur la machine ;
- **virtuelle** : un répertoire local ou un partage réseau SMB/NFS présenté comme une clé.

La clé contient des fichiers audio compressés, avec ou sans perte, ou non compressés (§5).

Objectifs mesurables :

1. Lire tout fichier audio d'un format de la section 5, depuis une clé physique ou virtuelle, sans blanc entre les pistes d'un même album.
2. Afficher artiste, album et titre pour au moins 95 % des pistes d'une bibliothèque rangée en « Artiste/Album/NN - Titre ». Les sources sont les tags, à défaut les noms de dossiers et de fichiers.
3. Afficher la pochette de l'album, trouvée sur MusicBrainz par une recherche sur le nom d'artiste et d'album.
4. Montrer l'insertion de la clé par une animation 3D dans le style de l'animation du tiroir CD.
5. Remplacer le bouton Éjecter par un bouton **Source** (choix d'un répertoire ou d'une clé USB).
6. Passer directement de chacun des trois appareils à l'un des deux autres **[Décision D4]**.
7. Régler le volume du lecteur de CD et du lecteur USB par un curseur vertical sur la façade **[Décision D5]**.

## 2. Périmètre, existant et hypothèses

### 2.1 Périmètre

La version 1 couvre la lecture locale et la lecture sur partage réseau monté par le système, avec identification, pochette, animation et reprise de lecture. Elle ne couvre ni l'édition de tags ni le streaming.

| Dans le périmètre (V1) | Hors périmètre |
| --- | --- |
| Clé USB physique : détection, montage déjà assuré par l'OS, retrait à chaud | Formatage ou écriture sur la clé |
| Clé virtuelle sur dossier local | Accès SMB/NFS sans montage système (libsmb2/libnfs) : prévu en V2 |
| Clé virtuelle sur partage SMB/NFS accessible par chemin (UNC sous Windows, point de montage sous Linux) | DLNA/UPnP, WebDAV, SFTP |
| Formats de la section 5 | WMA **[Décision D2]**, DSD, fichiers protégés par DRM |
| Identification par tags puis par noms de dossiers et de fichiers | Identification acoustique (empreinte Chromaprint/AcoustID) |
| Pochette : image intégrée, image du dossier, puis MusicBrainz par recherche texte | Recherche de pochette par identifiant de disque (réservée au lecteur de CD) |
| Aléatoire, répétition, navigation par dossiers, lecture sans blanc, ReplayGain, reprise | Listes de lecture enregistrées (M3U), égaliseur |
| Animation d'insertion et de retrait de la clé | Choix de la sortie audio : réservé au bouton Bluetooth du lecteur de CD |
| Bascule entre les trois appareils, interface 2D de secours **[P1]**, curseur de volume du lecteur USB et du lecteur de CD **[Décision D5]** | Migration du lecteur de CD et du tuner vers la nouvelle sortie audio **[Décision D3]** |

### 2.2 Ce qui existe déjà dans le code (état 3.1.0)

L'IA de développement vérifie ce tableau en lisant le code avant d'écrire.

| Élément | Emplacement | État et conséquence |
| --- | --- | --- |
| Contrats des appareils | `plugins/common/host/` : `IAppliance`, `IAppliance3d`, `IApplianceWeb`, `SourceSwitcher` | Le lecteur USB est un troisième appareil. `SourceSwitcher` ne sait que passer à « l'autre » appareil : à étendre (§9.2) |
| Hôtes | `plugins/host_gles/`, `plugins/host_web/` | Ils créent les appareils et la bascule. La place dans le rack est fixée par `stackOffset()` (CD en bas, tuner au-dessus) |
| Socle 3D | `plugins/common/gles_core/` : caméra, géométrie, peintre, textures, finitions, séquence, mini-chaîne | À réutiliser. **OpenGL ES 2.0** (ANGLE sous Windows) |
| Lecteur de CD | `plugins/player_champagne_gles/`, mise en page `plugins/player_champagne/ressources/ressources.json` (1024 × 600) | Référence de la façade. Il a déjà un bouton « tuner » en `[26, 86, 106, 32]` |
| Tuner | `radio/`, `plugins/radio_gles/`, `radio_web/`, mise en page `radio/ressources/webradio.json` | Modèle d'organisation à suivre : moteur, logique d'écran, mise en page commune à la 3D et à la 2D |
| Sortie audio | `src/AudioOutput.hpp` (bibliothèque `cdp_audio`) | **44,1 kHz, 16 bits, stéréo, fixes.** ALSA sous Linux, miniaudio sous Windows. Le lecteur USB a sa propre sortie (§5.2) **[Décision D3]** |
| Volume | `core/player_engine.cpp`, `src/AudioPlayer.cpp`, `radio/ui/` | **Le lecteur de CD n'a pas de volume.** Les commandes de télécommande volume + / − et muet sont traduites en `+`, `-` et `m`, que le moteur ne traite pas. Le tuner a son volume (0 à 100, pas de 2) et son bouton rotatif |
| Choix Bluetooth | `core/player_engine.cpp` (Linux, périphérique BlueALSA) | Le tuner ouvre aujourd'hui toujours le périphérique `default`. Pas de Bluetooth sous Windows |
| Analyseur de spectre | `core/audio_spectrum_analyzer.*` | À réutiliser ; vérifier son comportement à 48 kHz et au-delà |
| FFmpeg sous Windows | port de surcharge `vcpkg-overlay/ffmpeg`, compilé avec `--disable-everything` | **Aucun décodeur ni encodeur AAC** (test `test_codecs_fournis`). Formats à ajouter : §5.1 |
| Décodeurs AAC | `radio/decoders/` (`IAacDecoder`, `AacDecoderChain`) | Chargés à l'exécution depuis le système. À déplacer dans une bibliothèque commune (§5.3) |
| Pochettes | `plugins/common/cover_art_service.*` | Fichiers `cover_<MBID de release>.png/.jpg` dans le cache. **Aucune éviction, aucun index par artiste et album.** Une seule demande à la fois : la plus récente |
| MusicBrainz | `src/MusicBrainzClient.*` | Recherche par identifiant de disque. Limite d'une requête toutes les 1,1 s, propre à ce fichier. User-Agent sans donnée personnelle |
| Chemins, journal | `core/platform_paths.*`, `src/runtime_log.h` | Dossier de cache existant. **Aucun dossier de réglages utilisateur** ; journal sans rotation |
| Réglages d'installation | `finition.txt` et `webradio.conf` (dossier du programme ; `/etc/cdplat-in3d/` sous Linux) ; `installer/finition.nsh`, `tuner.nsh`, `installer/debian/` | Même principe pour le lecteur USB (§11.3) |
| Texte de l'afficheur | `core/font5x7.h` (ASCII), `toLcdAscii()` dans `plugins/common/text_utils.h` | L'afficheur matriciel n'affiche que l'ASCII (EF-UI-08) |
| Tests | `tests/`, mini-cadre `test_check.h`, `ctest` | 40 tests. Pas d'intégration continue |
| Absents du projet | TagLib, SQLite | Dépendances à ajouter |

### 2.3 Hypothèses

- **H1.** L'appareil est un nouveau module de la même application que le lecteur de CD et le tuner (un seul programme, un seul installeur). Ses sources sont séparées : il ne dépend d'aucun des deux autres appareils et ne partage avec eux que des bibliothèques communes. `test_dependencies` est étendu pour le vérifier. L'option CMake `CDP_BUILD_USB` (ON par défaut) permet de construire sans lui.
- **H2.** Les appareils sont empilés comme dans un rack, de bas en haut : lecteur de CD, tuner, lecteur USB. Chacun a sa façade et son boîtier. Au repos, un seul est affiché de face ; la pile se voit pendant les bascules (§9.2).
- **H3.** *(corrigée)* Le projet a déjà une bibliothèque audio commune, mais elle est figée en 44,1 kHz 16 bits. La V1 ajoute à côté une sortie en virgule flottante au taux natif, utilisée par le seul lecteur USB **[Décision D3]**. Le lecteur de CD garde sa sortie ; seul un gain de volume s'ajoute à son traitement **[Décision D5]**.
- **H4.** L'identification d'un partage SMB/NFS (identifiants, montage) relève de l'OS. L'application ne stocke aucun mot de passe en V1.
- **H5.** Un seul appareil joue à la fois. Quitter le lecteur USB arrête sa lecture, enregistre la position et libère la sortie audio, comme le font les deux autres appareils.
- **H6.** La V1 est acceptée sur Windows x64 et Linux x86-64. Le code ne doit rien contenir qui empêche la compilation pour Raspberry Pi et Orange Pi, mais leur recette n'en fait pas partie **[P2]**.

## 3. Architecture logicielle et pile technique

### 3.1 Modules

L'appareil se découpe en sept modules indépendants du rendu. Ils communiquent par une file d'événements, et seul le module Façade touche à OpenGL ES (ou à la page 2D).

| Module | Rôle | Bibliothèques |
| --- | --- | --- |
| SourceManager | Détecte les clés physiques, gère les clés virtuelles, signale insertion et retrait | Win32 `WM_DEVICECHANGE` ; libudev + `/proc/self/mountinfo` (Linux) |
| LibraryScanner | Parcourt la clé en tâche de fond, lit les tags, construit l'index | `std::filesystem`, TagLib 2.x |
| MetadataResolver | Fusionne tags et déductions dossiers/fichiers, attribue un score de confiance | `std::regex` (pas de nouvelle dépendance) |
| CoverService | Pochette intégrée, image du dossier, cache de pochettes commun, MusicBrainz + Cover Art Archive | libcurl, nlohmann/json, stb_image, libwebp |
| AudioEngine | Décodage, enchaînement sans blanc, ReplayGain, sortie audio | FFmpeg (libavformat, libavcodec, libswresample), décodeurs AAC du système, ALSA ou miniaudio |
| FacadeRenderer | Façade, afficheur matriciel, touches, animations | Socle `gles_core` ; page WebView en 2D |
| Store | Index, reprise de lecture, résultats des recherches de pochettes | SQLite 3 |

### 3.2 Schéma d'architecture

```text
 Clé physique ──┐
 Dossier local ─┼─> SourceManager ──> LibraryScanner ──> MetadataResolver
 Partage réseau ┘        │                  │                   │
                         │                  └────────┬──────────┘
                         │                           v
                         │                    Store (SQLite) <──> CoverService <──> MusicBrainz
                         │                           │                 │            Cover Art Archive
                         │  événements               │                 │
                         v                           v                 v
              ┌──────────────────── file d'événements ─────────────────────┐
              └───────────────┬──────────────────────────────▲─────────────┘
                              v                              │ événements
                 Logique d'écran + FacadeRenderer ──commandes──> AudioEngine ──> sortie audio
                        (3D ou 2D)
```

AudioEngine et FacadeRenderer ne se parlent que par commandes et événements.

### 3.3 Organisation des sources **[P3]**

| Dossier | Contenu |
| --- | --- |
| `usb/` | Moteur sans interface : sources, scan, métadonnées, pochettes, audio, stockage |
| `usb/platform/win32/`, `usb/platform/linux/` | Code propre à chaque système (ENF-10) |
| `usb/ui/` | Logique d'écran et modèle de vue, sans dépendance graphique |
| `usb/surface/` | Mise en page, contacts et contenu de l'afficheur, communs à la 3D et à la 2D |
| `usb/ressources/` | `usb.json` (mise en page et constantes), `usb_messages_fr.json` (textes) |
| `plugins/usb_gles/`, `plugins/usb_web/` | Façade 3D et page 2D |
| `cmake/usb.cmake` | Cibles du lecteur USB |

### 3.4 Règles de conception

- **Threads.** Rendu (principal), audio (temps réel), décodage, lecture des fichiers (E/S) et un pool de 2 à 4 workers pour le scan et le réseau. Le thread audio n'alloue pas de mémoire, ne prend pas de verrou bloquant et ne fait aucune entrée/sortie. Il lit un tampon circulaire sans verrou rempli par le thread de décodage. Avec ALSA, le « thread audio » est un thread dédié dont les écritures bloquantes sur le périphérique sont les seules attentes.
- **Lectures qui ne reviennent pas.** Une lecture sur un partage réseau perdu peut rester bloquée des dizaines de secondes sans pouvoir être interrompue. Le thread d'E/S est donc le seul à lire le fichier en cours ; le décodage reçoit ses blocs par une file avec délai d'attente. Un thread d'E/S bloqué peut être abandonné et remplacé. Ni le retrait d'une clé, ni la bascule, ni la fermeture du programme n'attendent sa fin.
- **Événements.** Une file thread-safe d'événements typés (`KeyInserted`, `KeyRemoved`, `ScanProgress`, `TrackChanged`, `CoverReady`…) est consommée une fois par image par le thread de rendu ; en 2D, par le thread de mise à jour de l'hôte.
- **Interfaces.** Chaque module expose une interface abstraite (`IAudioEngine`, `ICoverProvider`, `IDeviceWatcher`, `IFolderPicker`, `IPcmOutput`…) pour permettre les tests avec des doublures.
- **Licences et brevets.** FFmpeg est lié dynamiquement en LGPL (sans `--enable-gpl`). **Le programme n'embarque aucun code ni aucune bibliothèque soumis à une licence payante** : en particulier aucun décodeur AAC (§5.3). TagLib est en LGPL/MPL, miniaudio en domaine public ou MIT-0, SQLite en domaine public. Toute nouvelle dépendance est ajoutée à `THIRD_PARTY.md` et aux notes de version.
- **Construction.** CMake ≥ 3.21 (version du projet), dépendances par le manifeste `vcpkg.json` sous Windows (`taglib`, `sqlite3`, `stb`) et par les paquets de la distribution sous Linux. Vérifier à J1 que la version de TagLib disponible sur chaque cible est bien la 2.x. Compilateurs : MSVC 2022 et GCC ≥ 11 ou Clang ≥ 14.

## 4. Sources : clé USB physique et clé virtuelle

Une « clé » est une racine de fichiers. Elle a un identifiant stable, un nom affichable et un type : physique, dossier local ou réseau. Hors de SourceManager et du choix des tampons de lecture (EF-SRC-08), le reste de l'application ne distingue pas les trois types. L'animation utilise le même modèle de clé pour tous.

```cpp
struct UsbKey {
    std::string id;          // physique : numéro de série du volume ou UUID ; virtuelle : hash du chemin canonique
    std::string label;       // nom du volume ou nom du dossier, en UTF-8
    std::filesystem::path root;
    enum class Kind { Physical, LocalFolder, Network } kind;
    bool online;             // accessible en ce moment
};
```

### 4.1 Clé physique

- **EF-SRC-01.** Sous Windows, détecter l'arrivée et le retrait des volumes USB (`WM_DEVICECHANGE`, `DBT_DEVICEARRIVAL`/`DBT_DEVICEREMOVECOMPLETE`). Un volume est une clé si `GetDriveTypeW` renvoie `DRIVE_REMOVABLE`, ou s'il est sur un bus USB (certains disques et certaines clés se déclarent fixes ; à vérifier par `IOCTL_STORAGE_QUERY_PROPERTY`, `BusTypeUsb`). Les lecteurs sans média et les disques système sont ignorés. Les messages de volume sont diffusés aux fenêtres de premier niveau et non aux fenêtres « message-only » : le module utilise une fenêtre de premier niveau cachée, sur son propre thread. L'identifiant est le numéro de série retourné par `GetVolumeInformationW`.
- **EF-SRC-02.** Sous Linux, écouter libudev (sous-système `block`, `ID_BUS=usb`), puis attendre le point de montage dans `/proc/self/mountinfo` (2 s au plus après l'événement udev). L'identifiant est `ID_FS_UUID`. Si aucun montage n'apparaît, afficher « CLÉ NON MONTÉE » sans monter soi-même. La surveillance de `mountinfo` continue : un montage tardif insère la clé.
- **EF-SRC-03.** Au démarrage, énumérer les clés déjà présentes. La dernière clé utilisée est insérée automatiquement si elle est là. Sinon, aucune clé n'est insérée, même si d'autres sont présentes **[P4]**.
- **EF-SRC-04.** Sur retrait à chaud pendant la lecture : arrêt propre en moins de 200 ms, sans plantage, mémorisation de la position et animation de retrait (§10). Les lectures de fichier en cours doivent tolérer les erreurs d'entrée/sortie.
- **EF-SRC-12.** L'éjection demandée par le système doit réussir. À la demande de retrait (`DBT_DEVICEQUERYREMOVE` sous Windows), la lecture s'arrête et tous les fichiers et dossiers de la clé sont fermés. Sous Linux, aucun fichier ne reste ouvert quand la lecture est à l'arrêt et le scan terminé, pour que le démontage soit possible.
- **EF-SRC-13.** Une clé insérée pendant qu'un autre appareil est affiché, ou quand le lecteur USB est en veille, est prise en compte sans bascule, sans animation et sans son. Elle apparaît déjà en place quand on revient au lecteur USB. Si une clé était déjà insérée, la nouvelle est seulement ajoutée à la liste des sources **[P5]**.

### 4.2 Clé virtuelle

- **EF-SRC-05.** L'utilisateur crée une clé virtuelle en choisissant un dossier (bouton Source, §9.5). Elle porte le nom du dossier, modifiable.
- **EF-SRC-06.** Sous Windows, les chemins UNC (`\\serveur\partage\Musique`) et les lecteurs réseau mappés sont acceptés. Sous Linux, tout point de montage CIFS/NFS (fstab, `mount`, ou GVFS sous `/run/user/<uid>/gvfs`) est accepté. Le type `Network` est déduit du système de fichiers (`GetDriveTypeW == DRIVE_REMOTE`, `statfs` : `CIFS_MAGIC_NUMBER`, `SMB2_MAGIC_NUMBER`, `NFS_SUPER_MAGIC` ; un montage GVFS est traité comme réseau).
- **EF-SRC-07.** Les clés virtuelles sont enregistrées (8 au maximum) et restent dans la liste quand elles sont hors ligne, grisées. La disponibilité d'une clé réseau est testée en tâche de fond avec un délai de 3 s, jamais sur le thread de rendu. L'ajout d'une neuvième est refusé avec le message « 8 CLÉS AU MAXIMUM ».
- **EF-SRC-08.** Sur une clé réseau, les fichiers sont lus par blocs de 256 Ko au moins, avec 10 s de pré-chargement audio. Une coupure de moins de 10 s, survenant tampon plein, ne s'entend pas. Au-delà, la lecture se met en pause et affiche « RÉSEAU INDISPONIBLE ». Elle reprend à la même position sur appui sur Lecture, une fois le partage revenu.
- **EF-SRC-14.** Un dossier local supprimé ou renommé pendant son utilisation est traité comme un retrait de clé. Un partage réseau inaccessible ne l'est pas : la clé reste insérée, hors ligne.
- **EF-SRC-15.** Retirer une clé virtuelle de la liste n'efface aucun fichier. Son index et sa reprise sont supprimés du Store.

### 4.3 Scan

- **EF-SRC-09.** Le scan est progressif. La première piste est jouable avant la fin du scan, et l'afficheur indique « LECTURE CLÉ… n PISTES ». Il parcourt d'abord le dossier de la dernière piste écoutée.
- **EF-SRC-10.** Le scan ignore les fichiers et dossiers cachés, `System Volume Information`, `$RECYCLE.BIN`, `.Trash-*` et les fichiers `._*` (macOS). Il ne suit pas les liens symboliques ni les jonctions qui sortent de la racine, et ne repasse pas par un dossier déjà visité. Profondeur maximale : 8 niveaux.
- **EF-SRC-11.** L'index d'une clé est gardé en cache SQLite, par identifiant de clé et chemin relatif. À la réinsertion, seuls les fichiers dont la taille ou la date de modification a changé sont relus ; les fichiers disparus sont retirés de l'index.

## 5. Formats audio, décodage et sortie

### 5.1 Formats

FFmpeg ouvre et découpe tous les fichiers. Il décode tous les formats sauf l'AAC (§5.3). Le moteur convertit chaque piste en float 32 bits stéréo au taux d'échantillonnage de la sortie.

| Format | Extensions | Compression | Exigence | Décodage | À ajouter au FFmpeg fourni sous Windows |
| --- | --- | --- | --- | --- | --- |
| MP3 | .mp3 | Avec perte | Obligatoire | FFmpeg | — |
| FLAC | .flac | Sans perte | Obligatoire, jusqu'à 24 bits / 192 kHz | FFmpeg | — |
| AAC | .m4a, .mp4, .aac | Avec perte | Obligatoire | **Système ou utilisateur (§5.3)** | rien : aucun décodeur AAC |
| ALAC | .m4a, .mp4 | Sans perte | Obligatoire **[Décision D2]** | FFmpeg | décodeur `alac` |
| Ogg Vorbis | .ogg, .oga | Avec perte | Obligatoire | FFmpeg | — |
| Opus | .opus | Avec perte | Obligatoire | FFmpeg | — |
| WAV | .wav | Non compressé | Obligatoire | FFmpeg | décodeurs PCM (8 à 32 bits, entiers et flottants) |
| AIFF | .aif, .aiff | Non compressé | Obligatoire | FFmpeg | démultiplexeur `aiff`, décodeurs PCM gros-boutistes |
| WavPack | .wv | Sans perte | Souhaitable | FFmpeg | démultiplexeur `wv`, décodeur `wavpack` |
| Monkey's Audio | .ape | Sans perte | Souhaitable | FFmpeg | démultiplexeur `ape`, décodeur `ape` |
| WMA | .wma | Avec perte | **Hors V1 [Décision D2]** | — | — |
| DSD | .dsf, .dff | Sans perte | Hors V1 | — | — |

Les fichiers hors V1 sont ignorés par le scan. Le FFmpeg des distributions Linux contient déjà tous ces décodeurs.

- **EF-FMT-01.** Un fichier est retenu par son extension, puis validé par `avformat_open_input` au premier accès. Le contenu d'un `.m4a` ou `.mp4` (AAC ou ALAC) est déterminé à ce moment. Un fichier illisible est marqué « ILLISIBLE » dans l'index et sauté sans arrêter la lecture. Un `.mp4` sans piste audio est ignoré. Après 5 fichiers illisibles à la suite, la lecture s'arrête avec le message « FICHIERS ILLISIBLES ».
- **EF-FMT-03.** Mono → stéréo par duplication. Multicanal → stéréo par mixage descendant standard de libswresample.
- **EF-FMT-04.** Les délais d'encodeur et le remplissage final sont retirés pour permettre l'enchaînement sans blanc : en-têtes LAME/Xing pour le MP3, `iTunSMPB` ou liste de montage MP4 pour l'AAC, pre-skip pour l'Opus. FFmpeg expose une partie de ces valeurs (`AV_FRAME_DATA_SKIP_SAMPLES`, `initial_padding`) ; pour l'AAC, voir EF-FMT-09.
- **EF-FMT-05.** Le déplacement dans la piste (seek) doit être précis à 100 ms près, y compris sur un MP3 à débit variable. Le décodage reprend un peu avant la position demandée et les échantillons en trop sont jetés.
- **EF-FMT-06.** L'afficheur montre le format, le débit, la fréquence et la résolution de la source (ex. « FLAC 24/96 », « MP3 320 kbps »).
- **EF-FMT-07.** Le test `test_codecs_fournis` reste vrai : aucun décodeur ni encodeur AAC, aucun encodeur. Il vérifie en plus la présence des décodeurs ajoutés. `publish_windows.ps1` continue de le lancer sur les DLL du paquet.

### 5.2 Sortie audio

- **EF-FMT-02.** *(révisée selon D3)* Le lecteur USB utilise une nouvelle sortie commune, `IPcmOutput`, ajoutée à `cdp_audio` : stéréo en virgule flottante, au taux natif du périphérique (48 kHz si le système n'en annonce pas). Elle s'appuie sur les mêmes bibliothèques que la sortie existante : miniaudio sous Windows, ALSA sous Linux. Elle est ouverte à la mise en marche du lecteur USB et n'est **jamais rouverte pour un changement de format de fichier**. Le rééchantillonnage se fait avec libswresample. `AudioOutput` et le tuner ne sont pas modifiés dans leur traitement du son ; le lecteur de CD ne reçoit en plus que le gain de volume (EF-VOL-06).
- **EF-FMT-10.** La sortie est libérée à la mise en veille et à la bascule vers un autre appareil, avant que celui-ci n'ouvre la sienne (ALSA peut réserver le périphérique en exclusivité). La libération prend au plus 3 s, comme pour le tuner.
- **EF-FMT-11.** Seul le bouton Bluetooth du lecteur de CD choisit la sortie. Le lecteur USB ouvre le périphérique ainsi choisi : le nom du périphérique courant est exposé par `cdp_audio`, sans dépendance au lecteur de CD. Si ce périphérique disparaît, ou si la sortie par défaut du système change pendant la lecture, la sortie est rouverte sans arrêter la lecture (coupure ≤ 500 ms) ; en cas d'échec, pause et message « SORTIE AUDIO INDISPONIBLE ». Sous Windows, sans Bluetooth dans l'application, la sortie suit le périphérique par défaut. Vérifier que le périphérique BlueALSA accepte le format demandé, avec la conversion d'ALSA au besoin.

Le suivi par le tuner du choix Bluetooth, et la migration du lecteur de CD et du tuner vers `IPcmOutput`, feront l'objet d'une version ultérieure **[Décision D3]**.

### 5.3 AAC **[Décision D2]**

- **EF-FMT-08.** L'AAC est décodé par les mêmes décodeurs que le tuner, chargés à l'exécution : Media Foundation ou le FFmpeg installé par l'utilisateur sous Windows ; `libavcodec`, `libfdk_aac` ou GStreamer sous Linux. Le code de `radio/decoders/` est déplacé dans une bibliothèque commune (`plugins/common/aac/`, cible `cdp_aac`) ; les tests du tuner restent verts. Les réglages `decodeurs_aac` et `ffmpeg_aac_dossier` de `webradio.conf` s'appliquent aux deux appareils.
- **EF-FMT-09.** L'enchaînement sans blanc impose deux ajouts. (a) `IAacDecoder` reçoit une méthode de vidange (`drain`) qui rend les derniers échantillons ; elle n'existe pas aujourd'hui. (b) Le délai d'amorçage et le remplissage final sont lus par le programme et retirés du PCM. Chaque décodeur peut ajouter ou retirer son propre retard : il est mesuré pour chacun avec un fichier de référence, et compensé. Si un décodeur ne permet pas de tenir le critère du §12, le signaler à l'auteur avec la mesure.
- **EF-FMT-12.** Sans décodeur AAC utilisable, les pistes AAC sont sautées et marquées « DÉCODEUR AAC ABSENT » (état non mémorisé : elles sont réessayées au lancement suivant). Un popup explique, comme celui du tuner, quoi installer aux frais éventuels de l'utilisateur (textes de `messages_decodeurs.json`). Les autres formats restent lisibles.

## 6. Identification de l'artiste, de l'album et du titre

Chaque champ est résolu indépendamment, dans l'ordre suivant : tags, puis nom du dossier, puis nom du fichier. La première source non vide l'emporte. La source retenue et un score de confiance (0 à 100) sont stockés avec chaque champ. Pour le **titre** et le **numéro de piste**, le nom du dossier ne s'applique pas.

**Champs résolus.** Artiste de l'album, artiste de la piste, album, titre, numéro de piste, numéro de disque, année, genre, durée. La durée vient du fichier audio, pas des noms.

- **EF-ID-01. Tags (confiance 100).** Lecture TagLib de ID3v1/ID3v2.3/ID3v2.4, Vorbis Comments (FLAC, Ogg, Opus), atomes MP4, APEv2 et blocs INFO ou ID3 des WAV et AIFF. Le champ `ALBUMARTIST` (`TPE2`, `aART`) prime sur `ARTIST` pour regrouper les albums. Un tag annoncé en Latin-1 mais contenant de l'UTF-8 valide est lu en UTF-8 ; un tag annoncé en UTF-8 contenant des séquences invalides est lu en Latin-1.
- **EF-ID-02. Nom des dossiers (confiance 70).** Le dossier parent donne l'album, le grand-parent l'artiste, sauf si le grand-parent est la racine de la clé. Motifs reconnus dans le nom du dossier parent : `Artiste - Album`, `Artiste - Album (2001)`, `Artiste - 2001 - Album`, `[2001] Album`. Si le parent suit un motif qui contient un artiste, cet artiste prime sur le nom du grand-parent (cas `Musique/Artiste - Album/…`). Une piste placée à la racine ne tire rien des dossiers.
- **EF-ID-03. Sous-dossiers de disque.** Un dossier nommé `CD1`, `CD 2`, `Disc 1`, `Disque 2` (insensible à la casse) donne le numéro de disque. L'album est alors lu un niveau plus haut.
- **EF-ID-04. Nom du fichier (confiance 50).** Motifs essayés dans cet ordre, sans l'extension :

| Motif | Exemple | Résultat |
| --- | --- | --- |
| `NN - Artiste - Titre` | `03 - Miles Davis - So What` | piste 3, artiste, titre |
| `D-NN Titre` ou `DNN - Titre` | `2-05 Blue in Green` | disque 2, piste 5, titre |
| `NN - Titre`, `NN. Titre`, `NN_Titre`, `NN Titre` | `07. Flamenco Sketches` | piste 7, titre |
| `Artiste - Titre` | `Nina Simone - Feeling Good` | artiste, titre |
| `Titre` | `Feeling Good` | titre seul |

`NN` désigne 1 ou 2 chiffres. La forme `DNN` (3 chiffres, D de 1 à 9) n'est lue « disque + piste » que si au moins deux fichiers du dossier la suivent ; sinon les chiffres font partie du titre **[P6]**. Un nombre de 4 chiffres n'est jamais un numéro de piste.

- **EF-ID-05. Normalisation.** Avant analyse : les `_` deviennent des espaces ; les `.` aussi, **seulement si le nom ne contient aucune espace** (pour garder « R.E.M. » ou « Mr. Tambourine Man ») ; les espaces multiples sont réduits ; les mentions entre crochets de type `[FLAC]`, `[320]`, `[WEB]` sont retirées (une année entre crochets est conservée pour le motif `[2001] Album`) ; une année de 1900 à 2099 entre parenthèses est extraite vers le champ année. La casse d'origine est conservée. Le motif `NN. Titre` est reconnu avant le remplacement des points.
- **EF-ID-06. Cohérence d'album.** Les pistes d'un même dossier (disques réunis) qui partagent un album mais ont plusieurs artistes forment une compilation : l'artiste de l'album devient « Artistes divers », sauf si `ALBUMARTIST` est renseigné.
- **EF-ID-07. Valeurs de repli.** Sans artiste : « Artiste inconnu ». Sans album : le nom du dossier ; à la racine, le nom de la clé. Sans titre : le nom du fichier sans extension. Sans numéro : ordre alphabétique naturel des fichiers (`2` avant `10`).
- **EF-ID-08. Tri.** Albums triés par artiste de l'album puis année, pistes par disque puis numéro. La comparaison ignore la casse, les accents et les articles initiaux « The », « Le », « La », « Les », « L' ». La suppression des accents utilise une table des lettres latines accentuées ; les autres écritures sont comparées par point de code.

Le module `MetadataResolver` est une fonction pure : chemins et tags des pistes d'un dossier → métadonnées résolues (le dossier entier est nécessaire pour EF-ID-04, 06 et 07). Il doit être couvert par une table d'au moins 40 cas de test (§12).

## 7. Pochettes : recherche par nom sur MusicBrainz

La pochette en ligne est trouvée par une recherche texte artiste + album sur MusicBrainz, puis téléchargée depuis Cover Art Archive. Ce mécanisme n'utilise jamais l'identifiant de disque du lecteur de CD. Deux sources locales, gratuites et hors ligne, sont essayées avant.

### 7.1 Ordre de recherche (EF-COV-01)

1. Image intégrée aux tags (`APIC` type 3 « Front cover », `METADATA_BLOCK_PICTURE`, `covr`), via TagLib.
2. Image dans le dossier de l'album : `cover`, `folder`, `front`, `album`, `AlbumArt*` (`.jpg`, `.jpeg`, `.png`, `.webp`), insensible à la casse. À défaut, la plus grande image du dossier si elle est à peu près carrée (rapport 0,8 à 1,25).
3. Cache de pochettes commun avec le lecteur de CD, puis MusicBrainz par recherche texte et Cover Art Archive.
4. Pochette générique de l'appareil, avec artiste et album écrits dessus.

Un réglage permet de désactiver les étapes 1 et 2 si l'on veut toujours la pochette MusicBrainz.

Aucune recherche en ligne n'est faite pour « Artiste inconnu ». Pour « Artistes divers », la requête porte sur l'album seul, et le résultat doit être une compilation.

### 7.2 Recherche MusicBrainz

- **EF-COV-02. Requête.** `GET https://musicbrainz.org/ws/2/release-group/?query=releasegroup:"<album>" AND artist:"<artiste>"&fmt=json&limit=10`. Les caractères spéciaux Lucene (`+ - && || ! ( ) { } [ ] ^ " ~ * ? : \ /`) sont échappés, puis la requête est encodée en URL. Album et artiste viennent de la section 6, après retrait des suffixes `(Remastered)`, `(Deluxe Edition)`, `[Disc 1]`.
- **EF-COV-03. Choix du résultat.** Pour chaque résultat, calculer une similarité normalisée pour le titre et pour l'artiste : `1 − distance de Levenshtein / longueur de la plus longue chaîne`, sur les chaînes sans casse ni accents. Retenir le meilleur résultat si le `score` MusicBrainz ≥ 85 et les deux similarités ≥ 0,85. Bonus de départage : type primaire `Album`, puis année identique. Sans résultat retenu, tenter une seconde requête sur `release` (`release:"<album>" AND artist:"<artiste>"`) avec bonus si le nombre de pistes correspond.
- **EF-COV-09. Recherche élargie pour le dématérialisé.** Les noms tirés des dossiers et des fichiers sont moins fiables que ceux d'un CD. Si les deux requêtes précédentes échouent, essayer dans cet ordre et s'arrêter au premier résultat retenu : (a) requête sans guillemets, en recherche floue (`album~ AND artist~`) ; (b) album seul, puis filtrage local sur une similarité d'artiste ≥ 0,85 ; (c) recherche `recording` sur le titre de la première piste et l'artiste, puis choix de la release qui contient le plus de titres de l'album local (au moins 3 titres ou 60 % en commun). Chaque essai respecte la limite d'une requête par seconde. **Au plus 7 requêtes de recherche par album [P7]** : les 4 premières, puis pour (c) la recherche des enregistrements et au plus 2 lectures de la liste des pistes d'une release. (La version 1 fixait 5, ce qui ne permettait pas de comparer les titres en (c).) Les téléchargements d'images ne sont pas comptés.
- **EF-COV-04. Image.** `GET https://coverartarchive.org/release-group/<mbid>/front-500` (ou `/release/<mbid>/front-500` si une release a été retenue). Suivre la redirection 307. Si la miniature n'existe pas (404), retenter sans suffixe de taille. L'image est réduite à 512 × 512 au plus côté client, sans la déformer, avant l'enregistrement. Téléchargement limité à 20 Mo ; l'image enregistrée respecte la limite de 8 Mo du cache existant.
- **EF-COV-05. Règles d'usage.** Les requêtes du lecteur USB portent l'en-tête `User-Agent: CDPlat-in3D/<version> ( <contact> )`. Au plus 1 requête par seconde vers musicbrainz.org, via une file unique. **Cette file est commune avec le lecteur de CD** : la limite existante de `MusicBrainzClient` est déplacée dans une bibliothèque commune, une recherche pouvant encore être en cours après une bascule. Une réponse 503 déclenche un délai exponentiel (2, 4, 8 s, puis abandon). MusicBrainz limite chaque adresse IP à environ une requête par seconde et exige un User-Agent permettant de contacter l'éditeur ([limites de débit](https://musicbrainz.org/doc/MusicBrainz_API/Rate_Limiting)).
- **EF-COV-10. Adresse de contact.** L'adresse e-mail placée dans le User-Agent est demandée pendant l'installation, à la même étape que le choix de la finition de façade, avec une phrase disant à quoi elle sert et qu'elle est envoyée à MusicBrainz et Cover Art Archive. Le champ peut rester vide. Elle est validée (forme `nom@domaine`, sans espace ni caractère de contrôle), stockée dans les réglages (§11.3) et jamais journalisée. Exemple : `User-Agent: CDPlat-in3D/1.0 ( frederic@exemple.fr )`. Sans adresse, la recherche MusicBrainz est désactivée : seuls le cache et les images locales servent, et l'afficheur indique une seule fois « POCHETTES EN LIGNE : ADRESSE REQUISE ». Si l'installation ne l'a pas demandée, un popup l'explique au premier lancement du lecteur USB et indique le fichier de réglages à modifier ; il n'y a pas de saisie de texte sur la façade **[P8]**. Le User-Agent du lecteur de CD et du tuner reste sans donnée personnelle.

### 7.3 Cache, hors ligne et affichage

- **EF-COV-06. Cache commun avec le lecteur de CD.** *(précisée)* Les pochettes sont enregistrées dans le cache existant, avec ses fonctions `saveCover` et `loadCachedCover` (PNG ou JPEG, WebP converti en PNG). Nom : `cover_<MBID de release>` comme aujourd'hui, ou `cover_rg-<MBID>` pour un release-group. Le cache existant n'indexe que par MBID : ajouter un **index commun** clé texte → nom de fichier, la clé étant `sha1(artiste normalisé|album normalisé)`. Le lecteur de CD y inscrit lui aussi chaque pochette dont il connaît l'artiste et l'album : c'est ce qui garantit qu'un album déjà vu en CD n'est pas retéléchargé. L'index est un fichier géré par une bibliothèque commune, pour que le lecteur de CD ne dépende ni de SQLite ni du lecteur USB **[P9]**. Il n'y a pas d'éviction en V1, le cache actuel n'en ayant pas. Le cache est consulté avant toute requête réseau. Les résultats de recherche, échecs compris, sont gardés dans le Store (cache négatif de 30 jours). Un échec dû au réseau ou à un 503 n'est pas mis en cache négatif. Une pochette déjà en cache s'affiche en moins de 50 ms.
- **EF-COV-07. Hors ligne.** Sans réseau, la recherche MusicBrainz est sautée sans message d'erreur (le cache reste utilisé). Elle est retentée au prochain affichage de l'album une fois le réseau revenu.
- **EF-COV-08. Affichage.** La pochette s'affiche dans la vignette de façade avec un fondu de 300 ms. Les recherches sont lancées d'abord pour l'album en cours, puis pour les albums voisins dans la navigation (au plus 2 de chaque côté). Le lecteur USB a sa propre file à priorités : `CoverArtService` ne traite que la dernière demande et ne convient pas pour cela.

### 7.4 Enrichissement de toute la bibliothèque (issue #24)

- **EF-COV-11. Tâches persistantes.** Dès qu'un album d'une source est connu (scan progressif compris), il devient une **tâche d'enrichissement** gardée dans le Store (table `cover_jobs`, schéma 3), identifiée par `sha1(artiste normalisé|album normalisé)` comme l'index commun. Deux dossiers du même album donnent une seule tâche. Les albums « Artiste inconnu » ou sans titre n'en donnent pas. Une tâche est **close** quand la pochette est trouvée (cache commun compris) ou quand son absence est établie (recherche sans résultat, cache négatif) ; elle est alors gardée avec le nom de la pochette dans le cache et les informations de MusicBrainz (titre et année de la sortie retenue). Les étiquettes du fichier restent prioritaires : ces informations ne remplacent aucune étiquette.
- **EF-COV-12. Rang 2.** Les tâches à faire sont confiées au `CoverService` au **rang 2**, dans l'ordre de la bibliothèque, sans limite de nombre. Ce rang ne passe jamais devant l'album en cours (rang 0) ni les voisins de la navigation (rang 1) : l'album sélectionné dans une source nouvelle est donc traité aussitôt. Un résultat de n'importe quel rang clôt la tâche de l'album. Les règles EF-COV-05 (file commune, 1 requête par seconde) et EF-COV-10 (adresse de contact) s'appliquent sans changement.
- **EF-COV-13. Nouveautés seulement et reprise.** Une tâche close n'est jamais redemandée : aux lancements suivants, seules les nouveautés coûtent des requêtes. Les tâches restées à faire (programme arrêté, réseau coupé, adresse absente) reprennent au démarrage, à la saisie de l'adresse de contact, et toutes les 10 minutes quand le réseau a manqué. Une nouvelle source s'ajoute à la file en cours sans l'interrompre.
- **EF-COV-14. Déclinaisons d'images.** Chaque pochette du cache est gardée en 512 pixels au plus (référence, EF-COV-04) et en déclinaisons de 128 et 256 pixels (`cover_<…>_128.png`, `cover_<…>_256.png`), jamais agrandies. Une façade charge la plus petite déclinaison qui couvre sa taille d'affichage (`coverSideFor`). Une déclinaison disparue est recréée depuis la référence, sans réseau.
- **EF-COV-15. Sans gêner la lecture.** Les accès au Store de l'enrichissement se font sur un fil dédié, jamais sur le fil de rendu ni sur le fil audio ; le réseau et les images restent sur le fil du `CoverService`. Le modèle de vue expose l'avancement (`coverJobsDone` sur `coverJobsTotal`).

Cover Art Archive répond par une redirection 307 vers l'image ou la miniature 250, 500 ou 1200 px, et par 404 si aucune image de face n'a été choisie ([API Cover Art Archive](https://musicbrainz.org/doc/Cover_Art_Archive/API)).

## 8. Lecture : modes, navigation, enchaînement, volume et reprise

La lecture porte sur une **portée** : un album, un artiste ou la clé entière. La portée est choisie dans la navigation (par défaut : la clé entière). Une file de lecture est construite à partir d'elle et des modes actifs. Pendant le scan, les nouvelles pistes de la portée sont ajoutées à la file sans changer l'ordre de celles déjà jouées.

### 8.1 Navigation par dossiers

- **EF-PLY-01.** La navigation affiche dans l'afficheur matriciel l'arborescence logique Artistes → Albums → Pistes, construite à partir des métadonnées. Une vue « Dossiers » montre l'arborescence physique de la clé. La touche NAVIG. fait défiler : Artistes → Dossiers → carrousel des pochettes (§9.8) → retour à l'écran de lecture.
- **EF-PLY-02.** Touches en navigation : Préc./Suiv. déplacent la sélection, Lecture valide (entre dans un niveau ou lance la lecture), Stop remonte d'un niveau, et quitte la navigation depuis le premier. La molette de la souris et les quatre flèches du clavier déplacent la sélection ; Entrée valide, Retour arrière remonte. Une saisie au clavier saute à la première entrée qui commence par ces lettres (la saisie est oubliée après 1,5 s sans frappe). **En navigation, les lettres et l'espace servent à cette saisie : les raccourcis M, S, N, A, R et G sont inactifs.**
- **EF-PLY-03.** Sans action pendant 8 s, l'afficheur revient à l'écran de lecture. La pochette de l'élément sélectionné s'affiche pendant la navigation.
- **EF-PLY-14.** Lancer la lecture depuis un niveau fixe la portée : « TOUT L'ARTISTE » (première entrée de la liste de ses albums) donne l'artiste, un album ou l'une de ses pistes donne l'album, « TOUTE LA CLÉ » (première entrée de la liste des artistes) donne la clé. Dans la vue Dossiers, la portée est le dossier choisi et ses sous-dossiers.

### 8.2 Modes

| Mode | Valeurs (valeur par défaut en premier) | Comportement |
| --- | --- | --- |
| Aléatoire | Arrêté · Pistes · Albums | Mélange de Fisher-Yates sans répétition jusqu'à épuisement de la portée. En mode Albums, l'ordre des albums est mélangé mais leurs pistes restent dans l'ordre. |
| Répétition | Arrêtée · Piste · Portée | Piste : rejoue la piste en cours. Portée : reprend au début de la portée (un nouveau mélange en mode aléatoire). |
| ReplayGain | Auto · Piste · Album · Arrêté **[P10]** | Auto = Piste en aléatoire Pistes, Album sinon. |

- **EF-PLY-04.** Préc. pendant les 3 premières secondes d'une piste revient à la piste précédente. Après 3 s, il revient au début de la piste. Un appui long (≥ 600 ms) sur Préc./Suiv. fait une avance ou un retour rapide à ×8 ; le son est coupé pendant le déplacement et le compteur suit **[P11]**.
- **EF-PLY-15.** Stop arrête la lecture et revient au début de la piste en cours ; un second Stop revient au début de la portée. À la fin de la portée sans répétition, la lecture s'arrête au début de la portée.
- **EF-PLY-16.** Changer un mode ne coupe pas la piste en cours : la file des pistes suivantes est reconstruite. Si la piste suivante était déjà en cours de décodage (EF-PLY-05), ses échantillons pas encore joués sont retirés du tampon.

### 8.3 Volume

- **EF-PLY-17.** *(révisée selon D5)* Le volume va de 0 à 100 (80 par défaut), appliqué dans le moteur du lecteur USB sans toucher au volume du système. Il se règle par le curseur vertical de la façade (§9.7). Il est mémorisé par clé (EF-PLY-11) : à l'insertion d'une clé connue, le curseur prend sa valeur ; une clé inconnue garde le volume en cours.

### 8.4 Lecture sans blanc (gapless)

- **EF-PLY-05.** Le décodeur ouvre la piste suivante 10 s avant la fin de la piste en cours. Il pousse ses échantillons à la suite dans le même tampon circulaire, sans silence ni réouverture du périphérique.
- **EF-PLY-06.** Si les deux pistes n'ont pas le même taux d'échantillonnage, le rééchantillonneur est vidé puis reconfiguré à la frontière exacte, sans clic ni perte des derniers échantillons.
- **EF-PLY-07.** Le changement de piste affiché (titre, pochette, compteur) est synchronisé sur l'échantillon réellement joué, pas sur l'échantillon décodé (écart ≤ 50 ms), en tenant compte de la latence de la sortie.

### 8.5 ReplayGain

- **EF-PLY-08.** Lire `REPLAYGAIN_TRACK_GAIN`, `REPLAYGAIN_ALBUM_GAIN` et les crêtes (`_PEAK`) : Vorbis Comments, ID3v2 `TXXX`, APEv2, atomes MP4 `----:com.apple.iTunes`. Pour l'Opus, lire `R128_TRACK_GAIN`/`R128_ALBUM_GAIN` (Q7.8, référence −23 LUFS) et ajouter 5 dB pour s'aligner sur la référence ReplayGain. Vérifier que le gain d'en-tête Opus appliqué par le décodeur n'est pas compté deux fois. En mode Album sans gain d'album, utiliser le gain de piste.
- **EF-PLY-09.** Gain appliqué = gain du tag + pré-amplification (réglable de −15 à +15 dB, 0 dB par défaut). Il est plafonné pour que crête × gain ≤ 1,0 (pas d'écrêtage). Sans crête connue, un gain positif est limité par un écrêteur de sécurité à 1,0. Pistes sans tag : −6 dB (réglable). En mode Arrêté, aucun gain n'est appliqué, y compris aux pistes sans tag.
- **EF-PLY-10.** Le gain est appliqué en float avant le volume utilisateur, dans le thread de décodage. Le changement de gain tombe exactement à la frontière des pistes. Le volume utilisateur est appliqué à la sortie, pour réagir aussitôt (ENF-05) malgré le tampon.

### 8.6 Reprise de lecture

- **EF-PLY-11.** Pour chaque clé (par son identifiant), mémoriser dans SQLite : piste en cours (chemin relatif), position (à 1 s près), portée, modes, ordre aléatoire en cours et volume. L'enregistrement a lieu toutes les 5 s pendant la lecture, et aussi à la pause, au stop, au retrait de la clé, à la bascule, à la mise en veille et à la fermeture.
- **EF-PLY-12.** À l'insertion d'une clé connue, l'afficheur propose « REPRENDRE : \<titre> · 2:34 » pendant 5 s. Lecture reprend, Stop ignore ; sans réponse, la proposition est ignorée **[P13]**. Si la piste n'existe plus, la lecture reprend au début de la portée. Si le lecteur n'est pas affiché, la proposition attend qu'il le soit.
- **EF-PLY-13.** La reprise recule de 2 s par rapport à la position enregistrée (sans passer avant le début), avec un fondu d'entrée de 300 ms.
- **EF-PLY-18.** L'insertion d'une clé ne lance pas la lecture : le lecteur attend un appui sur Lecture **[P14]**.

## 9. Interface

La façade reprend la disposition du lecteur de CD : plaque supérieure, vignette de pochette à gauche, afficheur matriciel à droite, rangée de 7 touches. La plaque « COMPACT disc » devient un panneau de port USB, le bouton Éjecter devient le bouton Source, trois petites touches de fonction sont ajoutées, deux touches de bascule mènent aux autres appareils **[Décision D4]** et un curseur vertical règle le volume **[Décision D5]**. La finition de façade (champagne, argent, noir : réglage du lecteur de CD, `--finish` ou `finition.txt`), les matériaux et la police matricielle sont ceux du lecteur de CD.

### 9.1 Disposition (repère de 1024 × 600, `[x, y, largeur, hauteur]`) **[P15]**

```text
┌──────────────────────────────────────────────────────────────────────────────────┐
│ o                                                                              o │
│ [ TUNER ]  ┌ CLÉ : MUSIQUE-NAS      [▬▬▬] ●      [ALÉA][RÉPÉT.][NAVIG.] ┐  ┌─┐   │
│ [  CD   ]  └                  USB · DIGITAL AUDIO                       ┘  │▮│   │
│                                                                            └─┘   │
│ ┌──────────┐ ┌─────────────────────────────────────────────────────────────────┐ │
│ │ pochette │ │ afficheur matriciel                                             │ │
│ │          │ │                                                                 │ │
│ └──────────┘ └─────────────────────────────────────────────────────────────────┘ │
│ [  BT  ] [ |<<  ] [ >/|| ] [ >>|  ] [ STOP ] [SOURCE] [ MARCHE ]                 │
│ o                                                                              o │
└──────────────────────────────────────────────────────────────────────────────────┘
```

| Élément | Rectangle | Origine |
| --- | --- | --- |
| Touche TUNER | `[26, 62, 106, 32]` | nouvelle |
| Touche CD | `[26, 110, 106, 32]` | nouvelle |
| Plaque du port | `[142, 48, 758, 104]` | plaque du lecteur de CD (relever ses cotes exactes dans le code) |
| Nom de la clé | `[156, 90, 296, 20]` | nouveau |
| Port USB (cavité, 12,5 × 5,1 mm à l'échelle de 150 mm) | `[479, 74, 85, 35]` | nouveau |
| LED d'activité | cercle de centre (590, 92), rayon 4 | nouveau |
| Inscription « USB · DIGITAL AUDIO » | `[421, 112, 200, 16]` | nouveau |
| ALÉA, RÉPÉT., NAVIG. | `[640, 80, 74, 40]`, `[724, 80, 74, 40]`, `[808, 80, 74, 40]` | nouveau |
| Curseur de volume | `[926, 48, 56, 114]` | nouveau (§9.7) |
| Pochette | `[26, 175, 283, 283]` | `cover_art` du lecteur de CD |
| Afficheur | `[324, 175, 677, 284]` | écrans du lecteur de CD |
| 7 touches | y = 470, 129 × 80 ; x = 26, 165, 304, 445, 584, 724, 865 | boutons du lecteur de CD |

Ces valeurs sont des constantes de `usb/ressources/usb.json`. Elles sont ajustées sur image à J4, et le rendu est soumis à l'auteur.

### 9.2 Bascule entre les trois appareils **[Décision D4]**

- **EF-NAV-01.** Chaque façade porte deux touches de bascule, une vers chacun des deux autres appareils. Les deux touches suivent l'ordre du rack : celle de l'appareil le plus haut est au-dessus, ou à gauche.

| Façade | Première touche | Seconde touche | Positions proposées **[P15]** |
| --- | --- | --- | --- |
| Lecteur de CD | USB | TUNER | `[26, 62, 106, 32]` et `[26, 110, 106, 32]` (la touche TUNER actuelle descend) |
| Tuner, façade 1 | USB | CD | la touche CD `[35, 32, 94, 61]` est partagée : `[35, 32, 94, 29]` et `[35, 64, 94, 29]` |
| Tuner, façade 2 | USB | CD | `[764, 402, 108, 38]` ; CD reste en `[878, 402, 108, 38]` |
| Tuner, façade 3 | USB | CD | `[41, 360, 74, 44]` ; CD passe en `[123, 360, 74, 44]` |
| Lecteur USB | TUNER | CD | voir §9.1 |

- **EF-NAV-02.** Chaque touche porte une icône et, si la place le permet, un libellé. Elle est inactive en veille et pendant une bascule, comme la touche actuelle. Si un appareil n'est pas construit (`CDP_BUILD_USB=OFF` ou `CDP_BUILD_RADIO=OFF`), sa touche est absente.
- **EF-NAV-03.** `SourceSwitcher` reçoit l'identifiant de l'appareil demandé (`cd`, `radio`, `usb`) au lieu de passer à « l'autre ». Ctrl+Tab reste disponible et fait défiler CD → tuner → USB → CD. L'option `--source` accepte `usb` ; le dernier appareil utilisé est toujours mémorisé.
- **EF-NAV-04.** En 3D, la bascule garde l'animation de mini-chaîne, avec les trois boîtiers empilés : CD en bas, tuner au milieu, USB en haut. Le point de pivot va du boîtier quitté au boîtier d'arrivée, en un seul mouvement, même entre le CD et le lecteur USB. La durée ne dépend pas de la distance. Le cadrage tient compte des trois boîtiers.
- **EF-NAV-05.** À l'arrivée par bascule, le lecteur de CD garde sa séquence de tiroir et le tuner son animation actuelle. Le lecteur USB utilise la séquence générique (recul, pause, retour), la clé étant déjà en place si elle est insérée : l'animation d'insertion du §10 n'est jouée que quand la clé arrive alors que le lecteur est affiché et en marche.
- Les images de référence des façades et de la mini-chaîne du lecteur de CD et du tuner changent. Elles sont régénérées après validation visuelle par l'auteur, jamais pour faire passer un test.

### 9.3 Façade du lecteur USB

**EF-UI-01. Plaque supérieure : panneau USB.**

- Un port USB-A en creux (profondeur visible, languette intérieure), centré sur la plaque, avec l'inscription gravée « USB · DIGITAL AUDIO ».
- À droite du port, une LED d'activité : éteinte sans clé, clignotante pendant le scan (2 Hz), fixe pendant la lecture et quand la clé est prête, rouge en cas d'erreur.
- À gauche du port, le nom de la clé insérée en petits caractères matriciels (« CLÉ : MUSIQUE-NAS »), coupé s'il est trop long.
- À l'extrémité droite, trois touches de fonction plates avec témoin lumineux : **ALÉA**, **RÉPÉT.**, **NAVIG.** Chaque appui fait défiler les valeurs du mode (§8). Le témoin est allumé quand le mode n'est pas à l'arrêt.

**EF-UI-02. Vignette de gauche.** Pochette de l'album en cours (§7). Sans clé : logo USB gravé. Pendant le scan : la pochette de la première piste trouvée.

**EF-UI-03. Afficheur matriciel.**

| État | Ligne 1 | Ligne 2 (défilante) | Bas de l'afficheur |
| --- | --- | --- | --- |
| Veille | éteint | — | éteint |
| Sans clé | INSÉRER UNE CLÉ | — | Spectre éteint |
| Scan | LECTURE CLÉ… | n PISTES · m ALBUMS | Barre de progression (indéterminée tant que le total est inconnu) |
| Reprise proposée | REPRENDRE : | \<titre> · 2:34 | « LECTURE : OUI · STOP : NON » |
| Arrêt | n pistes – durée totale de la portée | Artiste de l'album | Spectre éteint |
| Lecture / pause | NN/TT – temps écoulé (clignotant en pause) | Artiste — Titre | Spectre animé + témoins ALÉA, RÉP, RG, format |
| Volume / muet | VOLUME ou MUET | valeur | Barre |
| Navigation | Niveau (ARTISTES, ALBUMS, PISTES, DOSSIERS) | Élément sélectionné, encadré | Position « 12/48 » |
| Sélection de source | SOURCE | Clé sélectionnée | Icône USB, dossier ou réseau ; « HORS LIGNE » le cas échéant |
| Erreur | Message court (liste ci-dessous) | Détail | — |

Messages d'erreur : RÉSEAU INDISPONIBLE, CLÉ NON MONTÉE, AUCUN FICHIER AUDIO, FICHIERS ILLISIBLES, DÉCODEUR AAC ABSENT, SORTIE AUDIO INDISPONIBLE, 8 CLÉS AU MAXIMUM, AUCUN SÉLECTEUR DE DOSSIER.

**EF-UI-08. Texte matriciel.** La police ne contient que l'ASCII. Le texte passe par `toLcdAscii()`, qui transforme les lettres accentuées ; les caractères sans équivalent deviennent « ? ». Les majuscules accentuées des messages de ce document s'affichent donc sans accent, comme sur les autres appareils. L'ajout de caractères à la police n'est pas demandé.

**EF-UI-04. Rangée de touches**, de gauche à droite : Bluetooth, Précédent, Lecture/Pause, Suivant, Stop, **Source**, Marche/Arrêt. La touche Bluetooth n'a pas d'action ici : c'est un témoin, allumé quand le son sort en Bluetooth (toujours éteint sous Windows). Les autres touches s'enfoncent visuellement, comme celles du lecteur de CD, et acceptent souris, tactile et clavier. Marche/Arrêt met en veille : arrêt de la lecture, enregistrement de la reprise et libération de la sortie ; le scan en cours est suspendu.

### 9.4 Raccourcis clavier

**EF-UI-06.** Espace : lecture/pause. ←/→ : piste précédente/suivante. ↑/↓ : volume. M : muet. S : source. N : navigation. A : aléatoire. R : répétition. G : ReplayGain **[P10]**. Ctrl+Tab : appareil suivant. Échap : ferme la navigation, le carrousel, la sélection de source ou le popup ouvert. Les touches multimédia du clavier agissent comme sur les autres appareils. En navigation, voir EF-PLY-02.

### 9.5 Bouton Source

**EF-UI-05.**

- Icône : un dossier surmonté d'un connecteur USB, à la place du triangle d'éjection.
- Appui court : l'afficheur passe en sélection de source. La liste montre les clés physiques détectées, les clés virtuelles enregistrées (grisées si hors ligne) et la dernière entrée « + AJOUTER UN DOSSIER… ». Préc./Suiv. déplacent la sélection, Lecture valide, Stop annule. Sans action pendant 8 s, la sélection est annulée. Valider une clé hors ligne relance le test de disponibilité sans changer de source.
- « + AJOUTER UN DOSSIER… » ouvre le sélecteur de dossier natif, sur son propre thread : `IFileOpenDialog` avec `FOS_PICKFOLDERS` sous Windows ; portail `org.freedesktop.portal.FileChooser` (option `directory`) sous Linux, avec repli sur `zenity --file-selection --directory` puis `kdialog --getexistingdirectory`. Les programmes de repli sont lancés sans interpréteur de commandes. Les chemins UNC et réseau sont acceptés. Sans aucun sélecteur (borne sans bureau), l'afficheur indique « AUCUN SÉLECTEUR DE DOSSIER » ; une clé virtuelle peut alors être déclarée dans le fichier de réglages (§11.3). En plein écran, le sélecteur doit apparaître au premier plan.
- Appui long (≥ 600 ms) sur Lecture quand une clé virtuelle est sélectionnée : sous-menu RENOMMER / RETIRER **[P16]**. Sur écran tactile, un appui long sur le nom dans l'afficheur fait de même. RENOMMER ouvre une saisie au clavier (30 caractères au plus) ; sans clavier physique, l'entrée est absente.
- Choisir une autre clé enchaîne l'animation de retrait de la clé en place puis l'insertion de la nouvelle (§10). Choisir la clé déjà insérée ferme la liste.

### 9.6 Interface 2D de secours **[P1]**

**EF-UI-07.** Comme le tuner, le lecteur USB a une interface 2D, utilisée quand la 3D n'est pas disponible ou avec `--ui 2d`. Même mise en page et mêmes commandes qu'en 3D, par une page WebView (`IApplianceWeb`) ; les contacts et le contenu de l'afficheur viennent de `usb/surface/`, la page ne transmettant que des positions. Pas d'animation en 2D : l'insertion et le retrait sont immédiats.

### 9.7 Volume : curseur vertical du lecteur de CD et du lecteur USB **[Décision D5]**

Un curseur glissant vertical occupe moins de place qu'un bouton rotatif. Les deux lecteurs ont le même, au même endroit : à droite de la plaque du haut, face aux touches de bascule. Le tuner garde son bouton rotatif.

```text
 ┌──────┐
 │  ││  │  ← 100
 │ [▬▬] │  ← curseur
 │  ││  │
 │  ││  │  ← 0
 │ muet │  ← touche muet
 └──────┘
```

| Partie | Rectangle `[x, y, largeur, hauteur]` **[P15]** |
| --- | --- |
| Zone du curseur (zone tactile) | `[926, 48, 56, 96]` |
| Rainure : course du centre du curseur, 100 en haut | `[951, 58, 6, 76]` |
| Curseur | 40 × 16, centré sur la rainure |
| Touche muet (icône de haut-parleur) | `[926, 144, 56, 18]` |

L'ensemble tient dans `[926, 48, 56, 114]`. Le lecteur de CD place ces rectangles dans `ressources.json`, le lecteur USB dans `usb.json`. Vérifier sur image qu'ils ne recouvrent ni la plaque, ni la vis du coin supérieur droit, et que la touche muet reste utilisable au doigt sur le plus petit écran visé.

- **EF-VOL-01. Aspect.** Rainure en creux et curseur en relief, avec un trait de repère, dans les matériaux de la finition choisie. Aucun chiffre en permanence : pendant le réglage puis 2 s, l'afficheur matriciel montre « VOLUME 42 » et une barre. Le dessin et les gestes du curseur sont dans le code commun (socle 3D et pages 2D) ; aucun des deux lecteurs ne dépend de l'autre.
- **EF-VOL-02. Glissement.** À la souris ou au doigt, un appui sur le curseur permet de le faire glisser. Le volume suit le geste en continu. Le contact reste saisi jusqu'au relâchement, même si le doigt sort de la zone ; au-delà de la course, la valeur reste à 0 ou 100. La parallaxe est figée pendant l'appui, comme pour les touches.
- **EF-VOL-03. Appui sur la rainure.** Un appui dans la zone, hors du curseur, ne fait pas sauter le volume au point touché : la valeur avance de 10 au plus vers ce point, pour éviter une montée brusque à fond **[P20]**. Un glissement parti de là déplace ensuite le volume à partir de la nouvelle valeur, d'autant que le doigt se déplace.
- **EF-VOL-04. Molette et clavier.** La molette au-dessus du curseur, et les flèches ↑/↓, changent le volume par pas de 2, comme sur le tuner. Sur le lecteur USB, la molette au-dessus de l'afficheur, hors navigation, agit aussi. Quand une liste ou un popup est ouvert (navigation, sélection de source, popups du lecteur de CD), les flèches servent à la liste.
- **EF-VOL-05. Muet.** La touche au pied du curseur coupe et rétablit le son. Le curseur garde sa position, l'icône est barrée, l'afficheur indique « MUET » pendant 2 s puis garde un témoin tant que le son est coupé. Tout changement de volume rétablit le son. La touche `M` du clavier fait de même. Le muet n'est pas mémorisé d'un lancement à l'autre.
- **EF-VOL-06. Lecteur de CD.** Le volume est un gain logiciel appliqué à une copie des échantillons juste avant leur écriture dans la sortie existante, sans toucher au volume du système. **À 100, les échantillons sont transmis sans aucune modification**, et 100 est la valeur par défaut : le son actuel ne change pas **[P21]**. Le changement de gain est progressif (20 ms au plus) pour éviter les clics. L'analyseur de spectre reçoit le signal avant le gain : il ne dépend pas du volume. La loi entre la position et le gain est celle du tuner, à relever dans son code, et elle sert aussi au lecteur USB.
- **EF-VOL-07. Télécommandes (lecteur de CD).** Les commandes volume +, volume − et muet déjà reconnues (`+`, `-`, `m`), aujourd'hui sans effet, sont reliées au volume. Le curseur suit à l'écran. Vérifier le même point pour la télécommande infrarouge.
- **EF-VOL-08. Mémorisation et veille.** Chaque lecteur a son volume, indépendant de celui des autres appareils. Le lecteur de CD mémorise le sien d'un lancement à l'autre ; le lecteur USB le mémorise par clé (EF-PLY-17), et garde le dernier utilisé quand aucune clé n'est insérée. En veille et pendant une bascule, le curseur reste visible à sa position et ne réagit pas.
- **EF-VOL-09. Latence.** L'effet est entendu en moins de 100 ms (ENF-05). Pour le lecteur de CD, mesurer la latence du tampon existant ; si elle dépasse ce seuil, le signaler à l'auteur avant de modifier le tampon.

En Bluetooth, ce volume s'ajoute à celui de l'enceinte ou du casque.

### 9.8 Carrousel des pochettes (issue #25)

- **EF-CAR-01. Ouverture.** Quand une source est prête (clé insérée ou dossier choisi, scan terminé ou en cours), le carrousel des pochettes s'ouvre par-dessus la façade, à la place de la liste des artistes ; sans album, c'est la liste des artistes qui s'ouvre. Il montre tous les albums de la source, dans l'ordre de la navigation par artistes. La touche NAVIG. y passe après la vue Dossiers (EF-PLY-01) ; il s'ouvre alors centré sur l'album en cours de lecture.
- **EF-CAR-02. Disposition.** La pochette sélectionnée est au centre, de face ; quatre voisines au plus de chaque côté sont pivotées vers le centre, plus petites et plus sombres en s'éloignant, avec un reflet atténué sur le sol. Une petite icône de lecture est posée en bas à droite de la pochette centrale. Sous les pochettes : « artiste - album » de la pochette centrale et sa place (« 3 / 9 »). Deux boutons ronds semi-transparents « ‹ » et « › » de chaque côté. Le passage d'une position à l'autre glisse en 300 ms, avec accélération et ralentissement. La pose, le glissement, l'inertie, le reflet et les couleurs sont dans `appareils/usb/scene.json` (bloc `carrousel`), communs aux façades 3D et 2D.
- **EF-CAR-03. Pochette commune des albums non identifiés.** Tant que la pochette d'un album n'est pas connue (EF-COV-11), il est représenté par une seule et même image : le fond noir d'un boîtier de CD sur lequel est posé un CD vierge. L'artiste est écrit sur le CD au-dessus du trou central, l'album en dessous, sur deux lignes au plus chacun, coupés aux espaces et terminés par « … » s'ils ne tiennent pas. L'image est calculée une fois par le programme, sans fichier ni réseau.
- **EF-CAR-04. Pochettes.** Chaque pochette est chargée en 256 pixels (EF-COV-14) hors du fil de rendu : image locale de l'album d'abord, comme pour la vignette (§7.1), puis le cache commun. Une pochette trouvée pendant que le carrousel est ouvert y apparaît en fondu, à sa place. Le carrousel ne demande rien lui-même au réseau : l'album central sans pochette est confié au `CoverService` au rang 0, ses deux voisins au rang 1, avant l'enrichissement de fond (EF-COV-12). Seules les pochettes visibles et quatre de chaque côté sont gardées en mémoire.
- **EF-CAR-05. Commandes.** Préc./Suiv., ←/→, la molette et un glissé horizontal du doigt ou de la souris déplacent la sélection ; un glissé lancé continue sur sa vitesse (inertie, quelques albums au plus) ; un appui sur une voisine l'amène au centre. Un appui sur la pochette centrale, Lecture ou Entrée ouvre l'album comme la navigation (EF-PLY-14) : le carrousel se ferme, l'écran de lecture montre sa pochette et ses titres, arrêté sur la première piste ; Lecture le joue. Stop, Échap, Retour arrière, un appui sur le fond ou la touche Retour (Android) ferment le carrousel. Une saisie au clavier saute au premier album dont l'artiste commence par ces lettres, comme en navigation (EF-PLY-02). Le volume, le muet et la touche Source restent actifs ; la touche Source ferme le carrousel.
- **EF-CAR-06. Afficheur.** Pendant le carrousel, l'afficheur matriciel indique « ALBUMS », « artiste - album » de la pochette centrale et sa place.
- **EF-CAR-07. Plein fenêtre (issue #28).** Le carrousel occupe toute la fenêtre de l'application et recouvre la façade, en portrait comme en paysage, dans les interfaces 3D, 2D et Android, y compris pour la bande compacte du mode pile. Sur Windows et Linux, « toute la fenêtre » est celle de l'application : le mode plein écran du système n'est pas modifié. Le côté de la pochette centrale est le plus petit de `cote_hauteur` × la hauteur et `cote_largeur` × la largeur de la fenêtre (`appareils/usb/scene.json`, bloc `carrousel`) ; les voisines, la légende et les boutons « ‹ » et « › » suivent la même zone. Les gestes d'EF-CAR-05 sont inchangés et se lisent dans toute la fenêtre ; Échap, le bouton Retour d'Android et le toucher du fond ferment le carrousel. Le volume, la sourdine et le choix de la source restent accessibles au clavier. Le dessin et les contacts partagent la même zone : `carouselGeometry` (C++) et ses formules reprises dans la page 2D.

## 10. Animation d'insertion et de retrait de la clé USB

L'insertion dure 2,4 s par défaut. Elle réutilise le système d'animation du tiroir CD : machine à états, temps réel indépendant de la cadence, adoucissement (`easeCubicInOut`), cadrage automatique (`framedCenter`). Le scan démarre dès la première phase, donc l'animation ne fait jamais attendre la musique.

**Échelle.** La mise en page du projet fait 1024 unités de large. La façade mesure environ 150 mm (décision de l'auteur du 2 décembre 2026, qui remplace les 430 mm de la version 2.1) : les cotes en millimètres ci-dessous sont converties par la constante `unitsPerMm = 1024 / 150` (≈ 6,83). Le port USB-A (12,5 × 5,1 mm) mesure donc environ 85 × 35 unités, et la clé (40 × 16 mm) environ 273 × 109 unités.

**EF-ANI-01. Modèle 3D de la clé.** Un modèle unique sert pour toutes les clés, physiques et virtuelles. Il est procédural, sans fichier externe. Dimensions : longueur (axe d'insertion) × largeur × épaisseur.

- corps : parallélépipède arrondi de 40 × 16 × 8 mm, plastique noir satiné, nom de la clé gravé en clair sur le dessus ;
- connecteur USB-A métallique : 12 × 12 × 4,5 mm, avec ses deux fenêtres sur la face supérieure ;
- LED de 2 mm à l'arrière du corps.

**EF-ANI-02. Port.** Le port est une vraie cavité dans la façade : ouverture de 12,5 × 5,1 mm, profondeur 14 mm. La partie du connecteur entrée dans le port est visible dans la cavité et masquée ailleurs. Le projet est en OpenGL ES 2.0, sans plans de découpe : le shader de la clé fait un `discard` des fragments situés derrière le plan de la façade (test en espace local de l'appareil) et hors de la cavité. Le maillage de la plaque est percé à l'emplacement du port.

**EF-ANI-03. Séquence d'insertion.** Les distances sont mesurées de l'extrémité du connecteur à l'entrée du port.

1. **Recul et rotation, 0,6 s.** L'appareil recule et pivote de −25° sur Y et de +10° sur X **[P17]**, avec la même convention de rotation et le même calcul de cadrage que le tiroir CD (dont les angles sont −45° et +30°). Le scan démarre ici.
2. **Apparition, 0,2 s.** La clé apparaît en fondu à 120 mm devant le port, connecteur orienté vers lui.
3. **Approche, 0,5 s.** Elle suit un arc léger jusqu'à s'aligner sur l'axe du port, à 5 mm de l'entrée (ease-out).
4. **Insertion, 0,3 s.** Elle avance de **16,5 mm** : 5 mm jusqu'à l'entrée, puis 11,5 mm dans le port. Elle poursuit de 0,5 mm puis revient (« clic »). En position finale, un jour de 0,5 mm reste entre le corps et la façade. Un son de clic court est joué si les sons d'interface sont activés. La LED de la clé s'allume. *(La version 1 indiquait 12 mm de course au total : le connecteur ne serait entré que de 7 mm.)*
5. **Retour, 0,8 s.** L'appareil revient à sa position initiale. La clé reste visible, en saillie de la façade. La LED d'activité du panneau clignote tant que le scan dure.

Le son de clic est synthétisé par le programme et passe par la sortie du lecteur USB ; il n'est pas joué si une lecture est en cours.

**EF-ANI-04. Séquence de retrait.** Recul et rotation (0,6 s), extraction de 11,5 mm (0,3 s), éloignement jusqu'à 120 mm avec fondu (0,4 s), retour (0,8 s). Lors d'un retrait physique imprévu, la même séquence est jouée après l'arrêt de la lecture.

**Règles**

- **EF-ANI-05.** Toutes les durées, distances et angles sont des constantes nommées regroupées dans la section `sequence` de `usb.json`.
- **EF-ANI-06.** Un clic ou une touche pendant l'animation la termine immédiatement (saut à l'état final) ; ce contact ne déclenche rien d'autre. L'option `--reduce-motion` existante, ou le réglage « animations : non », rend les transitions instantanées.
- **EF-ANI-07.** Les événements qui arrivent pendant une animation (autre clé, retrait) sont mis en file et traités à la fin de la séquence en cours, sans interrompre le rendu. Les effets audio et de fichiers d'un retrait (EF-SRC-04) sont, eux, immédiats. Seul le dernier état compte : une clé retirée avant que son insertion soit montrée ne produit aucune animation.
- **EF-ANI-08.** La lecture demandée pendant l'animation démarre aussitôt que la piste est prête ; sinon le lecteur attend (EF-PLY-18).

Comme pour les autres animations, des images de référence de chaque phase sont ajoutées aux tests.

## 11. Exigences non fonctionnelles et réglages

### 11.1 Performances et robustesse

Les seuils se mesurent sur une machine de référence (4 cœurs, 8 Go, GPU intégré, SSD) avec une bibliothèque de test de 10 000 pistes, produite par un script du dépôt (fichiers courts et tags variés).

| ID | Exigence | Seuil |
| --- | --- | --- |
| ENF-01 | Rendu fluide pendant les animations, le scan et la lecture | 60 images/s, aucune image > 33 ms |
| ENF-02 | Première piste jouable après insertion (clé locale, index en cache) | < 1 s |
| ENF-03 | Scan complet d'une clé locale, sans cache | < 30 s pour 10 000 pistes sur SSD (dossier local ; une clé USB lente est mesurée à titre indicatif) |
| ENF-04 | Scan complet d'un partage SMB en Wi-Fi | < 3 min pour 10 000 pistes, progression visible |
| ENF-05 | Latence d'une touche (appui → réaction audio) | < 100 ms |
| ENF-06 | Aucune coupure audio en charge (scan + réseau + animation) | 0 sous-alimentation du tampon sur 1 h, comptées et journalisées par le moteur |
| ENF-07 | Mémoire du programme entier | < 300 Mo avec 10 000 pistes indexées |
| ENF-08 | Robustesse aux fichiers corrompus, tags malformés, chemins de plus de 260 caractères, noms non UTF-8 | Aucun plantage ; fichier marqué et ignoré, ou affiché avec des « ? » |
| ENF-09 | Démarrage de l'application | < 1,5 s jusqu'à la façade affichée, avec ou sans clé réseau hors ligne |
| ENF-16 | Contenu d'une clé considéré comme non fiable : aucune exécution, aucune lecture hors de la racine, images de plus de 20 Mo ou de 8 192 px de côté refusées, longueur des textes de tags limitée | Vérifié par des tests de fichiers malveillants simples |

### 11.2 Portabilité et code

- **ENF-10.** Une base de code unique. Le code spécifique à une plateforme est isolé derrière des interfaces (`IDeviceWatcher`, `IFolderPicker`, `IPcmOutput`) dans `usb/platform/win32/` et `usb/platform/linux/` (ou dans la bibliothèque commune qui porte l'interface).
- **ENF-11.** En interne, tout le texte est en UTF-8. Sous Windows, les chemins passent par `std::filesystem::path` et les API `W`, avec le préfixe `\\?\` pour les chemins longs (`\\?\UNC\` pour un partage). Sous Linux, les octets d'un chemin non UTF-8 sont conservés tels quels pour ouvrir le fichier.
- **ENF-13.** Journalisation par niveaux (erreur, avertissement, info, débogage) dans un fichier tournant de 5 × 2 Mo. La rotation est ajoutée au journal commun `runtime_log`, qui n'en a pas. Ne sont jamais journalisés : l'adresse de contact, l'en-tête User-Agent complet, les identifiants contenus dans un chemin réseau.
- **ENF-14.** L'interface est en français, avec toutes les chaînes externalisées dans `usb_messages_fr.json` pour une traduction ultérieure.
- **ENF-15.** Le code compile sans avertissement en `-Wall -Wextra` (GCC/Clang) et `/W4` (MSVC), et passe AddressSanitizer et ThreadSanitizer sur la suite de tests (sous Linux).

### 11.3 Réglages, données et installation

- **ENF-12.** *(précisée)* Trois emplacements :

| Quoi | Windows | Linux |
| --- | --- | --- |
| Réglages posés par l'installeur : `usb.conf` (`contact=`) | dossier du programme | `/etc/cdplat-in3d/` |
| Réglages de l'utilisateur : `usb.json`, prioritaires | `%APPDATA%\CDPlat-in3D\` | `$XDG_CONFIG_HOME/cdplat-in3d/` (défaut `~/.config`) |
| Cache (la base et les pochettes vivent désormais dans le dossier des données, §11.4) | `%LOCALAPPDATA%\CDPlat-in3D\cache` (existant) | `$XDG_CACHE_HOME/cdplat-in3d` (existant) |

La base contient l'index (reconstructible) et les reprises. Un changement de schéma conserve les reprises. Une base illisible est mise de côté et recréée, sans empêcher le démarrage. Le dossier des réglages de l'utilisateur est ajouté à `platform_paths`. Les clés virtuelles enregistrées sont dans `usb.json`.

| Réglage de `usb.json` | Défaut | Valeurs |
| --- | --- | --- |
| `contact` | valeur de `usb.conf`, sinon vide | adresse e-mail (EF-COV-10) |
| `cles_virtuelles` | liste vide | 8 au plus : chemin et nom |
| `replaygain` | `auto` | `auto`, `piste`, `album`, `arret` |
| `preampli_db` | 0 | −15 à +15 |
| `gain_sans_tag_db` | −6 | −15 à 0 |
| `pochettes_locales` | oui | oui, non (étapes 1 et 2 d'EF-COV-01) |
| `sons_interface` | oui | oui, non |
| `animations` | oui | oui, non |

Le fichier est écrit de façon atomique. Une valeur absente ou invalide donne la valeur par défaut, avec un avertissement au journal.

- **EF-INST-01.** L'installeur Windows et le paquet `.deb` demandent l'adresse de contact à l'étape de la finition (EF-COV-10). Installation silencieuse : option `/USB_CONTACT=` ; Debian : question debconf `cdplat-in3d/usb-contact`. Une réinstallation conserve la valeur. La désinstallation supprime `usb.conf`.
- **EF-INST-02.** Les nouvelles dépendances sont ajoutées au paquet Windows (et à la liste de contrôle de `publish_windows.ps1`), aux dépendances du `.deb`, à `install_dependencies.sh` et à `THIRD_PARTY.md`.
- **EF-INST-03.** Un outil en ligne de commande `usb_probe` accompagne le programme, comme `webradio_probe` : liste des clés détectées, scan d'un dossier, métadonnées résolues, décodeurs disponibles, lecture de fichiers, et écriture du résultat dans un fichier WAV pour les tests.

### 11.4 Base de données unique et persistante (issue #26)

Une seule base SQLite, `cdplat.db`, réunit les données de l'utilisateur : informations des CD (MusicBrainz), bibliothèque USB et reprises, index des pochettes, stations, mémoires et dernière station des web radios. Les images restent des fichiers, dans le sous-dossier `covers` à côté de la base.

| Système | Dossier des données |
| --- | --- |
| Windows | `%LOCALAPPDATA%\CDPlat-in3D\data\` |
| Linux, Raspberry Pi | `$XDG_DATA_HOME/cdplat-in3d`, sinon `~/.local/share/cdplat-in3d` |
| Android | dossier privé de l'application (`files/state/data`), conservé par la sauvegarde automatique d'Android et restauré à la réinstallation |

`CDPLAT_IN3D_DATA_DIR` remplace l'emplacement (tests, usages particuliers).

- **EF-DB-01. Création et emplacement.** La base est créée au premier lancement dans le dossier des données, en mode WAL avec une attente de 3 s sur verrou. `PRAGMA user_version` donne la version du format du fichier ; chaque domaine (USB, CD, index des pochettes, web radios) a sa propre version dans la table `domaines`. Le dossier est distinct du cache : la désinstallation ne le supprime jamais (installeur Windows, paquet `.deb`).
- **EF-DB-02. Reprise des anciens stockages.** Au premier lancement après mise à jour, l'ancienne base `usb.db` est copiée (API de sauvegarde SQLite), puis `musicbrainz_*.json`, `cover_index.json` et l'état des web radios (`etat.json`) sont importés, et les images de pochettes déplacées vers `covers`. Les anciens fichiers restent en place. Un journal des imports rend l'opération reprenable sans doublon après une interruption.
- **EF-DB-03. Sauvegarde avant conversion.** Avant de convertir un domaine à un schéma plus récent, une copie `<fichier>.avant-<domaine>-<version>` est faite. Aucune donnée n'est perdue (reprises de lecture comprises).
- **EF-DB-04. Base plus récente.** Une base écrite par un programme plus récent n'est jamais écrasée : elle est lue si possible (lecture seule), sinon le programme avertit au journal et travaille sans cache.
- **EF-DB-05. Base illisible.** Une base illisible est mise de côté sous le nom `.corrompue` et recréée ; le démarrage n'est pas empêché.
- **EF-DB-06. Séparation et fils.** La base vit dans une bibliothèque commune (`cdp_userdb`). Le lecteur de CD ne dépend pas du lecteur USB, ni le tuner du lecteur de CD : chaque domaine ouvre sa propre connexion et ne connaît que ses tables. Aucune écriture n'a lieu sur le fil de rendu ni sur le fil audio.

L'utilisateur peut supprimer volontairement ses données en effaçant le dossier des données (programme fermé) ; elles sont recréées vides au lancement suivant.

## 12. Tests et critères d'acceptation

La version 1 est acceptée quand la suite `ctest` passe sur Windows et sur Linux x86-64 (les tests existants compris), et que les scénarios manuels ci-dessous sont validés. La mise en place d'une intégration continue est souhaitable mais ne conditionne pas l'acceptation **[P18]**.

**Règles des tests automatiques**

- Le projet utilise son mini-cadre `tests/test_check.h` : le garder, sans ajouter GoogleTest ni Catch2 **[P19]**.
- **Aucun appel réseau réel** : le serveur MusicBrainz est remplaçable par une variable d'environnement (`CDPLAT_IN3D_MUSICBRAINZ_SERVER`), réglée sur une adresse locale. L'état et le cache de l'utilisateur ne sont jamais touchés (`CDPLAT_IN3D_STATE_DIR`, étendue au dossier de réglages et à la base).
- Le programme n'ayant aucun encodeur, les fichiers audio de test sont produits à l'avance, versionnés dans `tests/data/usb/`, avec le script et les versions d'outils externes qui les ont créés.
- Un test AAC sur une machine sans décodeur est signalé « ignoré » (`SKIP_RETURN_CODE`), jamais « réussi ».

**Tests automatiques**

- **MetadataResolver** : au moins 40 cas (tags complets, tags vides, tags mal encodés, compilations, sous-dossiers CD1/CD2, chacun des motifs de nom de fichier, noms avec points, `DNN` ambigu, année entre parenthèses, mentions `[FLAC]`, piste à la racine, tri naturel).
- **CoverService** : réponses MusicBrainz et Cover Art Archive enregistrées (fichiers JSON de référence, aucun appel réseau). Cas testés : bon résultat, homonymes, édition Deluxe, 404 sur la miniature, 503, hors ligne, cache négatif, recherche élargie (EF-COV-09), plafond de requêtes, adresse de contact absente, pochette déjà présente dans le cache par le lecteur de CD. Un test vérifie qu'il n'y a jamais plus d'une requête par seconde, lecteur de CD compris.
- **AudioEngine, enchaînement** : un sinus continu coupé en 3 fichiers, dans chacun des formats MP3 (LAME), AAC, ALAC, FLAC et Opus. Formats sans perte (ALAC, FLAC, WAV, AIFF, WavPack) : la sortie reconstituée ne doit présenter aucune discontinuité au-delà de −60 dBFS aux frontières (écart avec le sinus attendu, au-delà de l'écart mesuré loin des frontières). Formats avec perte (MP3, AAC, Ogg, Opus) : le seuil n'est pas atteignable avec des fichiers encodés séparément (décision de l'auteur, 1ᵉʳ décembre 2026, après mesures en J1) ; on exige une longueur exacte et une sortie identique, échantillon pour échantillon, à la suite des pistes décodées séparément.
- **AudioEngine, formats** : un fichier de chaque format du §5.1, dont FLAC 24/192, MP3 à débit variable (précision du seek), mono et multicanal.
- **AudioEngine, ReplayGain** : niveau de sortie mesuré conforme à ±0,1 dB au gain attendu, et crête de sortie ≤ 1,0.
- **Modes** : propriétés de l'aléatoire (chaque piste une fois par cycle), de la répétition, de Préc. avant et après 3 s, et du changement de mode en cours de lecture.
- **Store** : après un arrêt brutal du processus, la reprise restitue une position à 5 s près au plus.
- **Sources** : avec une doublure d'`IDeviceWatcher` : insertion, retrait pendant la lecture, retrait pendant le scan, lecture bloquée qui ne revient pas.
- **Bascule** : les six bascules entre les trois appareils, le cycle Ctrl+Tab, les appareils non construits.
- **Volume** : sur les deux lecteurs, en 3D et en 2D, glissement, sortie de zone, appui sur la rainure, molette, clavier, muet, veille et popup ouvert ; sur le lecteur de CD, échantillons identiques au bit près à 100, spectre indépendant du volume, télécommande et mémorisation (EF-VOL-02 à 08).
- **Rendu** : images de référence de la façade (trois finitions), des écrans principaux, des phases d'insertion et de la mini-chaîne à trois boîtiers, avec les seuils des tests de rendu existants.
- **Dépendances et codecs** : `test_dependencies` étendu au lecteur USB ; `test_codecs_fournis` (EF-FMT-07) ; scripts debconf.

**Scénarios manuels**

| # | Scénario | Résultat attendu | Exigences |
| --- | --- | --- | --- |
| 1 | Brancher une clé FAT32 de 500 pistes MP3 | Animation d'insertion, musique jouable en moins de 1 s après la phase 5 | EF-SRC-01/02, EF-ANI-03, ENF-02 |
| 2 | Arracher la clé pendant la lecture | Arrêt en moins de 200 ms, animation de retrait, aucun plantage | EF-SRC-04, EF-ANI-04 |
| 3 | Rebrancher la même clé | Proposition « REPRENDRE », reprise 2 s avant la position | EF-PLY-12/13 |
| 4 | Bouton Source → + AJOUTER UN DOSSIER → dossier local | Sélecteur natif, clé virtuelle créée, animation d'insertion | EF-SRC-05, EF-UI-05 |
| 5 | Ajouter `\\nas\musique` (Windows) ou `/mnt/nas` (Linux) | Clé réseau créée, scan progressif | EF-SRC-06/09 |
| 6 | Couper le Wi-Fi 5 s puis 20 s pendant la lecture réseau, tampon plein | Aucune coupure audible à 5 s ; pause et message à 20 s | EF-SRC-08 |
| 7 | Album live FLAC lu en entier | Aucun blanc entre les pistes | EF-PLY-05/06 |
| 8 | Album sans tags rangé en `Artiste/Album (Année)/NN - Titre.mp3` | Artiste, album, année et titres corrects | EF-ID-02/04 |
| 9 | Album sans image locale, connu de MusicBrainz | Pochette affichée en moins de 3 s avec un réseau normal, puis instantanée au second affichage | EF-COV-02 à 08 |
| 10 | Navigation Artistes → Albums → Pistes au clavier et à la souris | Déplacement, entrée, retour et sortie automatique après 8 s | EF-PLY-01 à 03 |
| 11 | Aléatoire Albums + Répétition Portée sur un artiste | Albums mélangés, pistes dans l'ordre, reprise du cycle | EF-PLY-14, §8.2 |
| 12 | Clic pendant l'animation d'insertion | Saut immédiat à l'état final, rendu stable | EF-ANI-06 |
| 13 | Depuis chaque appareil, aller vers chacun des deux autres, puis lire sur chacun, avec un vrai CD | Animation correcte, le son fonctionne sur les trois après chaque bascule | EF-NAV-01 à 05, EF-FMT-10 |
| 14 | Éjecter la clé par le système (retrait en toute sécurité) pendant la lecture | Le système accepte l'éjection ; animation de retrait | EF-SRC-12 |
| 15 | Piste AAC sur une machine sans décodeur AAC, puis après installation | Popup et pistes sautées ; lecture après installation | EF-FMT-12 |
| 16 | Scénarios 1, 3 et 4 en interface 2D | Mêmes résultats, sans animation | EF-UI-07 |
| 17 | Sur le lecteur de CD avec un vrai disque, puis sur le lecteur USB : faire glisser le curseur à la souris et au doigt, couper et rétablir le son, utiliser les flèches ; sur le lecteur de CD, la télécommande | Volume continu, sans clic ni craquement, effet immédiat, curseur et afficheur à jour ; à 100, son identique à celui d'avant | EF-VOL-01 à 09 |

Chaque test et chaque scénario cite les identifiants d'exigence qu'il couvre. Une matrice de traçabilité (exigence → tests) est générée dans `docs/traceability.md`.

## 13. Livrables, jalons et consignes pour l'IA de développement

Le développement se fait en 6 jalons. Chacun se termine par un code qui compile et dont les tests passent sur les deux plateformes. **Ne pas commencer un jalon avant que le précédent soit validé par Frédéric.**

| Jalon | Contenu | Livrable vérifiable |
| --- | --- | --- |
| **J1 – Socle audio** | `IPcmOutput` ; décodeurs AAC déplacés dans `cdp_aac` ; ajouts au FFmpeg fourni ; AudioEngine : lecture, enchaînement sans blanc, ReplayGain, seek ; `usb_probe` (lecture et sortie WAV) ; fichiers et tests audio | Programme en ligne de commande, sans rendu ; tests existants toujours verts |
| **J2 – Bibliothèque** | LibraryScanner (TagLib), MetadataResolver, Store SQLite, modes et file de lecture, table de 40 cas | `usb_probe` scanne un dossier et affiche les métadonnées |
| **J3 – Sources** | SourceManager : clés physiques (Windows, Linux), clés virtuelles locales et réseau, sélecteur de dossier natif, lecture réseau tamponnée | `usb_probe` signale insertions et retraits |
| **J4 – Façade et bascule** | Mise en page, logique d'écran, façade 3D et page 2D, panneau USB, afficheur, touches, bouton Source, navigation ; bascule à trois et touches ajoutées au CD et au tuner ; rack à trois boîtiers ; curseur de volume des deux lecteurs | Appareil utilisable, sans animation de clé ni pochettes en ligne |
| **J5 – Animation** | Modèle de clé, cavité du port, séquences d'insertion et de retrait | Images de référence des phases |
| **J6 – Pochettes et finitions** | CoverService, index commun des pochettes et file MusicBrainz commune, reprise de lecture à l'écran, installeurs, scénarios manuels, matrice de traçabilité | Version candidate |

**Consignes pour l'IA**

- Lire le code existant du lecteur de CD et du tuner avant d'écrire (tableau du §2.2). Réutiliser son moteur de rendu, son système d'animation et ses conventions de nommage plutôt que d'en créer de nouveaux.
- Le lecteur de CD et le tuner ne changent que là où ce document le demande : touches de bascule, bascule à trois, curseur de volume du lecteur de CD, index de pochettes, file MusicBrainz, déplacement des décodeurs AAC, journal. Après chacun de ces changements, leurs tests doivent passer.
- À chaque jalon, livrer : la liste des fichiers créés ou modifiés, le code complet de chaque fichier nouveau, des diffs pour les fichiers existants (sur une branche, par pull request), les commandes de construction et de test, les résultats obtenus, ce qui n'a pas pu être vérifié, et les exigences couvertes (identifiants EF/ENF).
- Ne jamais bloquer le thread de rendu ni le thread audio (§3.4). Toute entrée/sortie, tout accès réseau et tout scan vont dans les workers.
- Ne pas inventer d'API : en cas de doute sur une fonction de FFmpeg, TagLib, ALSA, miniaudio, Windows ou MusicBrainz, le signaler et proposer une vérification plutôt que de supposer.
- Ne contacter MusicBrainz ou Cover Art Archive pour de vrai qu'avec l'accord de l'auteur, et jamais depuis les tests.
- Toute valeur réglable (durées, angles, seuils, délais) est une constante nommée, regroupée et documentée.
- Poser une question avant d'avancer si une exigence est ambiguë ou contredit le code existant. Ne pas trancher seul. Les décisions prises sont consignées dans `docs/REALISATION_USB.md`.

## 14. Décisions et points à confirmer

### 14.1 Décisions de l'auteur (1ᵉʳ décembre 2026)

| N° | Sujet | Décision |
| --- | --- | --- |
| D1 | Cette version | Compléter le cahier des charges, sans programmer |
| D2 | Formats | AAC par les décodeurs du système ou de l'utilisateur, comme le tuner ; ALAC, AIFF, WavPack et APE ajoutés au FFmpeg fourni ; WMA retiré |
| D3 | Sortie audio | Nouvelle sortie au taux natif pour le seul lecteur USB ; lecteur de CD et tuner inchangés, migration ultérieure |
| D4 | Navigation | Deux touches de bascule sur chaque façade, une vers chacun des deux autres appareils |
| D5 | Volume | Volume à curseur glissant vertical, peu encombrant, sur le lecteur de CD et sur le lecteur USB ; à ce stade dans le cahier des charges seulement, sans programmation |

### 14.2 Propositions à confirmer

| N° | Proposition | Où | À confirmer avant |
| --- | --- | --- | --- |
| P1 | Interface 2D de secours pour le lecteur USB, comme pour le tuner | §9.6 | J4 |
| P2 | Raspberry Pi et Orange Pi hors de la recette V1 | §2.3 | J1 |
| P3 | Organisation des sources sur le modèle du tuner | §3.3 | J1 |
| P4 | Au démarrage, seule la dernière clé utilisée est insérée d'office | EF-SRC-03 | J3 |
| P5 | Une clé branchée quand le lecteur n'est pas affiché ne provoque aucune bascule | EF-SRC-13 | J3 |
| P6 | `DNN` lu « disque + piste » seulement si deux fichiers du dossier le suivent | EF-ID-04 | J2 |
| P7 | 7 requêtes de recherche au plus par album, au lieu de 5 | EF-COV-09 | J6 |
| P8 | Adresse de contact modifiable par le fichier de réglages, sans saisie sur la façade | EF-COV-10 | J6 |
| P9 | Index de pochettes commun, alimenté aussi par le lecteur de CD ; pas d'éviction | EF-COV-06 | J6 |
| P10 | ReplayGain en Auto par défaut, changé par la touche G ou le fichier de réglages (aucune touche de façade) | §8.2, §9.4 | J4 |
| P11 | Son coupé pendant l'avance et le retour rapides | EF-PLY-04 | J1 |
| P13 | Proposition de reprise ignorée après 5 s sans réponse | EF-PLY-12 | J4 |
| P14 | Pas de lecture automatique à l'insertion | EF-PLY-18 | J4 |
| P15 | Positions des éléments, des touches de bascule et du curseur de volume | §9.1, §9.2, §9.7 | J4, sur image |
| P16 | Sous-menu RENOMMER / RETIRER par appui long sur Lecture (la version 1 disait « sur une clé virtuelle de la liste », la façade n'ayant pas de liste tactile) ; sur écran tactile, un appui long sur le nom dans l'afficheur fait de même | §9.5 | J4 |
| P17 | Angles de la séquence d'insertion : −25° et +10°, différents de ceux du tiroir CD | §10 | J5, sur image |
| P18 | Intégration continue souhaitable, non obligatoire pour l'acceptation | §12 | J1 |
| P19 | Garder le cadre de test du projet au lieu de GoogleTest ou Catch2 | §12 | J1 |
| P20 | Un appui sur la rainure avance le volume de 10 au plus au lieu de sauter au point touché | EF-VOL-03 | J4 |
| P21 | Volume du lecteur de CD à 100 par défaut, son inchangé à cette valeur | EF-VOL-06 | J4 |

La proposition P12 (volume par glissement sur l'afficheur) est remplacée par la décision D5. Les autres numéros sont conservés.

### 14.3 Risques

| Risque | Conséquence | Réduction |
| --- | --- | --- |
| Retard propre à chaque décodeur AAC du système | Léger blanc ou chevauchement entre pistes AAC | Mesure à J1 pour chaque décodeur (EF-FMT-09) |
| Format flottant et taux natif sur le périphérique BlueALSA | Pas de son en Bluetooth sur le lecteur USB | Essai à J1 sur matériel ; conversion ALSA |
| Lecture réseau bloquée par le système | Gel ou arrêt impossible | Thread d'E/S abandonnable (§3.4), doublure en test |
| Noms de dossiers peu fiables | Mauvaises pochettes ou aucune | Seuils de similarité (EF-COV-03), images locales d'abord |
| Trois boîtiers à dessiner pendant la bascule | Cadence insuffisante sur machine modeste ; boîtiers petits à l'écran | Mesure à J4, qualité réduite |
| Licence GPL de FFTW (existant) | Contrainte sur toute diffusion publique du programme | Hors de ce cahier ; à régler avant diffusion |

## Sources

- [MusicBrainz API – Rate Limiting](https://musicbrainz.org/doc/MusicBrainz_API/Rate_Limiting)
- [Cover Art Archive – API](https://musicbrainz.org/doc/Cover_Art_Archive/API)
- Code de CDPlat-in3D 3.1.0 (§2.2) et [cahier des charges du tuner](docs/CDC_tuner_webradio_3D.md)

## Égaliseur : un réglage par appareil, choix d'après le genre

- Le lecteur de CD, le tuner et le lecteur USB ont chacun leurs réglages et leur préréglage (`egaliseur_<appareil>.json`, `egaliseur_preset_<appareil>.json`). Un appareil sans fichier reprend l'ancien fichier commun.
- En 3D, le lecteur USB choisit pour chaque album le style de l'égaliseur le plus proche du genre le plus fréquent de ses pistes. Genre absent ou inconnu : les réglages de l'utilisateur.
- Une retouche faite pendant un album est mémorisée pour cet album et passe ensuite avant le genre. Elle ne modifie pas les réglages généraux du lecteur USB.
