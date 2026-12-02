# Lecteur USB : réalisation

Mise en œuvre du
[cahier des charges](Cahier%20des%20charges%20%E2%80%94%20Lecteur%20USB%20d%C3%A9mat%C3%A9rialis%C3%A9.md)
(version 2.1). Un jalon ne commence qu'après validation du précédent (§13).

| Jalon | État |
| --- | --- |
| J1 – Socle audio | **Validé** par l'auteur (1ᵉʳ décembre 2026) |
| J2 – Bibliothèque | **Réalisé, à valider** (2 décembre 2026) |
| J3 à J6 | Non commencés |

Le lecteur USB n'apparaît pas encore dans le programme : J1 et J2 sont des
moteurs utilisés par l'outil en ligne de commande `usb_probe`.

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

## Décisions de l'auteur (1ᵉʳ décembre 2026)

1. **Critère d'enchaînement des formats avec perte (§12)** : le seuil de
   −60 dBFS n'est exigé que des formats sans perte. Pour les autres, longueur
   exacte et sortie identique à la suite des pistes décodées séparément (le
   cahier est modifié en conséquence). Les tests ajoutent un garde-fou de 0,06
   qui détecterait un son muet, décalé ou manquant, et signalent
   « -60 dBFS non atteint » à titre d'information.
2. **Propositions P2, P3, P11, P18 et P19** (§14.2) : acceptées.
3. **J1 validé** ; J2 peut commencer.
