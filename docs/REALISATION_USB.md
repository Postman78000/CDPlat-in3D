# Lecteur USB : réalisation

Mise en œuvre du
[cahier des charges](Cahier%20des%20charges%20%E2%80%94%20Lecteur%20USB%20d%C3%A9mat%C3%A9rialis%C3%A9.md)
(version 2.1). Un jalon ne commence qu'après validation du précédent (§13).

| Jalon | État |
| --- | --- |
| J1 – Socle audio | **Validé** par l'auteur (1ᵉʳ décembre 2026) |
| J2 à J6 | Non commencés |

Le lecteur USB n'apparaît pas encore dans le programme : J1 est un moteur en
ligne de commande.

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

## Décisions de l'auteur (1ᵉʳ décembre 2026)

1. **Critère d'enchaînement des formats avec perte (§12)** : le seuil de
   −60 dBFS n'est exigé que des formats sans perte. Pour les autres, longueur
   exacte et sortie identique à la suite des pistes décodées séparément (le
   cahier est modifié en conséquence). Les tests ajoutent un garde-fou de 0,06
   qui détecterait un son muet, décalé ou manquant, et signalent
   « -60 dBFS non atteint » à titre d'information.
2. **Propositions P2, P3, P11, P18 et P19** (§14.2) : acceptées.
3. **J1 validé** ; J2 peut commencer.
