# Tuner de web radios : réalisation et recette

État au 1ᵉʳ décembre 2026 de la mise en œuvre du
[cahier des charges](CDC_tuner_webradio_3D.md). Les phases P0 à P9 sont
réalisées, une branche et une pull request par phase (#3 à #12), à fusionner
**dans l'ordre**. La phase P10 (recette sur les cibles) reste **ouverte** : elle
demande le matériel, un lecteur de CD réel et l'écoute de stations réelles.

## 1. Organisation du code

| Dossier | Contenu |
|---|---|
| `plugins/common/gles_core/` | Socle 3D commun : caméra, géométrie, peintre, séquence et mini-chaîne |
| `plugins/common/host/`, `web_core/` | Contrats `IAppliance`, bascule, pont WebView |
| `plugins/host_gles/`, `host_web/` | Hôtes 3D et 2D : fenêtre et bascule, sans règle d'appareil |
| `plugins/player_champagne_gles/`, `player_champagne_web/` | Lecteur de CD |
| `radio/` | Moteur : annuaire, flux, décodeurs AAC, mémoires, réseau |
| `radio/ui/` | Logique d'écran et modèle de vue, indépendants de la façade |
| `radio/surface/` | Mise en page, contacts et contenu de l'afficheur, communs à la 3D et à la 2D |
| `radio/ressources/` | `webradio.json` (mise en page des façades), messages AAC |
| `plugins/radio_gles/`, `radio_web/` | Façades 3D et page 2D |

`test_dependencies` vérifie que le tuner et le lecteur de CD ne dépendent pas
l'un de l'autre, ni par les bibliothèques ni par les inclusions.

## 2. Vérifications effectuées

| Vérification | Résultat |
|---|---|
| `ctest`, Windows 10/11 x64 (GPU, ANGLE) | 40/40 |
| `ctest`, Linux x86-64 (Debian 13 sous WSL, rendu logiciel) | 40/40 |
| FFmpeg fourni sous Windows | aucun décodeur ni encodeur AAC (`test_codecs_fournis`, rejoué sur les DLL du paquet) |
| Décodage AAC-LC réel | Media Foundation (Windows) ; `libavcodec` et GStreamer (Linux) |
| Premier son, serveur local | 0,03 s, avec 2 s de tampon (la mesure sur Internet reste à faire) |
| Façades 3D et 2D | comparées visuellement aux trois images de référence |
| Mini-chaîne | première image identique à la façade quittée ; images de référence de chaque phase |
| Installeur Windows | compilé par utilisateur ; défauts, options, valeurs invalides, réinstallation et désinstallation conformes |
| Paquet `.deb` amd64 | construit et inspecté : FFmpeg de la distribution en dépendance, aucune bibliothèque FFmpeg ou AAC embarquée |
| Scripts debconf | testés avec un faux debconf |
| Requêtes sortantes | `User-Agent` générique ; seul le code du pays est transmis à l'annuaire |

Les tests n'utilisent ni Internet ni le cache de l'utilisateur
(`CDPLAT_IN3D_STATE_DIR`, `CDPLAT_IN3D_RADIO_SERVER`).

## 3. Décisions prises pendant la réalisation

La règle 5 demande de soumettre à l'auteur les décisions non couvertes.
**L'auteur a validé les décisions ci-dessous le 1ᵉʳ décembre 2026.**

1. **`interaction` et `popup_layout` restent dans le lecteur de CD** (§8.2) : ils
   dépendent de sa logique et de ses popups ; les mettre dans le socle aurait
   rompu la séparation des sources.
2. **Les appareils et la bascule sont créés par le plugin d'interface**, et non
   par `main.cpp` (§8.5) : la logique d'écran du lecteur de CD y vivait déjà.
3. **§5.2 corrigé** : au pas de la façade 1, les commandes de la façade 2 se
   chevauchaient ; leur pas est de 138.
4. **`.pls` et `.m3u`** sont développées par le programme, FFmpeg ne les lisant
   pas. Seules les adresses `http` et `https` sont suivies.
5. **Flux AAC brut** : l'analyse préalable de FFmpeg est omise ; sans décodeur,
   elle retardait le premier son d'une quinzaine de secondes.
6. **Contacts et afficheur en C++ pour la 2D** (`radio/surface`) : la page ne
   transmet que des positions.
7. **Bouton STATION, rotation rapide** : à partir de 6 crans en une seconde,
   chaque cran avance de 4 stations.
8. **Seuil des tests de rendu** : écart moyen de 2 sur GPU, 2,5 en rendu
   logiciel (le filtrage des textures diffère de celui du GPU des références).
9. **Réécriture partielle du dessin** : le tuner a son peintre dans le socle
   commun ; le rendu du lecteur de CD n'a pas été réécrit pour l'utiliser
   (risque de modifier ses images). Une partie du code des matières existe donc
   en double.

## 4. Limites connues

- **FFmpeg de l'utilisateur (Windows)** : il doit être de la même version majeure
  que celui du programme (`avcodec-63.dll` pour cette version) ; sinon il est
  ignoré. Media Foundation reste le premier choix.
- **HE-AAC et HE-AAC v2** : aucun fichier de test ; seul l'AAC-LC a été décodé.
- **`libfdk_aac`** : absent des machines d'essai, non testé.
- **Compilation ARM** (`arm64`, `armhf`) : non refaite. Elle demande les paquets
  de développement FFmpeg de l'architecture cible (`libavformat-dev:arm64`…), ou
  `-DCDP_BUILD_RADIO=OFF`.
- **Façades 2D** : vues dans WebView2 ; non vérifiées sous WebKitGTK. Les gestes
  à la souris et au doigt dans la WebView n'ont pas été essayés.
- **Pages de l'installeur** : leur apparence n'a pas été contrôlée à l'écran.
- **FFTW est sous licence GPL** : à régler avant toute diffusion publique du
  programme (publication du code sous GPL, licence commerciale, ou autre
  bibliothèque).

## 5. Recette à faire (P10)

Commencer par `webradio_probe --decodeurs --reseau`, puis
`webradio_probe --pays FR` et `webradio_probe --pays FR --ecouter 1`.

Sur Windows, puis sur chaque cible (Debian x86-64, Raspberry Pi 3/4/5, Orange Pi
PC, Orange Pi 4 Pro) :

- [ ] Une station de chaque format : MP3, AAC+, Opus, FLAC, HLS.
- [ ] Premier son en moins de 4 s après lecture (connexion de 10 Mbit/s).
- [ ] Titre en cours affiché ; logo de la station (façade 1).
- [ ] Coupure du réseau, puis rétablissement : la lecture reprend seule.
- [ ] Changement de pays par la touche PAYS.
- [ ] Mémorisation par appui long, puis écrasement d'une mémoire occupée.
- [ ] Boutons rotatifs au doigt sur écran tactile : sens et fluidité.
- [ ] VU-mètres qui réagissent au son (façade 2) ; aiguille du cadran sans
      saccade (façade 3).
- [ ] Bascule CD ⇄ tuner en 3D puis en 2D (`--ui 2d`).
- [ ] **Après un aller-retour vers le tuner, le CD se lit toujours** (la sortie
      audio du lecteur est fermée puis rouverte ; sous Linux, ALSA la réserve en
      exclusivité).
- [ ] Machine sans décodeur AAC (Windows « N », ou machine virtuelle) : popup,
      état « DÉCODEUR AAC ABSENT », puis lecture après installation.
- [ ] Raspberry Pi 3 : au moins 30 images/s en qualité basse, animation de
      mini-chaîne comprise ; moins de 35 % d'un cœur pour un MP3 à 128 kbit/s.
