# Lecteur USB : réalisation

Mise en œuvre du
[cahier des charges](Cahier%20des%20charges%20%E2%80%94%20Lecteur%20USB%20d%C3%A9mat%C3%A9rialis%C3%A9.md)
(version 2.1). Un jalon ne commence qu'après validation du précédent (§13).

| Jalon | État |
| --- | --- |
| J1 – Socle audio | **Validé** par l'auteur (1ᵉʳ décembre 2026) |
| J2 – Bibliothèque | **Réalisé, à valider** (2 décembre 2026) |
| J3 – Sources | **Validé** par l'auteur (2 décembre 2026) |
| J4 – Façade et bascule | **Validé** par l'auteur (2 décembre 2026) |
| J5 – Animation | **Validé** par l'auteur (2 décembre 2026) |
| J6 – Pochettes et finitions | **Validé** par l'auteur (2 décembre 2026) |

Le lecteur USB n'apparaît pas encore dans le programme : J1 et J2 sont des
moteurs utilisés par l'outil en ligne de commande `usb_probe`. J3 y ajoute
la détection des clés et la lecture réseau tolérante aux coupures.

## J1 – Socle audio

### Fichiers

| Nouveaux | Rôle |
| --- | --- |
| `usb/audio/track_source.*` | Un fichier décodé : formats, AAC, découpe sans blanc, déplacement, informations |
| `usb/audio/replay_gain.*` | Étiquettes ReplayGain et R128, gain appliqué |
| `usb/audio/audio_engine.*` | File, enchaînement, commandes, avance rapide, volume, sortie |
| `usb/audio/pcm_ring.h`, `resampler.*`, `offline_output.h` | File sans verrou, rééchantillonnage, sortie sans périphérique |
| `core/pcm_output.h`, `src/PcmOutput.cpp` | Sortie flottante au taux natif (ALSA, miniaudio) et périphérique choisi |
| `core/volume_law.h` | Loi de volume du tuner, devenue commune |
| `cmake/media.cmake`, `cmake/usb.cmake` | FFmpeg et `cdp_aac` communs ; cibles du lecteur USB |
| `radio/aac.h` | Noms des décodeurs AAC dans le tuner |
| `tools/usb_probe.cpp` | Diagnostic et lecture en ligne de commande |
| `tests/test_usb_*.cpp`, `tests/usb_test_support.h`, `tests/data/usb/` | Tests et 2 Mo de fichiers audio, avec leur script |

| Modifiés | Changement |
| --- | --- |
| `radio/decoders/` → `plugins/common/aac/` | Bibliothèque `cdp_aac` ; méthode `drain` pour les trois décodeurs |
| `radio/stream_player.*`, `cmake/radio.cmake` | Loi de volume et bibliothèques communes |
| `src/AudioOutput.cpp` | Détection du DAC USB partagée avec la nouvelle sortie |
| `core/player_engine.cpp` | Le lecteur de CD publie le périphérique choisi (EF-FMT-11) |
| `vcpkg-overlay/ffmpeg/portfile.cmake` | ALAC, WavPack, APE, AIFF et PCM ; toujours aucun AAC |
| `tests/test_codecs_fournis.cpp`, `test_dependencies.cmake`, `test_aac_decoders.cpp` | Nouveaux formats, séparation du lecteur USB, `drain` |
| `CMakeLists.txt`, `.gitattributes` | Option `CDP_BUILD_USB` ; fichiers de test binaires |

Aucune nouvelle dépendance.

### Commandes

```text
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --test-dir build\windows-msvc-release
build\windows-msvc-release\usb_probe --decodeurs
build\windows-msvc-release\usb_probe --infos fichier...
build\windows-msvc-release\usb_probe --jouer fichier...
build\windows-msvc-release\usb_probe --wav sortie.wav fichier...
```

Les tests s'exécutent hors ligne, avec `CDPLAT_IN3D_STATE_DIR` sur un dossier
temporaire.

### Vérifications

| Vérification | Résultat |
| --- | --- |
| `ctest` Windows x64 | 44/44 |
| `ctest` Linux x86-64 (Debian 13 sous WSL) | 44/44, compilation sans avertissement |
| Sans le tuner (`CDP_BUILD_RADIO=OFF`) ; sans le lecteur USB | 17/17 ; 23/23 (Linux, sans les plugins d'interface) |
| AddressSanitizer et UBSan, tests du lecteur USB et des décodeurs AAC | aucun rapport |
| ThreadSanitizer, mêmes tests | aucun conflit sans GStreamer ; voir ci-dessous |
| Test du moteur répété | 20/20 sur Windows et sur Linux |
| Sortie réelle Windows | ouverte à 48 kHz, aucun manque sur 4 s, libérée (son non contrôlé à l'oreille) |
| Sortie ALSA | seulement avec le périphérique « null » : ouverture et libération |
| FFmpeg fourni sous Windows | aucun décodeur ni encodeur AAC, aucun encodeur |

**ThreadSanitizer et GStreamer.** Les tests qui utilisent GStreamer produisent
des rapports. Dans chacun, aucun des deux accès en conflit n'est une instruction
du programme hors copie d'un tampon rendu par GStreamer : la synchronisation a
lieu dans GStreamer et GLib, que l'outil n'instrumente pas. Il faut lancer
l'outil avec `setarch -R` sous WSL, faute de quoi il ne démarre pas toujours. Une
liste d'exclusions sera nécessaire pour une intégration continue (ENF-15).

### Mesures

**Enchaînement sans blanc** : sinus de 997 Hz à −12 dBFS coupé en trois fichiers.
Longueur de sortie **exacte** pour tous les formats (à l'échantillon près au taux
natif). La sortie enchaînée est identique, échantillon pour échantillon, à la
suite des pistes lues séparément. Écart avec le sinus idéal (échelle 1) :

| Format | Loin des jonctions | Aux jonctions | Critère −60 dBFS (§12) |
| --- | --- | --- | --- |
| FLAC, ALAC, WAV, AIFF, WavPack | 0,00002 | 0,00002 | atteint |
| MP3 (LAME 192 kbit/s) | 0,0075 | 0,026 | **non atteint** |
| Ogg Vorbis (oggenc q6) | 0,0054 | 0,014 | **non atteint** |
| Opus (160 kbit/s) | 0,0030 | 0,022 | **non atteint** |
| AAC (FFmpeg 192 kbit/s) | 0,0005 | 0,042 | **non atteint** |

Pour le MP3, l'Ogg et l'Opus, la sortie de FFmpeg 7.1 fichier par fichier donne
le même écart (identique au bit près pour le MP3 et l'Opus). Pour l'AAC, FFmpeg
donne la même valeur, 0,042, et les trois décodeurs essayés aussi. L'écart vient
de l'encodage de chaque fichier à part, sans connaître ses voisins ; il porte sur
quelques échantillons pour le MP3 et l'Opus.

**AAC** : retard mesuré de **0 échantillon** avec Media Foundation, `libavcodec`
et GStreamer (`avdec_aac`) ; liste de montage MP4 et étiquette `iTunSMPB`
vérifiées.

**Déplacement** : changement de fréquence retrouvé à 4 ms près au plus (MP3 à
débit variable, FLAC, Opus, Ogg, AAC en M4A).

**ReplayGain** : gain mesuré à moins de 0,001 dB du gain attendu, par rapport au
même fichier lu sans gain.

### Défauts trouvés et corrigés pendant les essais

- **AAC en M4A** : le retour au début visait l'instant 0 et sautait la trame
  d'amorçage, ce qui abîmait les 500 premiers échantillons de chaque piste.
- **Ogg Vorbis** : FFmpeg (7.1 et 9.1) retire les 128 derniers échantillons de
  chaque fichier. `oggdec` les rend. La découpe est faite par le programme.
- **Sortie pilotée par l'appelant** : après un déplacement, la place libérée dans
  la file n'était reprise qu'à la demande suivante de son, ce qui bloquait
  l'écriture d'un WAV.

### Non vérifié

- Son à l'oreille ; sortie ALSA sur une vraie carte ; Bluetooth (BlueALSA),
  disparition réelle d'un périphérique, changement de sortie par défaut.
- `libfdk_aac` et le FFmpeg installé par l'utilisateur sous Windows (absents).
- HE-AAC et HE-AAC v2 (aucun fichier de test).
- Monkey's Audio (`.ape`) : décodeur présent, **aucun fichier de test** faute
  d'encodeur.
- Étiquettes ReplayGain des fichiers MP4 (atomes `----`) et APEv2.
- Latence des touches (ENF-05) et précision de la position affichée sur un
  périphérique réel (EF-PLY-07) : la latence de la sortie est estimée.
- Raspberry Pi et Orange Pi (hors recette V1, proposition P2).

### Exigences

| Exigences | État en J1 |
| --- | --- |
| EF-FMT-01, 03 à 06 | Faites et testées (APE excepté). Les libellés « ILLISIBLE » seront affichés par la façade (J4) |
| EF-FMT-02, 10 | Faites ; sortie réelle essayée sous Windows seulement |
| EF-FMT-07, 08, 09 | Faites et testées |
| EF-FMT-11 | Périphérique publié et réouverture testée avec une sortie simulée ; à essayer sur matériel |
| EF-FMT-12 | Pistes sautées et signalées ; le popup viendra avec la façade (J4) |
| EF-PLY-04 | Précédent et avance rapide à ×8 dans le moteur ; l'appui long viendra en J4 |
| EF-PLY-05 à 10 | Faites ; le critère d'enchaînement des formats avec perte attend une décision |
| EF-PLY-15 | Arrêt au début de la piste ; le second Stop (début de la portée) en J2 |
| EF-PLY-17 | Volume appliqué par le moteur ; curseur en J4 |
| EF-INST-03 | `usb_probe` : décodeurs, informations, lecture, WAV ; clés et scan en J2 et J3 |
| ENF-16 | Lecture limitée aux fichiers locaux et aux formats annoncés ; testée avec une liste de lecture déguisée |

Reporté à J3 : le thread d'entrées/sorties abandonnable (§3.4) et le
pré-chargement réseau (EF-SRC-08). En J1, le fil de décodage lit lui-même les
fichiers.

## J2 – Bibliothèque

### Fichiers

| Nouveaux | Rôle |
| --- | --- |
| `usb/library/text.*` | UTF-8 : réparation des étiquettes, clés sans casse ni accents, tri naturel, articles |
| `usb/library/metadata.h`, `metadata_resolver.*` | `MetadataResolver` : fonction pure, étiquettes et chemins → champs résolus avec source et confiance |
| `usb/library/tag_reader.*` | Lecture des étiquettes par TagLib (aucune image intégrée lue) |
| `usb/library/formats.*` | Extensions retenues par le scan |
| `usb/library/scanner.*` | `LibraryScanner` : parcours progressif, fils de lecture, scan incrémental, annulation |
| `usb/library/library_index.*` | Index en mémoire : artistes, albums, pistes, dossiers, portées ; instantanés immuables |
| `usb/store/store.*` | `Store` SQLite : index par clé, reprise de lecture, dernière clé |
| `usb/playback/play_queue.*` | File de lecture : aléatoire, répétition, précédent, mise à jour, ordre restituable |
| `tests/test_usb_{text,metadata,queue,store,scanner}.cpp`, `tests/usb_library_support.h` | Tests |

| Modifiés | Changement |
| --- | --- |
| `cmake/usb.cmake`, `vcpkg.json` | Bibliothèque `cdp_usb_library` ; dépendances `taglib` et `sqlite3` |
| `tools/usb_probe.cpp` | Commande `--scan` |
| `install_dependencies.sh`, `THIRD_PARTY.md`, `docs/README_BUILD.md` | `libtag1-dev`, `libsqlite3-dev`, licences |

Nouvelles dépendances : **TagLib** 2.x (LGPL/MPL) et **SQLite** (domaine public).

### Commandes

```text
usb_probe --scan dossier                       artistes, albums, pistes
usb_probe --scan dossier --detail              champs, sources et confiances
usb_probe --scan dossier --base index.db       index en cache (un second scan ne relit que les changements)
usb_probe --scan dossier --aleatoire pistes|albums --graine 3    ordre de lecture
```

### Vérifications

| Vérification | Résultat |
| --- | --- |
| `ctest` Windows x64 | 49/49 |
| `ctest` Linux x86-64 (Debian 13, TagLib 2.0.2, SQLite 3.46) | 49/49, compilation sans avertissement |
| Sans le tuner ; sans le lecteur USB | 22/22 ; 23/23 |
| AddressSanitizer et UBSan, les 5 nouveaux tests | aucun rapport |
| ThreadSanitizer, les 5 nouveaux tests (scanner à 3 fils, accès concurrents au Store) | aucun rapport |
| Résolution des métadonnées | 59 cas (au moins 40 exigés) |
| Arrêt brutal (processus enfant qui s'arrête sans rien fermer) | reprise et index retrouvés, position exacte |
| Chemin de plus de 260 caractères (Windows) | lu |

### Mesures (Windows, SSD, 10 000 pistes MP3 courtes, 1 000 albums)

| Mesure | Résultat | Seuil |
| --- | --- | --- |
| Scan complet sans cache (ENF-03) | **1,7 s** | < 30 s |
| Second scan, index en cache | 0,8 s, aucune étiquette relue | < 1 s pour la première piste (ENF-02) |
| Mémoire, pic du processus entier | 35 Mo | < 300 Mo (ENF-07) |

Un premier scan, juste après la création des fichiers, a pris 22 s : le système
(sans doute l'antivirus) analysait les fichiers neufs. Le scan suivant, sur les
mêmes fichiers, a pris 1,7 s. Une clé USB lente et un partage réseau ne sont pas
mesurés (ENF-03 « à titre indicatif », ENF-04).

### Interprétations et choix à confirmer

Le cahier laisse ces points ouverts ; la proposition **P6** (motif « DNN ») est
appliquée comme décrite, la demande de poursuivre valant accord.

1. **Sigles.** Un nom sans espace n'a pas ses points remplacés s'il ne contient
   que des lettres isolées (`R.E.M.`) : sans cela le dossier d'artiste `R.E.M.`
   devenait « R E M » (EF-ID-05).
2. **« NN - Titre - Suite ».** Le motif `NN - Artiste - Titre` du cahier prend
   « Titre » pour l'artiste : « 04 - Blue - Live » donne l'artiste « Blue ». Gardé
   tel quel ; il ne joue qu'en l'absence d'étiquettes.
3. **Un nombre à deux chiffres suivi d'une espace** (« 99 Luftballons ») est un
   numéro de piste, comme le prévoit le motif `NN Titre`.
4. **Année d'album.** Les pistes d'un album sans année prennent celle de la
   majorité des autres pistes (source « album », confiance 80), pour que l'album
   ne se disperse pas dans le tri par année (EF-ID-08).
5. **Artiste de l'album sans ALBUMARTIST.** Un seul artiste parmi les pistes :
   c'est lui ; plusieurs : « Artistes divers » ; si une piste de l'album a
   ALBUMARTIST, les autres le reprennent (EF-ID-06).
6. **Aléatoire par albums, départ au milieu d'un album.** L'album en cours finit,
   les autres albums suivent dans le désordre, puis les pistes de l'album d'avant
   la piste de départ ferment le cycle : chaque piste passe une fois.
7. **Changement de mode en cours de lecture** (EF-PLY-16) : la piste en cours ne
   change pas ; les pistes déjà jouées dans le cycle ne reviennent qu'au cycle
   suivant ; Précédent retrouve les pistes jouées.
8. **Reprise de l'ordre aléatoire** : l'ordre est enregistré (tableau d'indices,
   écrit à la construction de la file seulement), pas seulement une graine : il
   reste valable si la bibliothèque change légèrement.
9. **Tri.** Comparaison naturelle (2 avant 10) sur les textes sans casse ni
   accents ni article initial ; à valeur numérique égale, « a2 » avant « a02 ».
10. **Fichier illisible.** Le scan garde un fichier dont TagLib ne lit rien
    (titre tiré du nom). L'état « ILLISIBLE » (EF-FMT-01) est posé à la lecture
    (`Store::setStatus`) et ces pistes sortent des instantanés.

### Défauts trouvés et corrigés pendant les essais

- **Chemins longs sous Windows** : le préfixe `\\?\` exige des `\` et la
  comparaison à la racine doit l'ignorer ; sans cela un dossier de plus de
  260 caractères restait vide.
- **Reprise après migration** : les colonnes de la table de reprise reçoivent des
  valeurs par défaut, pour conserver les reprises d'un ancien schéma.

### Non vérifié

- **UTF-8 déclaré mais invalide dans un tag ID3v2** (seconde règle d'EF-ID-01) :
  TagLib rend alors un texte vide, le champ est résolu par le dossier ou le nom du
  fichier. La première règle (UTF-8 déclaré Latin-1) est faite et testée. Lire les
  octets bruts de la trame demanderait un lecteur ID3 propre.
- Étiquettes APEv2, atomes MP4, WAV/AIFF : lues par TagLib, testées seulement en
  FLAC, MP3, Ogg et Opus.
- Clé USB réelle (FAT32/exFAT), partage réseau, dates de modification à 2 s près
  de FAT, liens symboliques sous Windows (privilège requis, essai ignoré) ;
  jonctions.
- Annulation d'un scan bloqué sur une lecture réseau (thread d'E/S abandonnable :
  J3).
- Aucun thread ne touche le Store depuis le rendu : c'est à respecter en J4.

### Exigences

| Exigences | État en J2 |
| --- | --- |
| EF-ID-01 | Faite (première règle de réparation) ; seconde règle : limite de TagLib, voir ci-dessus |
| EF-ID-02 à 08, EF-FMT-01 (index) | Faites et testées (59 cas) |
| EF-SRC-09, 10, 11 | Faites et testées : premier lot avant la fin, dossier de départ, fichiers cachés, liens, profondeur 8, scan incrémental |
| EF-PLY-01, 14 | Index et portées prêts ; l'afficheur viendra en J4 |
| EF-PLY-04 (Préc. et 3 s) | `previousAction` testée ; branchement en J4 |
| EF-PLY-11 | Store : reprise (piste, position, portée, modes, ordre, volume) ; l'enregistrement toutes les 5 s sera fait par le contrôleur en J4 |
| EF-PLY-15, 16, §8.2 | File de lecture testée (aléatoire, répétition, changements de mode) |
| ENF-03, 07, 08, 11, 15, 16 | Mesurés ou testés comme ci-dessus |
| ENF-12 (base) | `usb.db` : base illisible mise de côté, schéma converti sans perdre les reprises. L'emplacement (`CDPLAT_IN3D_STATE_DIR`) et `usb.json` viendront avec le contrôleur |

Reporté : réglages `usb.json` (J4), emplacement de `usb.db` (J3/J4).

## J3 – Sources

### Fichiers

| Nouveaux | Rôle |
| --- | --- |
| `usb/sources/usb_key.h`, `device_watcher.h` | `UsbKey` ; contrat `IDeviceWatcher` (arrivée, retrait, éjection demandée, clé non montée) |
| `usb/sources/key_tracker.*` | Passe d'un état (« les clés présentes ») à des arrivées et des retraits, pour les deux systèmes |
| `usb/sources/source_manager.*` | `SourceManager` : clés physiques et virtuelles, file d'événements, contrôle de disponibilité |
| `usb/sources/folder_tools.*` | Type d'un dossier (local ou réseau), identifiant stable, contrôle avec délai |
| `usb/sources/mountinfo.*` | Analyse de `/proc/self/mountinfo` (texte pur, testée sur les deux systèmes) |
| `usb/sources/folder_picker.h` | Contrat `IFolderPicker` |
| `usb/platform/win32/win32_watcher.cpp`, `folder_picker.cpp` | Fenêtre cachée de premier niveau sur son fil, `WM_DEVICECHANGE`, demande d'éjection ; `IFileOpenDialog` |
| `usb/platform/linux/linux_watcher.cpp`, `folder_picker.cpp` | libudev + `mountinfo` ; `zenity` ou `kdialog` |
| `usb/settings/usb_settings.*` | `usb.json` (réglages de l'utilisateur, clés virtuelles), écriture atomique |
| `usb/io/buffered_reader.*`, `native_path.h` | Lecture par un fil d'E/S abandonnable ; chemins longs |
| `tests/test_usb_{sources,io,network}.cpp`, `tests/usb_io_support.h` | Tests |

| Modifiés | Changement |
| --- | --- |
| `usb/audio/track_source.*` | Lecture par le fil d'E/S ; résultat `NetworkStalled` ; `stalled()` |
| `usb/audio/audio_engine.*` | `NetworkLost`, `abortIo()`, `setIoPolicy()` ; pause puis reprise à la même position |
| `usb/library/scanner.*` | `stop()` borné : un scan bloqué est abandonné |
| `core/platform_paths.*` | `settingsDir()` (réglages de l'utilisateur) |
| `tools/usb_probe.cpp` | Commande `--cles` |
| `cmake/usb.cmake`, `install_dependencies.sh`, `THIRD_PARTY.md` | `cdp_usb_sources`, libudev (Linux) |

Aucune nouvelle dépendance Windows ; Linux : `libudev-dev` (déjà présent avec systemd).

### Commandes

```text
usb_probe --cles                                  clés USB présentes et clés virtuelles (usb.json)
usb_probe --cles --surveiller 60                  signale insertions, retraits, coupures réseau
usb_probe --cles --ajouter dossier                crée une clé virtuelle (8 au plus)
usb_probe --cles --retirer identifiant            la retire, avec son index et sa reprise
usb_probe --cles --choisir                        sélecteur de dossier du système
```

### Vérifications

| Vérification | Résultat |
| --- | --- |
| `ctest` Windows x64 | 52/52 |
| `ctest` Linux x86-64 (Debian 13, libudev) | 52/52, compilation sans avertissement |
| Sans le tuner ; sans le lecteur USB | 25/25 ; 23/23 |
| ASan, UBSan, TSan : tests du lecteur USB (E/S, réseau, sources, Store, scanner, moteur) | aucun rapport |

### Mesures

| Mesure | Résultat | Seuil |
| --- | --- | --- |
| Arrêt d'une lecture bloquée (abortIo + Stop) | 33 ms | < 200 ms (EF-SRC-04) |
| Fermeture du moteur pendant une lecture bloquée | 32 ms | sans attente |
| Destruction d'un lecteur dont le fil d'E/S est bloqué dans le système | < 1 ms | sans attente |
| Démarrage du gestionnaire avec une clé réseau qui ne répond pas | < 500 ms | ENF-09 |
| Coupure de 5 s, tampon plein (WAV, 2 Mo d'avance) | aucun manque, sinus continu à 10⁻³ | inaudible (EF-SRC-08) |
| Coupure au-delà de l'avance | pause ≈ 1 s après la fin des tampons, position conservée, reprise à la même position | pause et « RÉSEAU INDISPONIBLE » |

### Choix et interprétations

1. **Fil d'E/S unique pour le fichier en cours (§3.4).** Un fil lit en avance par blocs
   (64 Ko en local, 256 Ko en réseau) dans une file bornée (4 Mo en local, 16 Mo en
   réseau : plus de 10 s du format le plus lourd, PCM flottant 192 kHz) ; le décodage
   reçoit ses octets avec un délai. **Toutes** les pistes du moteur passent par lui,
   locales comprises : une clé arrachée en pleine lecture ne peut plus bloquer le
   moteur. Les outils (`--infos`) et les anciens tests lisent encore directement.
2. **Coupure réseau.** File d'octets vide et rien reçu pendant 2 s : pause, événement
   `NetworkLost`, position entendue conservée. L'appui sur Lecture rouvre le fichier à
   cette position (si le partage est encore perdu, nouvelle pause au bout de 10 s
   d'ouverture). L'« avance de 10 s » est une avance **en octets** : pour un MP3 à
   320 kbit/s, 16 Mo font plus de 6 minutes.
3. **Retrait de clé et fermeture.** `abortIo()` interrompt les attentes en moins de
   20 ms depuis n'importe quel fil ; il doit être suivi de `stop()`, `release()` ou
   `play()`. Un fil d'E/S bloqué dans le système est abandonné : il se ferme seul au retour
   du système. Le fichier reste alors tenu jusque-là, ce qu'aucun code ne peut empêcher.
4. **Erreur de lecture au milieu d'un fichier** (clé arrachée, secteur illisible) : la
   piste se termine à cet endroit et la file continue ; ce n'est ni une coupure réseau
   ni une piste marquée « ILLISIBLE » (EF-SRC-04 : « tolérer les erreurs d'entrée/sortie »).
5. **Identifiant d'une clé virtuelle** : empreinte du chemin **sans accès au système de
   fichiers** (sinon `weakly_canonical` sur un partage perdu bloque le démarrage). Deux
   chemins qui désignent le même dossier par un lien symbolique donnent deux clés ; les
   écritures `a/../b`, la casse (Windows) et la barre finale ne comptent pas.
6. **Au démarrage**, toutes les clés virtuelles sont hors ligne ; le premier contrôle,
   fait dans un fil, les signale (`KeyOnline`). Un contrôle qui ne revient pas dans 3 s
   rend « hors ligne » sans bloquer les autres, et n'est pas relancé tant qu'il dure.
7. **Dossier local disparu** : `KeyRemoved` (EF-SRC-14) ; **partage perdu** :
   `KeyOffline`, la clé reste insérée. La clé reste enregistrée dans les deux cas.
8. **Surveillance par relecture d'état** : à chaque notification du système, les
   volumes sont relus et comparés (`KeyTracker`), plutôt que d'interpréter chaque
   message. Windows : amovibles, ou fixes sur un bus USB (`IOCTL_STORAGE_QUERY_PROPERTY`),
   hors disque système, hors lecteur sans média. Linux : partitions `ID_BUS=usb` avec
   système de fichiers, montage cherché dans `mountinfo`, « CLÉ NON MONTÉE » après 2 s,
   et un montage tardif insère la clé. L'application ne monte jamais rien.
9. **Éjection demandée** (EF-SRC-12, Windows) : une poignée sur chaque volume est
   enregistrée ; à `DBT_DEVICEQUERYREMOVE`, le rappel `setPrepareRemoval` est appelé
   **de façon synchrone** (il doit arrêter la lecture et fermer les fichiers), puis la
   poignée est fermée et l'éjection acceptée. Sous Linux, il n'y a pas de demande
   équivalente : le démontage est fait par le système.
10. **Un scan bloqué est abandonné** : `LibraryScanner::stop(300 ms)`. Le fil ne
    rappelle plus rien et ne touche plus au Store.
11. **Réglages** : `usb.json` écrit de façon atomique (fichier temporaire puis
    renommage) ; `CDPLAT_IN3D_STATE_DIR` remplace le dossier des réglages et celui de la
    base, pour les tests.

### Défauts trouvés et corrigés pendant les essais

- **Arrêt d'une lecture bloquée en 250 ms** : la destruction du lecteur attendait son
  fil d'E/S bloqué. Elle n'attend plus quand ce fil est dans un appel système.
- **Démarrage retardé par un partage perdu** : l'identifiant d'une clé appelait
  `weakly_canonical`, qui interroge le réseau. Il est maintenant lexical.
- **Fil de scan détaché au sens strict** : à la fin d'un test, un fil détaché vivant
  faisait signaler une fuite par LeakSanitizer ; le fil est maintenant joint quand le
  scan se termine, et abandonné seulement s'il ne revient pas.

### Non vérifié

- **Aucune clé USB réelle n'a été branchée** : détection Windows (`WM_DEVICECHANGE`,
  `IOCTL_STORAGE_QUERY_PROPERTY`), éjection demandée, détection Linux (libudev,
  montage tardif, « CLÉ NON MONTÉE ») ne sont essayées qu'à vide (démarrage, arrêt,
  énumération) et par la logique commune (`KeyTracker`, `mountinfo`) avec des doublures.
  Scénarios manuels 1, 2, 3 et 14 à faire sur matériel.
- Partage SMB/NFS réel, GVFS, lecteur réseau Windows mappé (`DRIVE_REMOTE`),
  coupure de 5 s et de 20 s sur un vrai Wi-Fi (scénario manuel 6) : essayés seulement
  avec une lecture simulée qui se bloque.
- Sélecteur de dossier (`IFileOpenDialog`, `zenity`, `kdialog`) : compilé, jamais ouvert.
- Un contrôle de disponibilité bloqué dans le système est abandonné, mais son fil reste
  tant que le système ne le libère pas (au plus un fil par dossier à la fois).
- Le scan tient son fichier ouvert pendant la lecture des étiquettes (TagLib) : sur un
  partage perdu, ce fil est abandonné comme ci-dessus, pas interrompu.

### Exigences

| Exigences | État en J3 |
| --- | --- |
| EF-SRC-01, 02 | Faites ; essayées à vide seulement (voir « Non vérifié ») |
| EF-SRC-03 | `startupKey` : la dernière clé utilisée si elle est là et en ligne |
| EF-SRC-04 | Arrêt en 33 ms d'une lecture bloquée ; le déclenchement par la façade viendra en J4 |
| EF-SRC-05, 06, 07 | Faites et testées : création, type, 8 au plus (« 8 CLÉS AU MAXIMUM »), contrôle avec délai de 3 s |
| EF-SRC-08 | Blocs de 256 Ko, avance de 16 Mo, pause et reprise à la même position ; message `RÉSEAU INDISPONIBLE` affiché en J4 |
| EF-SRC-12 | Rappel synchrone d'éjection (Windows) ; non essayée sur matériel |
| EF-SRC-13 | Événements sans bascule : la décision de bascule est celle de la façade (J4) |
| EF-SRC-14, 15 | Faites et testées |
| ENF-09, 11 | Démarrage sans attente d'un partage perdu ; chemins longs |
| ENF-12 (réglages) | `usb.json` et `settingsDir()` ; `usb.conf` d'installation en J6 |

Reporté à J4 : choix du fil qui appelle `abortIo()` (rappel d'éjection), affichage des
messages, insertion automatique à partir de `startupKey`, enregistrement toutes les 5 s.

## J4 – Façade et bascule (en cours)

### Fait (étape 1 : façade 3D du lecteur USB)

| Élément | Fichiers |
| --- | --- |
| Mise en page (`usb.json` embarqué), contenu de l'afficheur, contacts | `usb/ressources/usb.json`, `usb/surface/` |
| Logique d'écran : veille, clé, scan, lecture, modes, navigation, source, reprise, volume, erreurs | `usb/ui/usb_controller.*`, `usb_view.*`, `usb_setup.*` |
| Façade 3D (plaque, port, voyant, afficheur, pochette, 7 touches, 3 touches de mode, 2 touches de bascule, curseur de volume) | `plugins/usb_gles/` |
| Hôte 3D : troisième appareil, bascule vers un appareil précis, `--source usb`, pile CD – tuner – USB | `plugins/host_gles/gles_host.cpp`, `plugins/common/host/source_switcher.*`, `main.cpp` |
| Moteur audio : répétition sans coupure, remplacement de la suite de la file (changement de mode en cours de lecture) | `usb/audio/audio_engine.*` |
| Tests : surface, logique d'écran (15 scénarios), rendu des écrans | `tests/test_usb_{surface,controller,render}.cpp` |

Les captures de chaque écran sont produites par `test_usb_render --output dossier`.

### Reste à faire dans J4

- Fait : touches de bascule USB et tuner sur les façades du lecteur de CD et du tuner
  (EF-NAV-01), même dessin que la façade USB.
- Fait : volume du lecteur de CD (EF-VOL-06 à 09). Gain appliqué à une copie des
  échantillons dans le fil audio (`AudioPlayer::setVolume/setMuted`), passage direct bit à bit
  à 100, rampe d'un secteur (13 ms), spectre pris avant gain ; réglage conservé dans
  `cd_volume.json` du cache ; touches `+`, `-`, `m` de la télécommande ; curseur et touche
  muet sur la façade 3D (en haut à droite, mêmes cotes que l'USB), molette ±2, appui sur la
  rainure ≤ 10. Test : `test_cd_volume`. Correction de `cdp::volumeGain(100)`, qui valait
  1,000000x au lieu de 1.
- Images de référence du lecteur de CD, du tuner et de la mini-chaîne : à régénérer après
  validation de l'auteur. Sous Linux (rendu logiciel), `test_gles_render` dépasse la
  tolérance (écart moyen jusqu'à 3,4 pour 2,5) à cause du curseur et de la touche muet
  nouveaux ; sous Windows il passe.
- Fait : pages 2D. Lecteur de CD : touches USB et TUNER et touche muet dessinées par
  pictogrammes (`glyphs.js`, commun aux pages), curseur de volume avec son geste calculé en
  C++ (`volume_slider.h`, test `testSliderGesture`) ; les images provisoires `usb_*.png`,
  `mute_*.png` et les anciennes `tuner_*.png` sont supprimées. Lecteur USB : page
  `plugins/usb_web/` (modèle C++ `UsbWebModel`, mêmes contacts et même afficheur que la 3D,
  JavaScript de rendu seulement), `UsbWebAppliance` dans l'hôte 2D, test `test_usb_web`.
  Vérifié par captures de la page dans Edge (pont simulé) et par un lancement de
  `cdplayer --ui 2d --source usb` de 15 s sans erreur JavaScript ; pas de clé réelle.
- Fait : spectre du son réellement joué. Le fil audio dépose ses échantillons, avant volume,
  dans un anneau sans verrou (`SpectrumTap`) ; `AudioEngine::spectrum()` en tire 14 bandes
  logarithmiques (50 Hz à 16 kHz, pente de 3 dB par octave, de −72 à −12 dBFS) par une FFT de
  1024 points sans dépendance. Zéros en pause, à l'arrêt ou si le rendu a cessé depuis plus
  de 150 ms. Test : `test_usb_spectrum` (FFT, anneau, bandes) et `testCoverAndSpectrum`.
- Fait : pochettes locales (EF-COV-01, étapes 1 et 2), `usb/ui/local_cover.*`. Image intégrée
  (couverture de face, sinon la première ; ID3v2, FLAC, MP4, Ogg par `complexProperties`), puis
  image du dossier (cover, folder, front, album, AlbumArt*, sans égard à la casse ; à défaut la
  plus grande image à peu près carrée ; un dossier « CD 1 » remonte d'un niveau). Décodage PNG
  et JPEG borné avant lecture (8 Mo, 8192 pixels de côté, 40 Mpixels), réduit à 512 pixels. Le
  chargement se fait hors du fil de l'interface (`CoverLoader`, dernière demande seulement, fil
  détaché à la destruction pour qu'une clé réseau morte ne retarde pas l'arrêt) ; une demande
  par album. Réglage `pochettes_locales`. Test : `test_usb_cover`. Un défaut trouvé en
  Linux par ce test (référence vers une copie temporaire de TagLib 2.0) est corrigé. Les images
  WebP du dossier sont ignorées ; la recherche en ligne reste pour J6.
- Fait : sous-menu d'une clé virtuelle (P16). Dans la liste des sources, un appui de 600 ms sur
  Lecture, ou sur le nom dans l'afficheur (écran tactile), ouvre RENOMMER / RETIRER pour une clé
  virtuelle (dossier ou réseau) ; une clé physique n'a pas de sous-menu, l'appui long valide
  comme un appui court. Préc. et Suiv. déplacent, Lecture valide, Stop ou Échap annule, 8 s sans
  action referment la liste. RENOMMER ouvre la saisie au clavier (30 caractères au plus, Retour
  arrière, Entrée valide, Échap annule, nom vide ignoré, casse et accents conservés,
  l'afficheur montrant la fin du texte) ; l'entrée est absente sans clavier
  (`UsbServices::keyboard`). RETIRER éjecte la clé si elle est insérée, puis la retire de la
  liste ; ses fichiers restent intacts. Le menu n'existe que dans la liste des sources : « clé
  virtuelle sélectionnée » est lu comme « sélectionnée dans la liste » (interprétation à
  confirmer). Une relecture de la liste (renommage) garde désormais la sélection sur la même clé.
- Fait : popup du décodeur AAC (EF-FMT-12), écran `DecoderHelp` : titre en rouge, consignes
  selon le système, « OK » ; Lecture, Stop, Entrée ou Échap le ferment ; une fois par mise en
  marche (les pistes AAC restent sautées). Les textes viennent de `messages_decodeurs.json`,
  partagé avec le tuner : `decoder_help` est déplacé dans la bibliothèque AAC commune
  (`plugins/common/aac/`, espace de noms `cdpaac`), le lecteur USB ne dépend toujours pas du
  tuner. Le fichier est copié dans les ressources même sans tuner.
- Tests : `testKeyMenu`, `testAacMissing` (popup), `testLcdPress`, `testLcdKeyMenuAndHelp`.
  `test_gles_plugin` ne teste plus la bascule vers le tuner quand le tuner n'est pas construit.
- Fait : images de référence `tests/references/usb` (18, dont sous-menu, saisie et popup AAC),
  `tests/references/3d` du lecteur de CD régénérées (curseur de volume, bouton muet), et
  `tests/references/chaine3` : mini-chaîne CD – tuner – USB (`test_stack3_render`, compilé
  quand les rendus du tuner et du CD le sont).
- Fait : passes ASan/UBSan et TSan sur les tests USB et le volume du CD ; une course sur la fin
  du sélecteur de dossier (J3) est corrigée (`Pending::done` atomique).

## J5 – Animation

Insertion et retrait de la clé en 3D (§10, EF-ANI-01 à 08).

### Fichiers

| Élément | Fichiers |
| --- | --- |
| Constantes (sections `sequence` et `cle` de `usb.json`, EF-ANI-05), `KeySequenceConfig`, `kUnitsPerMm` | `usb/ressources/usb.json`, `usb/surface/key_sequence.h`, `usb_layout.*` |
| Machine à états de l'insertion et du retrait (phases, recul, position de la clé, instant du clic) | `usb/surface/key_sequence.*` (`KeySequence`) |
| Suivi de la clé de la vue : insertion, retrait, remplacement, file d'événements, saut par un contact | `usb/surface/key_sequence.*` (`KeyShow`) |
| Cavité du port, modèle de la clé, dessin | `plugins/usb_gles/render/usb_scene.*`, `plugins/common/gles_core/geometry.*` (`extrudedPlateWithOpening`, `openingWalls`) |
| Intégration à l'appareil et à l'hôte : séquence sur place, angles propres, cadrage | `plugins/usb_gles/usb_appliance.*`, `plugins/common/host/appliance3d.h`, `plugins/host_gles/gles_host.cpp`, `plugins/common/gles_core/stack.*` |
| Clic d'insertion synthétisé | `usb/audio/audio_engine.*` (`playClick`) |
| Identité de la clé dans la vue (`keyId`) | `usb/ui/usb_view.*`, `usb_controller.cpp` |
| Tests et images de référence des phases | `tests/test_usb_key_sequence.cpp`, `test_usb_engine.cpp` (`testClick`), `test_stack3_render.cpp`, `tests/references/chaine3/cle_*.png` |

### Choix et interprétations à confirmer

- **`sequence` dans `usb.json`.** Le cahier place les constantes « dans la section `sequence` de
  `usb.json` ». J'ai pris la mise en page embarquée (`usb/ressources/usb.json`), comme le tiroir CD
  dans `ressources.json`, et non le fichier de réglages de l'utilisateur. Les dimensions de la clé
  et du port sont dans la section voisine `cle`. Le chargement refuse un connecteur qui ne tient
  pas dans le port.
- **Cavité réelle, sans `discard`.** Le cahier propose un `discard` des fragments situés derrière
  la façade. La plaque et la plaque en relief sont réellement percées et la cavité (12,5 × 5,1 mm,
  14 mm de fond) a ses parois, son fond et sa languette : le test de profondeur masque donc la
  partie entrée de la clé sans shader particulier.
- **Pivot sur place et cadrage.** L'insertion tourne autour du lecteur USB affiché, sans déplacer
  le pivot d'un boîtier à l'autre. Seul ce lecteur (et la clé à 5 mm de l'entrée) est cadré ; les
  deux autres boîtiers débordent en bas. Cadrer les trois boîtiers rétrécissait tout l'ensemble.
  Les angles (−25° et +10°, P17) passent par `IAppliance3d::ownAngles`.
- **Clé au repos.** Elle reste en saillie de 40 mm tant qu'une clé est insérée, y compris en veille
  (LED éteinte). De face, avec la façade de 150 mm de large, elle masque le port, l'inscription
  « USB · DIGITAL AUDIO » et une partie de la LED d'activité : c'est la conséquence des cotes du
  cahier, à juger sur image.
- **Quand l'animation est jouée.** Seulement si le lecteur est affiché, en marche, que le réglage
  `animations` de `usb.json` n'est pas à non et que `CDPLAT_IN3D_REDUCE_MOTION` n'est pas défini.
  Sinon l'état suit la vue sans séquence (au démarrage, à l'arrivée par bascule, en veille).
- **Remplacement.** Une clé remplacée par une autre joue le retrait, puis l'insertion de la nouvelle
  quand le retrait est fini ; un changement arrivé pendant une séquence attend sa fin et seul le
  dernier état compte.
- **Contacts.** Un clic, une touche ou la molette pendant l'animation la terminent et sont
  consommés ; le déplacement et le relâchement du pointeur sont ignorés.
- **Clic.** Sinusoïde de 2,4 kHz à décroissance rapide, 35 ms, mélangée à la sortie ouverte quand
  aucun son ne joue ; elle suit le volume et le muet. Joué si `sons_interface` est vrai.
- **Mini-chaîne.** Les références `vers_usb_*` ont été régénérées : la façade du lecteur USB a
  maintenant un port percé.

### Vérifications

- Windows : 61 tests sur 61 ; Linux : 61 sur 61, sans avertissement.
- `test_usb_key_sequence` : durées (2,4 s l'insertion, 2,1 s le retrait), phases, positions (5 mm à
  l'entrée, 16,5 mm d'insertion, jeu de 0,5 mm, dépassement de 0,5 mm), saut, file, remplacement.
- `test_stack3_render` : images des phases d'insertion (6) et de retrait (5).
- Démarrage du programme sur le lecteur USB vérifié par une capture.

### Non vérifié

- Insertion et retrait d'une vraie clé pendant que le programme tourne, et le son du clic sur une
  vraie carte son. Aucune des séquences n'a été vue en mouvement : seules les images fixes des
  phases ont été examinées.
- Cadence des séquences sur une petite carte (qualité basse).

### Exigences

EF-ANI-01 à EF-ANI-08 (le son est joué sous la seule condition `sons_interface`).

## J6 – Pochettes et finitions

Pochettes en ligne (§7), reprise à l'écran (§8.6), installation (§11.3), scénarios manuels et matrice
de traçabilité (§12).

### Fichiers

| Élément | Fichiers |
| --- | --- |
| File unique des requêtes MusicBrainz (une par seconde pour tout le programme, lecteur de CD compris), SHA-1, normalisation et index commun des pochettes | `plugins/common/online/` (`cdp_online`), `src/MusicBrainzClient.cpp` (utilise la file commune), `plugins/common/cover_art_service.cpp` (le CD inscrit ses pochettes dans l'index) |
| Recherche MusicBrainz (EF-COV-02, 03, 09), 503 avec délais, plafond de 7 requêtes | `usb/cover/mb_search.*` |
| CoverService : cache commun, cache négatif, Cover Art Archive, file à priorités, adresse de contact | `usb/cover/cover_service.*`, `http.h`, `http_curl.cpp`, `image_reduce.*` |
| Cache négatif de 30 jours (schéma 2 du Store, migration 1 → 2 sans nouveau scan) | `usb/store/store.*` |
| Chaîne dans le contrôleur : images locales, cache, MusicBrainz, voisins de la navigation, avis et popup de l'adresse | `usb/ui/usb_controller.*`, `usb_view.*`, `usb/surface/usb_lcd.cpp` |
| `usb.conf` posé par l'installeur, lu au démarrage ; réglage prioritaire de `usb.json` | `usb/settings/usb_settings.*`, `usb/ui/usb_setup.cpp` |
| Reprise : fondu d'entrée de 300 ms, piste disparue | `usb/audio/audio_engine.*`, `usb/ui/usb_controller.cpp` |
| Installeur Windows (champ « adresse e-mail » sous la finition, `/USB_CONTACT=`, `usb.conf`), paquet Debian (question `cdplat-in3d/usb-contact`), dépendances | `installer/usb.nsh`, `installer/finition.nsh`, `installer/cdplat-in3d.nsi`, `installer/debian/*`, `build_deb.sh`, `publish_windows.ps1`, `THIRD_PARTY.md`, `cmake/usb.cmake` (`usb_probe` installé) |
| Journal tournant 5 × 2 Mo (ENF-13) | `src/runtime_log.h` |
| Matrice de traçabilité et scénarios manuels | `tools/gen_traceability.py`, `docs/traceability.md`, `docs/scenarios_manuels_usb.md` |
| Tests | `test_online_common`, `test_usb_cover_service` (fixtures `tests/data/usb/musicbrainz/`), `test_usb_controller` (4 scénarios en ligne, popup, reprise), `test_usb_engine` (`testFadeIn`), `test_usb_store`, `test_usb_sources` (`usb.conf`), `test_runtime_log`, `test_debconf.sh`, `test_traceability` |

### Choix et interprétations à confirmer

- **P7, P8, P9 (proposals « avant J6 »).** Prises comme acceptées, comme les précédentes : 7 requêtes
  de recherche au plus par album, adresse de contact par fichier de réglages (sans saisie sur la
  façade), index commun sans éviction.
- **Index commun.** Un fichier JSON `cover_index.json` dans le cache, clé `sha1(artiste normalisé|album
  normalisé)`. La normalisation est propre à la bibliothèque commune (minuscules, lettres latines sans
  accents, ponctuation en espaces) : le lecteur de CD ne dépend pas de la bibliothèque du lecteur USB.
- **Choix du résultat.** Score MusicBrainz ≥ 85 et similarités ≥ 0,85 ; le meilleur est celui dont
  la somme des similarités est la plus haute, avec un bonus de 0,02 pour le type primaire Album et de
  0,01 pour l'année identique (sorties : 0,02 si le nombre de pistes correspond).
- **Ordre des 7 requêtes.** Groupe de sorties, sortie, recherche floue, album seul, enregistrement du
  premier titre, puis au plus 2 listes de pistes. Un 503 attend 2, 4 puis 8 s (chaque reprise passe
  par la file commune) et ne compte pas comme une requête de plus.
- **« Artistes divers ».** Recherche sur l'album seul ; le résultat doit être une compilation
  (groupe : type secondaire) d'un artiste « Various Artists » ; pas de recherche élargie.
- **Cache négatif.** 30 jours, seulement quand la recherche a abouti sans résultat ou que l'image de
  face n'existe pas. Réseau coupé, 503 ou réponse illisible : aucun cache négatif, retenté à la
  demande suivante (EF-COV-07).
- **Image enregistrée.** PNG ou JPEG de plus de 512 pixels : réduite par moyenne de boîte et
  enregistrée **en PNG**. L'encodeur JPEG de stb déclenche UBSan (décalage d'une valeur négative) :
  il n'est pas utilisé. Une image de 512 pixels ou moins, ou un WebP, est gardée telle quelle
  (le cache convertit le WebP).
- **Avis et popup (EF-COV-10).** Sans adresse valide, aucune requête n'est envoyée ; la première
  recherche demandée affiche 4 s « POCHETTES EN LIGNE : ADRESSE REQUISE », une fois par lancement.
  Si l'installeur n'a pas demandé l'adresse (pas de `usb.conf`) et qu'aucune n'est réglée, un popup
  s'ouvre à la première mise en marche, une seule fois (mémorisé dans la base) ; il n'est pas rouge.
- **Pochettes locales désactivées.** Le réglage `pochettes_locales: non` saute aussi l'étape
  « image locale » : la pochette vient du cache commun puis du réseau (EF-COV-01).
- **Reprise.** Le fondu d'entrée de 300 ms s'applique à la reprise acceptée. Une piste devenue
  introuvable reste proposée (titre : nom du fichier) et la lecture reprend alors au début de la
  portée, à zéro seconde (EF-PLY-12). Le seuil de 2 s de recul était déjà en place.
- **Voisins.** Au niveau « Albums » de la navigation, la pochette de l'album sélectionné et celle de
  deux albums de chaque côté sont demandées d'avance (priorité 1) ; l'album en cours a la priorité 0.
  Au plus 4 voisins attendent ; les plus récents sont gardés.
- **Version du User-Agent.** `PROJECT_VERSION` de CMake. Aucune donnée personnelle dans celui du
  lecteur de CD et du tuner.
- **Installation.** `usb.conf` est écrit même quand l'adresse est vide (l'adresse a été demandée) ;
  il est écrit en ANSI par NSIS, l'adresse étant de l'ASCII. Sous Windows il se trouve dans le dossier
  du programme, sous Linux dans `/etc/cdplat-in3d/`. Paquet Debian : dépendances `libtag2`,
  `libsqlite3-0`, `libudev1` (et FFmpeg si le lecteur USB est construit sans le tuner).
- **Matrice de traçabilité.** Générée à partir des en-têtes des tests (« Exigences couvertes ») et des
  identifiants cités dans leur code. `test_traceability` échoue si le fichier n'est plus à jour.

### Vérifications

- Windows : 65 tests ; Linux : 65 tests sur 65 ; sans tuner et sans USB : voir ci-dessous.
- Sanitizers : AddressSanitizer et UBSan, puis ThreadSanitizer, sans rapport sur les tests des
  pochettes, du contrôleur, du moteur, de la base, des sources, du journal et des briques communes.
  UBSan a trouvé l'encodeur JPEG de stb : remplacé par du PNG.
- Installeur Windows : script compilé avec NSIS ; installation silencieuse essayée (adresse valide,
  invalide, remplacée, conservée à la réinstallation, absente, formes refusées, désinstallation).
  Le paquet assemblé par `cmake --install` contient `usb_probe.exe`, `tag.dll`, `sqlite3.dll` et les
  pages `usb.*`.
- Scripts debconf essayés avec un faux debconf (défaut, valide, refusées, réinstallation, purge).

### Non vérifié

- Aucune requête n'a été faite vers MusicBrainz ou Cover Art Archive : tout est vérifié sur des réponses
  enregistrées (les formats réels peuvent différer des fixtures). La recette (scénarios 9, 22 à 24)
  demande l'accord de l'auteur.
- La page de l'installeur Windows en mode interactif (disposition du champ, message d'une adresse
  refusée) : le script compile et les chemins silencieux sont essayés, la page n'a pas été vue.
- Un vrai `.deb` (construction par `build_deb.sh`) et `dpkg-reconfigure` sur Debian.
- ENF-01, 04 et 06 ne sont pas mesurés (voir la matrice). ENF-14 est réalisé après J6 (section
  suivante).

### Exigences

EF-COV-02 à 10, EF-PLY-11 à 13, EF-INST-01 à 03, ENF-13.

## ENF-14 – Textes dans `usb_messages_fr.json`

Tous les textes affichés par le lecteur USB sont dans `usb/ressources/usb_messages_fr.json`,
embarqué dans le programme (`usb/messages/`, bibliothèque `cdp_usb_messages`). `message("clé")`
rend le texte ; `message("clé", {{"nom", valeur}})` remplace les `{nom}`. Une clé absente rend la
clé elle-même (visible à l'écran). `loadMessages()` remplace les textes (essai d'une traduction),
`resetMessages()` rétablit ceux du programme.

- **Déplacés** : textes de l'afficheur (`usb_lcd.cpp`), listes et niveaux de la navigation, mots du
  ReplayGain, erreurs et titres du contrôleur, sous-menu des clés, popup de l'adresse de contact,
  « CLE : nom » de la plaque (3D et page 2D), « SORTIE AUDIO INDISPONIBLE » et « FICHIERS ILLISIBLES »
  du moteur, nom d'une clé sans étiquette (Windows) et titre du sélecteur de dossier.
- **Restent hors du fichier** : les textes de la mise en page (gravures, légendes des touches),
  qui sont dans `usb/ressources/usb.json`, déjà externes ; le texte du popup AAC, dans
  `messages_decodeurs.json` (commun avec le tuner) ; les journaux et les diagnostics, destinés aux
  développeurs.
- **Garde-fous** (`test_usb_messages`) : le fichier est bien formé, les textes de l'afficheur sont en
  ASCII, chaque clé citée dans le code existe, chaque clé du fichier est utilisée, et plus aucune chaîne
  en majuscules ne subsiste dans les sources concernées.
- Le test `test_usb_controller` attendait la piste 2 après un appui sur Suivant, ce que la fin de la
  lecture (album de deux pistes très courtes) rendait aléatoire sous charge : l'attente est retirée.

## Issue #24 – Enrichissement de toute la bibliothèque en tâche de fond

### Fichiers

| Élément | Fichiers |
|---|---|
| Tâches persistantes (table `cover_jobs`, schéma 3, conversion 1 et 2 → 3 sans nouveau scan) | `usb/store/store.*` |
| Rang 2 du service, déclinaisons 128 et 256, issue définitive (`settled`) et informations MusicBrainz du résultat | `usb/cover/cover_service.*`, `usb/cover/image_reduce.*`, `usb/cover/mb_search.*` |
| Tâches, nouveautés, reprise (`CoverEnricher`) et fil dédié (`AsyncEnricher`) | `usb/cover/cover_enricher.*` |
| Albums de la clé confiés à l'enrichissement, résultats, nouvelle passe toutes les 10 minutes, avancement dans la vue | `usb/ui/usb_controller.*`, `usb/ui/usb_view.*` |

### Choix et interprétations à confirmer

- Les informations gardées sont le nom de la pochette, le titre et l'année de la sortie retenue sur
  MusicBrainz, en plus de l'artiste, de l'album, de l'année et des titres locaux. Elles ne
  remplacent aucune étiquette et ne sont pas encore affichées.
- L'enrichissement cherche aussi en ligne les albums qui ont une image locale : l'image locale reste
  celle affichée (EF-COV-01), mais les informations et les déclinaisons sont prêtes pour le carrousel.
- L'album sélectionné dans une nouvelle source passe par les rangs 0 et 1 existants, toujours avant
  le rang 2.
- L'avancement est exposé dans le modèle de vue (`coverJobsDone`, `coverJobsTotal`) ; aucune façade
  ne l'affiche encore.

### Vérifications

- `test_usb_cover_service` : noms et tailles des déclinaisons, recréation sans réseau, ordre des rangs
  (le rang 2 garde tout, dans l'ordre, et ne passe jamais devant), nouveautés seules au lancement
  suivant, reprise après réseau coupé et après arrêt, album sélectionné d'une nouvelle source traité
  avant la file, doublons et « Artiste inconnu ».
- `test_usb_store` : conversion d'une base de schéma 2 (index conservé) et opérations sur les tâches.
- `test_usb_controller` : toute la clé enrichie sans lecture, déclinaisons présentes, aucune requête
  au lancement suivant ; une seule recherche pour l'album joué et enrichi.
- Tous les tests sont hors ligne (réseau remplacé, état dans un dossier temporaire). Suite complète :
  102 tests réussis (Windows, `dev-check`).

### Non vérifié

- Une vraie bibliothèque de plusieurs milliers d'albums avec le vrai réseau (accord de l'auteur
  nécessaire) : durée, mémoire et absence de saccade (scénario 25).
- Android, Linux et Raspberry Pi : le code est commun, mais rien n'y a été lancé.

## Issue #25 – Carrousel des pochettes

### Fichiers

| Élément | Fichiers |
|---|---|
| Géométrie, pose des pochettes, contacts et coupure du texte, communs aux deux façades | `usb/surface/usb_carousel.*` |
| Pose, glissement, reflet et couleurs (bloc `carrousel`) et leur lecture | `ui/appareils/usb/scene.json`, `ui/schemas/appareils/usb/scene.schema.json`, `usb/surface/usb_style.*` |
| Image commune du CD vierge sur fond de boîtier, calculée une fois | `usb/ui/blank_cd.*` |
| Chargement des pochettes en 256 pixels hors du fil de rendu (image locale, puis cache commun) | `usb/ui/album_art.*` |
| Écran `Carousel`, ordre des albums, commandes, saisie de lettres, demandes au rang 1, modèle de vue | `usb/ui/usb_controller.*`, `usb/ui/usb_view.*` |
| Touches du contexte « carrousel » | `ui/commun/clavier.json`, `ui/schemas/commun/clavier.schema.json` |
| Contacts : boutons, pochettes, fond, glissé horizontal, molette | `usb/surface/usb_interaction.*` |
| Afficheur matriciel pendant le carrousel | `usb/surface/usb_lcd.cpp` |
| Dessin 3D (pochettes pivotées autour de l'axe vertical, reflets, fondu) ; touche Retour d'Android | `plugins/usb_gles/render/usb_scene.cpp`, `plugins/usb_gles/usb_appliance.cpp` |
| Page 2D : description du carrousel, liaisons `cdp_usb_getBlankCd` et `cdp_usb_getArt`, dessin en tranches verticales | `plugins/usb_web/usb_web_model.cpp`, `plugins/usb_web/usb_web_appliance.*`, `plugins/usb_web/web/usb.js`, `plugins/usb_web/web/usb.css` |

### Choix et interprétations à confirmer

- Le carrousel remplace la liste des artistes à l'arrivée d'une source ; la liste reste accessible par
  Stop puis NAVIG. Le cycle de NAVIG. devient Artistes → Dossiers → carrousel → lecture.
- « Ouvrir l'album : liste des titres, puis lecture comme dans la navigation actuelle » : comme la
  navigation, l'album est préparé sur sa première piste, l'écran de lecture montrant sa pochette et
  ses titres ; Lecture le démarre.
- « À l'entrée dans la navigation Albums » : le carrousel prend place dans le cycle de NAVIG. (après
  Dossiers) ; la liste texte des albums d'un artiste reste inchangée, avec son entrée « TOUT
  L'ARTISTE ».
- Inertie : au relâchement, la vitesse des 100 dernières millisecondes porte encore 250 ms, six
  albums au plus (`inertie_ms`, `inertie_max` du pack).
- Coins arrondis et ombre portée des pochettes ne sont pas faits : le CD vierge a déjà son ombre,
  et les pochettes restent carrées comme la vignette de la façade.
- L'ordre est celui de la navigation par artistes ; la saisie de lettres porte sur l'artiste.
- Le texte du CD vierge est écrit en couleur d'encre bleu nuit, centré au-dessus et au-dessous du
  trou ; la police est celle de la façade en 3D et une police manuscrite du système dans la page 2D.
- Dans la page 2D, les images passent par deux liaisons à la demande (encodées une fois par
  révision) au lieu d'être jointes à chaque état, pour ne pas alourdir les 30 envois par seconde.
- La touche Source ferme le carrousel avant d'ouvrir la liste des sources.

### Vérifications

- `test_usb_controller` : ouverture à l'insertion, pochette 256 d'un album connu et CD vierge des
  autres, déplacements par touches, molette et appuis, saisie « m », lecture préparée, cycle NAVIG.
  revenu centré sur l'album en cours, Échap ; image du CD vierge (taille, opacité, constance).
- `test_usb_surface` : poses, contacts (boutons, pochettes, fond), coupure du texte, appui, glissé,
  lancer (inertie bornée, aucune si le doigt s'est arrêté) et molette, avec une horloge simulée.
- `test_usb_render` : nouvelle image de référence `usb_carrousel_champagne.png` ; les autres images
  sont inchangées.
- `test_usb_web` : bloc `carousel` de la description (écran, géométrie, valeurs du pack, encre).
  `test_usb_web --export <dossier>` écrit aussi l'état d'un carrousel et l'image du CD vierge : la
  page a été ouverte hors de l'hôte, liaisons simulées, dans un Chromium sans écran, et l'image
  obtenue relue (perspective, reflets, texte du CD, icône de lecture, fondu d'une pochette).
- `test_no_hardcoded_ui` : les réglages et couleurs du carrousel sont dans le pack.
- Tous les tests sont hors ligne. Suite complète : 102 tests réussis (Windows, `dev-check`).

### Non vérifié

- La page 2D dans le vrai hôte WebView2 ou WebKitGTK, et sur écran tactile (scénarios 28 à 30).
- Android (touche Retour, scénario 32), Linux et Raspberry Pi : rien n'y a été lancé. Le dessin 2D
  en tranches peut être lourd sur un Raspberry Pi sans accélération ; à mesurer.

## Décisions de l'auteur (1ᵉʳ décembre 2026)

1. **Critère d'enchaînement des formats avec perte (§12)** : le seuil de
   −60 dBFS n'est exigé que des formats sans perte. Pour les autres, longueur
   exacte et sortie identique à la suite des pistes décodées séparément (le
   cahier est modifié en conséquence). Les tests ajoutent un garde-fou de 0,06
   qui détecterait un son muet, décalé ou manquant, et signalent
   « -60 dBFS non atteint » à titre d'information.
2. **Propositions P2, P3, P11, P18 et P19** (§14.2) : acceptées.
3. **J1 validé** ; J2 peut commencer.

## Base de données unique et persistante (issue #26)

### Réalisé

- Bibliothèque commune `cdp_userdb` (`core/user_db.*`, `core/sqlite_statement.h`) : ouverture de
  `cdplat.db` dans `cdp::dataDir()`, WAL, attente sur verrou, versions par domaine
  (`domaines`), journal des imports (`import_log`), sauvegarde avant conversion, base
  plus récente en lecture seule, base illisible mise de côté en `.corrompue`.
- Chemins : `dataDir`, `dataDirPath` (sans création), `userDbFile`, `coverDir`
  (`core/platform_paths.*`).
- Domaines : USB (`tracks`, `resume`, … version 3), CD (`cd_discs`, `cd_tracks`, `src/CdDiscStore.*`),
  index des pochettes (`cover_index`), web radios (`radio_*`, `radio/preset_store.*`).
  Chaque domaine ouvre sa propre connexion et ne connaît que ses tables.
- Reprise : copie de `usb.db` par l'API de sauvegarde, import de `musicbrainz_*.json`,
  `cover_index.json`, `etat.json`, déplacement des images de pochettes. Anciens fichiers conservés.
- Installeur Windows : commentaire et comportement (la base n'est jamais supprimée) ; paquet
  `.deb` : `libsqlite3-0` toujours en dépendance.

### Tests

- `test_user_db` (nouveau) : chemins, premier lancement, cycle d'un domaine, sauvegarde avant
  conversion, base plus récente, base illisible, copie d'un ancien fichier (contenu WAL compris),
  journal des imports, quatre fils concurrents.
- `test_usb_store`, `test_mb_parse`, `test_online_common`, `test_usb_cover_service`,
  `test_usb_sources`, `test_presets` : adaptés à la base unique, avec import des anciens fichiers.
- Tous les tests sont hors ligne et isolés (`CDPLAT_IN3D_DATA_DIR`) ; le vrai profil n'est pas touché.
  Suite complète : 103 tests réussis (Windows, `dev-check`).

### Non vérifié / à décider

- Android (choix de l'auteur : sauvegarde automatique) : la base est dans `files/state/data`, que la
  sauvegarde automatique d'Android (`allowBackup="true"`) inclut ; elle est restaurée à la
  réinstallation. Non essayé sur appareil.
- Linux et Raspberry Pi : rien n'y a été lancé.
- Version 3.7.0 (évolution), confirmée par l'auteur.
