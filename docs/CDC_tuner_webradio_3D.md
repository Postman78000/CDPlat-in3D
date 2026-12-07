# Cahier des charges technico-fonctionnel
## Tuner de web radios intégré à CDPlat-in3D : une mini-chaîne lecteur de CD + tuner (C++17 / OpenGL ES)

| Élément | Valeur |
|---|---|
| Projet | Dépôt `CDPlat-in3D`, à partir de la version 3.0.0 (branche `main`) |
| Livrable | **Un seul programme** (exécutable `cdplayer`, nom conservé) et **un seul installeur** par système, qui réunissent le lecteur de CD existant et le nouveau **tuner** de web radios. Les **sources du tuner sont séparées** de celles du lecteur de CD : les deux appareils ne partagent que des **bibliothèques de fonctions communes** (§8) |
| Modèle | Le lecteur de CD `cdplayer` et son interface 3D `plugins/player_champagne_gles/` : même style, même rendu, même taille de fenêtre, même caméra à faible perspective |
| Façades | Trois modèles, d'après les images de `resources/images/radioweb/` (§2) : **1 · Champagne — afficheur bleu**, **2 · Anthracite — afficheur ambre et VU-mètres**, **3 · Aluminium — cadran à aiguille** |
| Finitions | Chaque façade existe en métal brossé **champagne, argent et noir** (textures existantes de `resources/images/`) |
| Choix à l'installation | Finition du lecteur de CD (existant) ; façade et finition du tuner ; **pays de prédilection**. Valeurs par défaut du tuner : **façade 1, finition champagne** |
| Bascule | Un bouton de chaque appareil fait passer de l'un à l'autre, **dans la même fenêtre** : tuner ⇄ lecteur de CD (§3.12). **Le lecteur de CD est modifié en conséquence** (§8.5) |
| Interfaces | 3D (OpenGL ES), avec **repli 2D** (WebView) pour les deux appareils, comme le lecteur de CD aujourd'hui (§4.10) |
| Animation de mini-chaîne | À la bascule, et à chaque mise sous tension du lecteur de CD, les deux boîtiers apparaissent **empilés comme une mini-chaîne hi-fi** (tuner posé sur le lecteur de CD) ; l'animation finit sur la façade de l'appareil choisi (§3.13) |
| Annuaire des stations | Service public **Radio Browser** (`api.radio-browser.info`), filtré par pays |
| Cibles | Celles du lecteur de CD : Windows 10/11 x64, Debian 13 x86_64, Raspberry Pi 3/4/5, Orange Pi PC (armhf), Orange Pi 4 Pro |
| Documents de référence | [CDC_migration_interface_3D.md](CDC_migration_interface_3D.md) (règles du rendu 3D, cibles, contraintes OpenGL ES 2.0) ; [REALISATION_3D.md](REALISATION_3D.md) |

---

## 0. Règles impératives pour la réalisation

1. **Réutiliser, ne pas dupliquer.** Le rendu 3D du lecteur de CD (fenêtre SDL3, chargement OpenGL ES, shaders métal, finitions, matrice de points, analyseur de spectre, caméra, parallaxe, niveaux de qualité, picking) est extrait dans une bibliothèque commune (§8.2) utilisée par les deux appareils. **Le comportement du lecteur de CD ne change pas**, en dehors de ce que demande ce document (§8.5) : ses tests et ses images de référence restent identiques à chaque étape.
2. **La logique reste hors du rendu.** Un contrôleur d'interface `RadioUiController` est la seule source de vérité de l'écran (états des boutons, appuis longs, minuteries, popups, mode de mémorisation). Le code de rendu lit son modèle de vue et lui transmet les entrées, comme le fait `UiController` pour le lecteur de CD.
3. **Tous les tests passent** (`ctest`) à chaque étape, sous Windows et Linux, y compris ceux du lecteur de CD.
4. **Aucune donnée personnelle envoyée à l'extérieur.** Les requêtes HTTP portent un `User-Agent` générique (`CDPlat-in3D-WebRadio/<version>`), sans nom, adresse ni identifiant de l'utilisateur. Le pays choisi n'est transmis que comme critère de recherche à l'annuaire.
5. **Une branche par phase** (§11) et une pull request par phase vers `main`. Une décision non couverte par ce document est **posée en question** à l'auteur, pas tranchée en silence.
6. Pas d'animation à la mise sous tension du tuner par son bouton de marche : contrairement au lecteur de CD, il s'allume **instantanément** (§3.9). **Seule exception** : l'animation de mini-chaîne jouée à la bascule (§3.13).
7. **Sources séparées.** Le code du tuner est dans ses propres dossiers (§8.1) et ne dépend jamais des sources du lecteur de CD, ni l'inverse. Les deux appareils ne partagent que des **bibliothèques communes**. L'hôte, qui les réunit dans le programme, ne contient aucune règle propre à l'un ou à l'autre. Les dépendances entre cibles CMake sont vérifiées par un test (§9).
8. **Aucun code ni bibliothèque soumis à licence de brevet n'est fourni avec le programme** (installeur, archive, paquet). Un format breveté, l'AAC aujourd'hui, est décodé **uniquement** par une bibliothèque déjà présente sur le système d'exploitation ou installée par l'utilisateur. Si aucune n'est disponible, le programme **prévient l'utilisateur** de ce qu'il doit installer, à ses frais (§3.14). Le code prévoit **plusieurs bibliothèques** de décodage, essayées dans un ordre défini.

---

## 1. Objectifs et périmètre

### 1.1 Fonctionnels

- Écouter des web radios dans une **façade 3D réaliste**, vue de face avec un léger relief et un parallaxe discret, comme le lecteur de CD.
- Parcourir les stations **du pays de prédilection**, et celles d'**autres pays** par une popup.
- **Les mêmes commandes sur les trois façades**, chacune dans son style (§2.4).
- **Huit mémoires** par façade pour les stations préférées : rappel d'un appui, mémorisation par appui long sur la touche mémoire (§3.5).
- Afficher la station, le titre en cours, le format du flux, l'état du tampon et la qualité de réception.
- Instruments **analogiques modélisés en 3D** : VU-mètres à aiguille (façade 2), cadran à aiguille (façade 3), boutons rotatifs moletés (VOLUME sur les trois façades, STATION sur les façades 2 et 3).
- **Analyseur de spectre** du lecteur de CD réutilisé sur la façade 1.
- **Passer du tuner au lecteur de CD, et inversement**, d'un appui sur un bouton présent sur les deux appareils, sans quitter le programme (§3.12).
- **Interface 2D de secours** pour le tuner comme pour le lecteur de CD (§4.10).

### 1.2 Techniques

- C++17, CMake et vcpkg, comme le reste du dépôt ; OpenGL ES 2.0 comme socle, ANGLE sous Windows, SDL3 pour la fenêtre et les entrées.
- Réception et découpage des flux par **FFmpeg** (`libavformat`, `libavcodec`, `libswresample`), compilé **sans** `--enable-gpl` et lié dynamiquement (LGPL 2.1). Décodage par FFmpeg des **formats libres de brevets** seulement (MP3, Vorbis, Opus, FLAC).
- Décodage de l'**AAC** (AAC-LC, HE-AAC, HE-AAC v2) par une **bibliothèque du système ou installée par l'utilisateur**, jamais fournie par le programme (règle 8, §3.14).
- Sortie audio par la classe existante `AudioOutput` (44,1 kHz, 16 bits, stéréo) ; rééchantillonnage par `libswresample`.
- Mise en page de chaque façade décrite dans un fichier JSON (§6), à la manière de `ressources.json` et de sa section `scene3d`.
- Repli 2D par la WebView déjà utilisée par le lecteur de CD (`--ui auto|3d|2d`).

### 1.3 Hors périmètre

- **Enregistrement du son** des flux dans un fichier. Il n'y a **ni touche ni procédure REC** ; le voyant ENREG. de la façade 2 signale la **mémorisation d'une station** (§3.5).
- Bluetooth, télécommande infrarouge, podcasts, radio FM/DAB, réveil et minuterie de sommeil.
- Animation à la mise sous tension du tuner par son bouton de marche (l'animation de bascule, §3.13, est dans le périmètre).
- Lecture simultanée du CD et d'une radio : un seul appareil est actif à la fois.

---

## 2. Analyse des façades

Les trois images de `resources/images/radioweb/` (1020 × 660 px) sont la **référence visuelle**. Elles sont recomposées dans une scène de **1024 × 600 unités**, comme le lecteur de CD (§5). Les tableaux suivants décrivent, élément par élément, la fonction déduite de l'image.

### 2.1 Façade 1 · Champagne — afficheur bleu

| Élément de l'image | Rôle | Comportement |
|---|---|---|
| Bandeau supérieur en relief, gravé « INTERNET radio » | Plaque décorative, équivalent du tiroir du lecteur de CD | Inscription gravée, sans fonction |
| « 📶 WI-FI · 4 BARRES » (gauche du bandeau) | **Indicateur réseau** | Icône à 4 arcs rétroéclairés selon la qualité du réseau (§3.7). Le texte indique le type de liaison : `WI-FI`, `ETHERNET` ou `HORS LIGNE` |
| « STÉRÉO · HD » (droite du bandeau) | **Indicateurs du flux** | Deux légendes rétroéclairées : `STÉRÉO` allumée si le flux a 2 canaux ; `HD` allumée si le débit est ≥ 256 kbit/s ou si le format est sans perte (FLAC) |
| Fenêtre carrée de gauche (logo « NOCTURNE / JAZZ · SOUL · GROOVE ») | **Logo de la station** | Icône de la station fournie par l'annuaire. À défaut, logo généré (§4.9), identique au modèle de l'image |
| LCD bleu, ligne 1 : « P3 ▸ EN DIRECT » et « MP3 128 kbps » | **État et format** | Mémoire en cours (`P1`…`P8`) ou position dans la bande (`18/64`), puis l'état (§3.3) ; à droite, codec et débit |
| LCD, ligne 2 (grands caractères) : « Nocturne Jazz » | **Nom de la station** | Défile s'il est trop long (§4.8) |
| LCD, ligne 3 : « Miles Davis – So What » | **Titre en cours** | Métadonnées ICY du flux (§3.4) |
| LCD, ligne 4 : « TAMPON ▬▬▬ 72 % » | **Remplissage du tampon** | Barre et pourcentage du tampon audio (§3.3) |
| LCD, bas : analyseur à 20 colonnes | **Analyseur de spectre** | Celui du lecteur de CD, sur 20 bandes (§4.6) |
| « MÉMOIRES » + touches 1 à 8 avec voyant | **Mémoires** | Appui court : rappel ; appui long : mémorisation (§3.5). Voyant bleu sur la mémoire de la station en cours |
| ♥ → remplacé par **PAYS** | **Choix du pays** | Le cœur de l'image est remplacé par une touche PAYS de même forme : icône globe et code du pays en cours (`FR`) rétroéclairés. Ouvre la popup PAYS (§3.2) |
| ⏮ / ⏭ | **Station précédente / suivante** | Dans la bande en cours (§3.2) |
| ▶ | **Lecture / pause** | §3.3 |
| ■ | **Arrêt** | §3.3 |
| 🔊 | **Coupure du son** | Comme 🔇 sur la façade 2 (§3.8) |
| *(nouveau)* bouton rotatif **VOLUME** | **Volume** | Bouton moleté dans la finition, repère cyan, à droite des touches (§4.3, §5.1) ; la valeur s'affiche 2 s dans la ligne 1 du LCD pendant le réglage (`VOLUME 42`) |
| ⏻ (anneau cyan) | **Marche / veille** | §3.9 ; anneau cyan allumé en marche |
| *(nouveau)* touche **CD** | **Bascule vers le lecteur de CD** | §3.12. Placée à gauche du bandeau, au style des touches mémoire ; icône disque et légende `CD` rétroéclairées |

### 2.2 Façade 2 · Anthracite — afficheur ambre et VU-mètres

| Élément de l'image | Rôle | Comportement |
|---|---|---|
| « WEBRADIO · TUNER » | Inscription gravée | — |
| Voyant **WI-FI** (vert) | **Réseau** | Allumé si une liaison réseau fonctionne ; éteint hors ligne |
| Voyant **FLUX** (orange) | **Réception du flux** | Fixe pendant la lecture, clignotant (2 Hz) pendant la connexion et la mise en tampon, éteint à l'arrêt |
| Voyant **ENREG.** (rouge, éteint sur l'image) | **Mémorisation** | S'allume 1 s quand une station vient d'être mémorisée (§3.5) |
| LCD ambre, ligne 1 : « P4 · CLASSIQUE » et « AAC+ 96 kbps » | **Mémoire et genre ; format** | Mémoire en cours ou position dans la bande, puis le genre (§3.2) ; codec et débit |
| LCD, ligne 2 (grands caractères) | **Nom de la station** | — |
| LCD, ligne 3 | **Titre en cours** | — |
| LCD, ligne 4 : « 44,1 kHz · STÉRÉO · 02:47 » | **Détails du flux** | Fréquence d'échantillonnage, `STÉRÉO` ou `MONO`, durée d'écoute de la station |
| LCD, en bas à droite : 5 barres croissantes | **Qualité de réception** | §3.7 |
| Deux VU-mètres à aiguille, « VU », −20 à +3 | **Niveau gauche et droit** | Instruments 3D (§4.4) |
| « ◀ STATION ▶ » + gros bouton moleté à repère orange | **Accord** | Bouton rotatif à crans : un cran envoie **la même commande** que ⏮ ou ⏭ (§2.4, §4.3). La légende n'est pas cliquable |
| Petit bouton rotatif + « VOLUME — 42 » | **Volume** | Rotation 0 à 100 ; valeur affichée en chiffres ambre à côté |
| Touches 1 à 8 avec voyant et légende (JAZZ, INFO…) | **Mémoires** | Comme la façade 1. La légende rétroéclairée sous le chiffre affiche le **genre** de la station mémorisée, ou `—` si la mémoire est vide |
| ♥ → remplacé par **PAYS** | **Choix du pays** | Comme la façade 1 : même forme que les autres touches anthracite, icône globe et code du pays |
| ⏮ ⏯ ⏭ ■ | Précédente, lecture/pause, suivante, arrêt | Comme la façade 1 |
| 🔇 | **Coupure du son** | Appui court : coupure ou rétablissement |
| ⏻ (orange) | **Marche / veille** | Icône orange allumée en marche |
| *(nouveau)* touche **CD** | **Bascule vers le lecteur de CD** | §3.12. Sous le bouton de volume, au style des touches anthracite ; icône disque et légende `CD` |

### 2.3 Façade 3 · Aluminium — cadran à aiguille

| Élément de l'image | Rôle | Comportement |
|---|---|---|
| « STREAM·DIAL » | Inscription gravée | — |
| « SIGNAL » + barre de 8 segments | **Qualité de réception** | Segments 1 à 5 verts, 6 et 7 ambre, 8 rouge (§3.7) |
| LCD cyan, ligne 1 : « P2 · JAZZ », « ◂ 18 / 64 ▸ », « FLAC 1411 kbps » | Mémoire et genre ; position dans la bande ; format | — |
| LCD, ligne 2 (grands caractères) et ligne 3 | Nom de la station ; titre en cours | — |
| Bas du LCD : cadran gradué 1 à 64 avec zones JAZZ, ROCK, CLASSIQUE, INFO, ÉLECTRO, MONDE, POP | **Cadran de la bande** | Graduation imprimée sur une bande de verre ; zones de genre calculées (§3.2) |
| Trait rouge vertical sur le cadran | **Aiguille d'accord** | Aiguille 3D qui glisse le long du cadran (§4.5) |
| Bouton rond rouge « SECTEUR » | **Marche / veille** | Bouton rond à capuchon rouge, rétroéclairé en marche |
| Touches 1 à 8 (soulignement cyan sur la 2) | **Mémoires** | Comme la façade 1. Le **soulignement lumineux cyan** remplace le voyant |
| FAV → remplacé par **PAYS** | **Choix du pays** | Même touche, icône globe et légende `PAYS` gravée ; ouvre la popup PAYS (§3.2) |
| PRÉC, LIRE, SUIV, STOP | Précédente, lecture/pause, suivante, arrêt | Comme la façade 1 ; légendes gravées sous l'icône |
| REC ● → remplacé par **MUET** | **Coupure du son** | Même touche, icône haut-parleur barré et légende `MUET` gravée ; comme 🔇 sur la façade 2 (§3.8) |
| Bouton moleté « STATION » | **Accord** | Comme la façade 2 |
| Bouton moleté « VOLUME » (repère rouge) | **Volume** | Comme la façade 2 ; la valeur s'affiche 2 s dans la ligne 1 du LCD pendant le réglage (`VOLUME 42`) |
| *(nouveau)* touche **CD** | **Bascule vers le lecteur de CD** | §3.12. Au-dessus du bouton SECTEUR, au style des touches de fonction ; icône disque et légende `CD` gravée |

### 2.4 Commandes communes aux trois façades

Les trois façades offrent **exactement les mêmes commandes**, avec le même comportement ; seule leur apparence change. `RadioUiController` ne connaît que ces commandes : son fonctionnement ne dépend pas de la façade affichée.

| Commande | Façade 1 | Façade 2 | Façade 3 |
|---|---|---|---|
| Marche / veille (§3.9) | Touche ⏻ | Touche ⏻ | Bouton rond SECTEUR |
| Bascule vers le lecteur de CD (§3.12) | Touche CD | Touche CD | Touche CD |
| Choix du pays (§3.2) | Touche PAYS | Touche PAYS | Touche PAYS |
| Station précédente / suivante (§3.3) | ⏮ / ⏭ | ⏮ / ⏭ **et** bouton STATION | PRÉC / SUIV **et** bouton STATION |
| Lecture / pause (§3.3) | ▶ | ⏯ | LIRE |
| Arrêt (§3.3) | ■ | ■ | STOP |
| Coupure du son (§3.8) | 🔊 | 🔇 | MUET |
| Volume (§3.8) | Bouton VOLUME | Bouton VOLUME | Bouton VOLUME |
| Rappel / mémorisation (§3.5) | Touches 1 à 8 | Touches 1 à 8 | Touches 1 à 8 |

- Le bouton **STATION** des façades 2 et 3 n'a pas de commande propre : chaque cran envoie la commande de ⏮ ou de ⏭, débounce de 600 ms compris. La façade 1, fidèle à son image, n'a pas de bouton STATION.
- Les **voyants et afficheurs** (indicateur Wi-Fi, voyants WI-FI / FLUX / ENREG., barre SIGNAL, VU-mètres, cadran, analyseur, logo) peuvent différer : ce ne sont pas des commandes.
- Les **icônes** suivent le style de chaque façade, mais restent reconnaissables : même pictogramme pour la même commande.

---

## 3. Spécification fonctionnelle

### 3.1 Annuaire des stations (Radio Browser)

- **Serveur** : liste des miroirs obtenue par résolution DNS de `all.api.radio-browser.info`, un miroir tiré au hasard, bascule sur un autre en cas d'échec. Délai de 10 s par requête.
- **Requêtes utilisées** :
  - `GET /json/countries` : codes ISO 3166-1 alpha-2, noms et nombre de stations, pour la popup PAYS ;
  - `GET /json/stations/search?countrycode=<XX>&hidebroken=true&order=clickcount&reverse=true&limit=500` : stations d'un pays ;
  - `GET /json/stations/byuuid?uuids=<uuid>` : rafraîchissement d'une station mémorisée dont le flux a cessé de répondre.
  - `GET /json/url/<uuid>` (compte des écoutes) : **désactivé par défaut**, activable dans la configuration.
- **Champs conservés** : `stationuuid`, `name`, `url`, `url_resolved`, `favicon`, `tags`, `countrycode`, `codec`, `bitrate`, `hls`, `lastcheckok`, `clickcount`.
- **Filtrage** : `lastcheckok = 1` et codec connu (MP3, AAC, AAC+, OGG, Opus, FLAC, HLS). Les stations AAC restent dans la bande même si aucun décodeur AAC n'est disponible : l'utilisateur est alors prévenu à la lecture (§3.14).
- **Cache local** (`cacheDir()/webradio/stations_<XX>.json`, et `countries.json`) valable 24 h. Sans réseau, le cache est utilisé quel que soit son âge ; sans cache ni réseau, le LCD affiche `HORS LIGNE`.
- **Usage privé** : l'annuaire sert à l'écoute personnelle, ses données ne sont pas redistribuées. Le service est cité dans `THIRD_PARTY.md`.

### 3.2 Bande de stations, genres et pays

**Bande** : liste ordonnée des stations que l'on parcourt avec ⏮/⏭ et le bouton STATION. Elle contient au plus `N` stations (`N = 64` par défaut, réglable), celles du **pays actif**.

**Genre** d'une station : premier de ses `tags` (dans leur ordre) reconnu par la table suivante ; `MONDE` si aucun n'est reconnu. La table est dans le fichier de configuration et se complète sans recompiler.

| Genre (ordre sur le cadran) | Exemples de tags reconnus (comparaison sans casse ni accent) |
|---|---|
| JAZZ | jazz, blues, swing, soul, funk |
| ROCK | rock, metal, punk, alternative, indie |
| CLASSIQUE | classical, classique, baroque, opera, symphonic |
| INFO | news, info, information, talk, politics, actualites |
| ÉLECTRO | electronic, electro, house, techno, trance, dance, lounge, chillout, ambient |
| MONDE | world, latin, reggae, african, folk, ethnic *(et tout tag non reconnu)* |
| POP | pop, hits, top 40, charts, variete, chanson, 80s, 90s, oldies |
| SPORT | sport, sports, football |

**Composition de la bande** :
1. Trier les stations du pays par popularité (`clickcount` décroissant).
2. Réserver d'abord à chaque genre présent `min(4, stations disponibles)` places, en prenant ses stations les plus populaires.
3. Compléter jusqu'à `N` avec les stations restantes les plus populaires.
4. Ranger la bande **par genre dans l'ordre du tableau**, puis par popularité.
5. Les zones du cadran (façade 3) sont les intervalles occupés par chaque genre ; un genre absent n'a pas de zone.

**Pays** :
- Le **pays de prédilection** est choisi à l'installation (§7). C'est le pays actif au premier lancement.
- La **popup PAYS**, ouverte par la touche PAYS, liste les pays dans cet ordre :
  1. **France** ;
  2. **États-Unis** ;
  3. **Royaume-Uni** ;
  4. tous les autres pays, par **ordre alphabétique** de leur nom en français. Le tri ignore les accents et la casse : « Équateur » est rangé à E.

  Chaque ligne indique le code, le nom et le nombre de stations (`FR  France  1 234`). Le pays de prédilection reste à sa place dans cet ordre, marqué `(préféré)`. À l'ouverture, la sélection est sur le pays actif. Les pays sans aucune station ne sont pas listés, sauf les trois premiers, toujours présents.
- Navigation : molette, glisser vertical, ⏮/⏭ ou rotation du bouton STATION pour déplacer la sélection ; une lettre au clavier saute au premier pays qui commence par elle ; clic, ▶ ou Entrée pour valider ; ■, Échap ou un appui sur PAYS pour annuler. Style, ouverture et fermeture : ceux de la popup Bluetooth du lecteur de CD.
- Valider un pays recharge la bande (cache ou annuaire, message `CHARGEMENT...`). Si la lecture était en cours, elle continue sur la station en cours jusqu'à un nouveau choix de station.
- Le pays actif est conservé entre deux lancements. Il ne modifie pas le pays de prédilection.

### 3.3 Lecture d'un flux

**États**, affichés en ligne 1 du LCD et transmis au modèle de vue :

| État | Texte LCD | Entrée dans l'état |
|---|---|---|
| ARRÊT | `ARRÊT` | ■, ou démarrage sans lecture automatique |
| CONNEXION | `CONNEXION...` | Lecture demandée |
| TAMPON | `MISE EN TAMPON` | Connexion établie, tampon sous le seuil de démarrage |
| DIRECT | `EN DIRECT` | Tampon au seuil ; le son sort |
| PAUSE | `PAUSE` | ▶/⏯ pendant la lecture |
| ERREUR | `FLUX INDISPONIBLE` | Échec après les nouvelles tentatives |
| HORS LIGNE | `HORS LIGNE` | Aucun réseau |
| DÉCODEUR ABSENT | `DÉCODEUR AAC ABSENT` | Flux AAC sans décodeur AAC sur la machine (§3.14) ; pas de nouvelle tentative de connexion |

**Règles** :
- **Ouverture** : `url_resolved`, sinon `url`. Les listes de lecture `.m3u8` (HLS) sont lues par FFmpeg ; les listes `.pls` et `.m3u`, qu'il ne lit pas, sont développées par le programme (première adresse). Seules les adresses `http` et `https` sont suivies.
- **Tampon** : PCM décodé dans un tampon circulaire. Le son démarre à 2 s de réserve ; la capacité est de 8 s. Le pourcentage affiché est le remplissage par rapport à la capacité.
- **Sous-alimentation** : si le tampon se vide, le son est coupé et l'état repasse à TAMPON jusqu'au seuil. Les sous-alimentations sont comptées pour la qualité de réception (§3.7).
- **Coupure réseau** : reconnexion automatique après 2, 5, 15 puis 30 s, répétée tant que la station reste sélectionnée et que la lecture est demandée. Après 3 échecs d'ouverture d'une station, l'annuaire est consulté (`byuuid`) pour obtenir une adresse à jour, puis l'état passe à ERREUR si l'échec persiste. ⏭ permet alors de passer à la suivante.
- **Pause** : le son est coupé et la réception s'arrête. La reprise repart **en direct** (pas de décalage dans le temps).
- **Arrêt** : déconnexion, tampon vidé. Le LCD garde le nom de la station.
- **Changement de station** pendant la lecture (⏮/⏭, bouton STATION) : le nom s'affiche aussitôt ; la connexion n'est ouverte que **600 ms après le dernier mouvement**, pour ne pas se connecter à chaque station traversée. À l'arrêt, le changement sélectionne sans lancer la lecture.
- **Rappel d'une mémoire** : sélectionne la station et lance la lecture, quel que soit l'état.
- ⏮/⏭ et le bouton STATION bouclent d'un bout à l'autre de la bande.
- **Durée d'écoute** (façade 2) : temps écoulé en état DIRECT depuis la sélection de la station, au format `mm:ss` puis `h:mm:ss`.

### 3.4 Métadonnées du titre

- Métadonnées **ICY** (`icy-metaint`, `StreamTitle='…'`) récupérées par FFmpeg (option `icy=1`). Les métadonnées des flux OGG/Opus (`ARTIST`, `TITLE`) et HLS (ID3) sont aussi lues.
- `StreamTitle` est découpé en artiste et titre au premier ` - `, puis affiché « Artiste – Titre ».
- **Encodage** : UTF-8 si le texte est valide en UTF-8, sinon Latin-1. Translittération pour la matrice de points par `toLcdAscii()` (existant).
- Sans métadonnées : affichage des trois premiers tags de la station (`JAZZ · SOUL · GROOVE`), sinon `—`.

### 3.5 Mémoires

- **Huit mémoires**, communes aux trois façades. Chacune contient une copie complète de la station (`stationuuid`, nom, adresses, icône, pays, codec, débit, tags, genre). Une mémoire se rappelle donc même hors de la bande, du pays actif ou du cache de l'annuaire.
- **Appui court** sur une touche mémoire : rappel et lecture (§3.3). Une mémoire vide affiche `MÉMOIRE 3 VIDE` pendant 2 s.
- **Appui long (2 s)** sur une touche mémoire : **seul moyen de mémoriser**. La station en cours y est enregistrée, que la mémoire soit vide ou occupée, en **écrasant** dans ce cas l'ancienne station. La progression de l'appui long est affichée comme pour le lecteur de CD (anneau ou voyant qui se remplit). Le LCD confirme pendant 2 s : `P3 ← NOCTURNE JAZZ` ; sur la façade 2, le voyant ENREG. s'allume 1 s.
- Si aucune station n'est sélectionnée, l'appui long affiche `AUCUNE STATION`.
- Le **voyant d'une mémoire** est allumé quand la station en cours a le même `stationuuid`.
- **Légende des mémoires** (façade 2 uniquement) : le genre de la station mémorisée (`JAZZ`, `INFO`…), sinon `—`.

### 3.6 Mémorisation : identique sur les trois façades

Il n'y a **ni touche REC, ni procédure REC, ni liste de favoris**. L'appui long sur une touche mémoire suffit pour enregistrer ou écraser une station, de la même façon sur les trois façades ; le raccourci Maj + 1 à 8 fait la même chose au clavier.

### 3.7 Réseau et qualité de réception

- **Qualité de réception** `q` entre 0 et 1, recalculée chaque seconde :
  `q = 0,5 × min(1, tampon / 2 s) + 0,3 × min(1, débit reçu / débit du flux) + 0,2 × (1 − min(1, sous-alimentations sur 60 s / 3))`.
  Arrêt ou hors ligne : `q = 0`.
- Affichage : façade 3, `round(8 q)` segments allumés ; façade 2, `round(5 q)` barres ; façade 1, voir ci-dessous.
- **Indicateur réseau de la façade 1** :
  - type de liaison : Windows, API WLAN (`WlanQueryInterface`) puis adaptateurs (`GetAdaptersAddresses`) ; Linux, `/proc/net/wireless` puis `/sys/class/net/*/operstate` ;
  - **4 barres** : en Wi-Fi, qualité du signal (0–100 %, par quarts) ; en Ethernet, 4 barres si la liaison est active ; à défaut d'information, `round(4 q)`.
- Voyant WI-FI de la façade 2 : allumé si une liaison est active, quel que soit son type.

### 3.8 Volume

- Volume logiciel de 0 à 100, appliqué au PCM avant `AudioOutput` sur une courbe logarithmique (−60 dB à 0 dB, 0 = silence). Valeur conservée entre deux lancements ; 42 au premier lancement.
- **Coupure** : 🔊 (façade 1), 🔇 (façade 2), MUET (façade 3), touche M ; appui court. Elle ne modifie pas la valeur du volume. Un changement de volume rétablit le son.
- **Bouton rotatif VOLUME**, sur les trois façades : 270° de course pour 0 à 100, de −135° à +135°.
- **Affichage de la valeur** : chiffres ambre à côté du bouton (façade 2) ; ligne 1 du LCD pendant 2 s (`VOLUME 42`, façades 1 et 3).
- La molette de la souris, hors des popups et des boutons rotatifs, règle aussi le volume (pas de 2). Il n'y a pas de popup de volume.
- Clavier : `+` / `−` (pas de 2), `M`.

### 3.9 Marche et veille

- **Un seul état de marche pour la mini-chaîne.** Au lancement, le programme affiche l'appareil utilisé en dernier (le lecteur de CD au tout premier lancement), **en veille** : façade éclairée, afficheurs, voyants et rétroéclairages éteints, sauf le voyant de veille du bouton de marche (faible). Le bouton de marche de l'appareil affiché allume ou éteint le programme.
- ⏻ / SECTEUR allume **instantanément**, sans séquence d'animation (l'animation de mini-chaîne n'est jouée qu'à l'arrivée par bascule, §3.13). Le LCD affiche `INTERNET RADIO` / `PRÊT` puis, si l'option `reprise_auto` est active (par défaut), relance la **dernière station écoutée**.
- La mise en veille arrête la lecture et éteint instantanément les afficheurs. Les aiguilles des VU-mètres retombent sur leur butée et le cadran de la façade 3 s'éteint, avec leur inertie physique (§4.4, §4.5).
- En veille, seuls ⏻ / SECTEUR et Ctrl+Q répondent ; la bascule n'est possible qu'en marche.

### 3.10 Clavier

| Touche | Action |
|---|---|
| Espace | Lecture / pause |
| S | Arrêt |
| ← / → | Station précédente / suivante |
| 1 à 8 | Rappel de la mémoire |
| Maj + 1 à 8 | Mémorisation directe (équivaut à l'appui long) |
| P | Popup PAYS |
| + / − / M | Volume / coupure |
| Échap | Ferme la popup |
| Ctrl+Tab | Bascule vers le lecteur de CD (§3.12) ; même raccourci sur le lecteur de CD, vers le tuner |
| Ctrl+Q | Quitter |

Les correspondances suivent `keymap.cpp` du lecteur de CD.

### 3.11 Persistance

`settingsDir()/webradio/etat.json` (`%APPDATA%\CDPlat-in3D` sous Windows, `~/.config/cdplat-in3d` sous Linux, stockage interne de l'application sous Android), hors du cache pour survivre à son nettoyage, écrit de façon atomique (fichier temporaire puis renommage) à chaque changement :

```json
{
  "version": 1,
  "volume": 42, "muet": false,
  "pays_actif": "FR",
  "derniere_station": { "...station..." },
  "reprise_auto": true,
  "memoires": [ { "...station..." }, null, null, null, null, null, null, null ]
}
```

Un fichier illisible est renommé en `etat.json.corrompu` et remplacé par les valeurs par défaut, avec une ligne dans `runtime.log`.

### 3.12 Bascule entre le tuner et le lecteur de CD

Le programme réunit les deux appareils ; **un seul est actif** à la fois. Chacun a un **bouton de bascule** vers l'autre :

| Appareil | Bouton | Active |
|---|---|---|
| Tuner | Touche **CD** (icône disque), dans les trois façades (§2) | Le lecteur de CD |
| Lecteur de CD | Bouton **`tuner`** existant dans `ressources.json` (en 2D, l'interrupteur « CD / TUNER » ; en 3D, l'icône antenne), aujourd'hui désactivé, **réactivé**. Il a déjà été **déplacé** à `[26, 86, 106, 32]`, à gauche du tiroir et aligné sur le cadre de la pochette, ce qui libère le tiroir en 3D et le logo « COMPACT disc » en 2D (§8.5) | Le tuner |

**Déclenchement** : appui court, appareil en marche, ou Ctrl+Tab. En veille, le bouton est inactif comme les autres. Un nouvel appui pendant la bascule est ignoré.

**Déroulement**, dans la même fenêtre et le même processus :
1. L'appareil actif **arrête la lecture** : le tuner se déconnecte ; le lecteur de CD arrête le disque **sans l'éjecter** et passe en veille (`enterStandby()` : il ne lit plus le lecteur). Il enregistre son état et **libère la sortie audio**.
2. L'hôte active l'autre appareil, qui **ouvre la sortie audio** à son tour.
3. **En 3D**, l'animation de mini-chaîne (§3.13) mène de la façade quittée à la façade choisie. **En 2D**, la nouvelle façade s'affiche aussitôt, sans animation.
4. L'appareil choisi démarre **allumé** :
   - le tuner relance la dernière station écoutée à la fin de l'animation ;
   - le lecteur de CD rouvre le lecteur et lance la détection du disque, comme à la mise sous tension.
5. L'appareil actif est enregistré : le prochain lancement l'affiche (§3.9).

**Disque inséré pendant l'écoute du tuner** : il n'est pas lu tant que le lecteur de CD est en veille ; il est détecté au retour sur le lecteur de CD.

**Option** `--source cd|radio` : appareil affiché au lancement, prioritaire sur celui enregistré.

**Délai visé** : moins de 100 ms entre l'appui et la première image de l'animation sur PC.

### 3.13 Animation de mini-chaîne

**Principe** : les deux appareils forment une **mini-chaîne hi-fi**. Le boîtier du tuner, de **même taille** que celui du lecteur de CD, est posé sur lui. L'animation reprend la séquence actuelle du lecteur de CD (`player_sequence`, `sequence_config.h`), avec un second boîtier. Elle finit face à l'appareil choisi.

**Composition de la scène** :
- **Boîtier du lecteur de CD** : inchangé. Façade du lecteur de CD dans sa finition, boîtier gris métallique, profondeur de 0,8 × la largeur, tiroir.
- **Boîtier du tuner** : même parallélépipède (1024 × 600 × 0,8 × 1024), même matière de corps, avec en façade **la façade et la finition choisies à l'installation du tuner**. Il est **posé directement** sur le dessus du lecteur de CD, **sans pieds** : les deux boîtiers sont empilés. La jonction est soulignée par une ombre de contact étroite (occlusion) sur le haut du lecteur de CD.
- Les façades sont exactement alignées en x et en z. Le tuner se trouve au-dessus, décalé de `600` unités en y.
- **Façade inactive** : celle de l'appareil qui n'est pas choisi reste **éteinte** pendant toute l'animation (afficheurs noirs, voyants éteints, aiguilles au repos, tiroir fermé).
- **Façade active** : afficheurs masqués pendant l'animation, comme aujourd'hui. Elle s'allume à la fin de l'animation.
- **Fond noir**, comme la séquence actuelle.

**Pose de départ et pose d'arrivée** :
- **Départ** : l'appareil que l'on quitte, vu de face dans sa pose de repos. La première image est donc celle que l'utilisateur voyait juste avant la bascule. Pour une mise sous tension normale du lecteur de CD, le départ est le lecteur de CD lui-même.
- **Arrivée** : l'appareil choisi, vu de face dans sa pose de repos. L'autre boîtier sort alors du cadre, au-dessus ou au-dessous.
- La transformation de la pile reste `model = T(centre) · Rx · Ry · T(−repos)`, comme dans `player_sequence`. Le point `repos` est le centre de la façade de départ pendant le recul, puis passe en douceur (ease-in-out) au centre de la façade d'arrivée pendant le retour.

**Phases selon l'appareil choisi** (durées et angles de `SequenceConfig` : rotation Y −45°, rotation X +30°, ease-in-out) :

| Phase | Vers le **lecteur de CD** | Vers le **tuner** |
|---|---|---|
| Recul et rotation | 1,0 s : la pile entière recule et tourne | 1,0 s : idem |
| Ouverture du tiroir | 0,8 s | — |
| Dépose du CD (pochette imprimée) | 0,8 s, attente de la pochette jusqu'à 3 s, comme aujourd'hui | — |
| Fermeture du tiroir | 0,8 s | — |
| Pause | — | 0,6 s : la pile reste immobile, vue de trois quarts |
| Retour | 1,0 s : face au lecteur de CD | 1,0 s : face au tuner |
| **Total** | 4,4 s (7,4 s au plus) | 2,6 s |

- Vers le lecteur de CD, **la scène du CD qui descend et se pose dans le tiroir est conservée telle quelle**. La seule différence avec la séquence actuelle est le boîtier du tuner posé dessus.
- **Cadrage automatique** pendant le recul et la pause : la marge de 10 % s'applique aux **deux boîtiers**, plus le tiroir sorti s'il y a lieu (`playerBoundingPoints` étendu au second boîtier). Recalcul au redimensionnement de la fenêtre, comme aujourd'hui.
- **Entrées** pendant l'animation : comme aujourd'hui, contacts et clics ignorés, clavier actif.

**Quand l'animation est jouée** :

| Situation | Animation |
|---|---|
| Bascule vers le lecteur de CD | Mini-chaîne, départ sur le tuner |
| Bascule vers le tuner | Mini-chaîne, départ sur le lecteur de CD |
| Mise sous tension du lecteur de CD par son bouton | Mini-chaîne, départ et arrivée sur le lecteur de CD |
| Mise sous tension du tuner par son bouton | **Aucune** (§3.9) |
| `reduce motion` / animations désactivées | Aucune, comme la séquence actuelle |
| Interface 2D | Aucune |

**Façades dessinées** : le programme connaît les choix des deux appareils (§4.2, §7). Le boîtier du lecteur de CD porte sa finition (`finition.txt`), celui du tuner sa façade et sa finition (`webradio.conf`). Valeur illisible : champagne pour le lecteur de CD, façade 1 champagne pour le tuner.

### 3.14 Décodeurs AAC : bibliothèques du système ou de l'utilisateur

**Principe** (règle 8) : le programme ne fournit aucun décodeur AAC. Il utilise le premier décodeur disponible sur la machine, choisi dans une liste ordonnée. FFmpeg, fourni avec le programme sous Windows, est compilé **sans** décodeur AAC (§7.1).

**Interface** `IAacDecoder` (sources du tuner, `radio/decoders/`) : `name()`, `probe()` (disponibilité et profils pris en charge : AAC-LC, HE-AAC, HE-AAC v2), `open(config)` avec l'`AudioSpecificConfig` ou des trames ADTS/LATM, `decode(trame) → PCM flottant`, `flush()`, `close()`. `StreamPlayer` envoie les trames AAC découpées par FFmpeg (`libavformat`) au décodeur choisi, puis rééchantillonne le PCM obtenu avec `libswresample`, comme pour les autres formats.

**Bibliothèques prévues**, dans l'ordre d'essai par défaut :

| Système | Ordre | Bibliothèque | Origine | Chargement |
|---|---|---|---|---|
| Windows | 1 | **Media Foundation**, décodeur AAC de Windows (`CLSID_CMSAACDecMFT`) | Fourni par Windows 7 et suivants, licence payée par Microsoft. Absent des éditions « N » sans le Media Feature Pack | `MFTEnumEx` à l'exécution ; aucun fichier fourni |
| Windows | 2 | **FFmpeg complet installé par l'utilisateur** (`avcodec-*.dll` avec le décodeur `aac`) | Téléchargé par l'utilisateur | `LoadLibrary` depuis le dossier indiqué par `ffmpeg_aac_dossier` (§6), sinon le `PATH` ; vérifié par `avcodec_find_decoder(AV_CODEC_ID_AAC)` |
| Linux | 1 | **`libavcodec` du système** (décodeur `aac`) | Paquet de la distribution (Debian, Ubuntu, Raspberry Pi OS, Armbian) | `dlopen("libavcodec.so.<N>")` ; vérifié par `avcodec_find_decoder` |
| Linux | 2 | **`libavcodec` du système, décodeur `libfdk_aac`** | Distributions qui retirent le décodeur `aac` natif (Fedora : `fdk-aac-free`) | Même bibliothèque, décodeur cherché par son nom |
| Linux | 3 | **GStreamer** (`decodebin` avec un greffon AAC installé : `avdec_aac`, `faad` ou `fdkaacdec`) | Paquets de la distribution | `dlopen("libgstreamer-1.0.so.0")` ; greffon cherché par `gst_element_factory_find` |

- Toutes ces bibliothèques sont **chargées dynamiquement à l'exécution** : le programme se construit, s'installe et démarre sans elles. Le paquet Debian les **recommande** (`Recommends`), il ne les fournit pas.
- **Ordre** modifiable par `decodeurs_aac` (§6), par exemple `decodeurs_aac=ffmpeg,mediafoundation`. Un nom inconnu est ignoré.
- **Choix** : au premier flux AAC, chaque décodeur de la liste est sondé dans l'ordre ; le premier qui prend en charge le **profil du flux** est retenu et mémorisé jusqu'à la fin de la session. Un décodeur qui échoue à l'ouverture ou pendant la lecture (5 erreurs de décodage consécutives) est écarté pour la session, et le suivant est essayé sans couper la station plus de 2 s.
- **Profil partiellement pris en charge** : un décodeur limité à l'AAC-LC peut lire un flux HE-AAC sans sa partie haute fréquence (son plus sourd). Il n'est retenu pour du HE-AAC qu'en l'absence de décodeur complet. Le LCD affiche alors `AAC+ (LC)` à la place de `AAC+`.

**Aucun décodeur AAC disponible** :
- La station AAC passe à l'état **`DÉCODEUR AAC ABSENT`** (nouvel état d'erreur, §3.3) ; ⏭ et les mémoires restent utilisables, et les stations MP3, Opus, Vorbis et FLAC fonctionnent normalement.
- **Première fois de la session** : une **popup** dans le style de la façade, sur le modèle de la popup PAYS, explique ce qu'il faut installer, selon le système détecté :
  - Windows édition « N » : « Installez le Media Feature Pack de Windows (Paramètres › Applications › Fonctionnalités facultatives). » ;
  - autre Windows sans décodeur : « Installez une version complète de FFmpeg (bibliothèques partagées) et indiquez son dossier dans webradio.conf (ffmpeg_aac_dossier). » ;
  - Linux : la commande de la distribution détectée (`/etc/os-release`), par exemple `sudo apt install ffmpeg` pour Debian et ses dérivées, `sudo dnf install ffmpeg-free` ou le dépôt RPM Fusion pour Fedora, sinon un texte générique.
- La popup précise : « Ces bibliothèques sont soumises à licence ; leur installation relève de l'utilisateur. » Elle se ferme par OK et n'est plus affichée de la session ; les fois suivantes, seul le LCD affiche l'état.
- Le texte de la popup vient d'un fichier de ressources (`webradio/ressources/messages_decodeurs.json`), pour suivre l'évolution des noms de paquets sans recompiler.
- L'outil `webradio_probe --decodeurs` liste les décodeurs AAC trouvés, leurs profils et celui qui serait retenu.

---

## 4. Rendu 3D

### 4.1 Principes communs

- **Caméra** : celle du lecteur de CD (`CameraConfig` : champ de vision de 20°, inclinaison de 4°, parallaxe de 3° et 2°, dérive au repos sur écran tactile). Faible perspective, vue de face. **Aucune séquence de mise sous tension.**
- **Matières** : shader `metal` avec la variante `MAPPED` pour la plaque et les touches, dans la finition choisie (§4.2). Brossage concentrique pour les touches et les capuchons de boutons rotatifs, horizontal pour la plaque, comme sur le lecteur de CD.
- **Relief** : chaque élément est un maillage généré par le code (`geometry.cpp`, `extrudedPlate`, `addBand`) dans le repère de la façade, avec ombre portée douce et occlusion ambiante (`facadeOcclusion`).
- **Afficheurs** : fenêtres encastrées sous verre (`glass.frag`), matrice de points 5×7 (`font5x7.h`) avec points éteints faiblement visibles. Couleur par façade : **bleu** (≈ #3A7BFF), **ambre** (≈ #FF9F1C), **cyan** (≈ #3FD8E0).
- **Gravures** (inscriptions, légendes) : encre de la finition (`finishColors.ink`), comme « COMPACT disc » sur le lecteur de CD.
- **Voyants** : demi-sphère émissive de 8 unités de diamètre, enchâssée dans un cerclage, avec halo additif léger en qualité moyenne et haute.
- **Niveaux de qualité** : bas, moyen et haut, choisis comme pour le lecteur de CD. En qualité basse : moins de segments (cercles, moletage), pas de halo ni de reflet de verre animé, ombre de l'aiguille simplifiée.
- **Picking** : rectangles arrondis pour les touches, **disques** pour les boutons ronds et rotatifs ; les zones ne se chevauchent pas (test automatique, §9).

### 4.2 Façades et finitions

| | Façade 1 | Façade 2 | Façade 3 |
|---|---|---|---|
| Plaque | Métal brossé, coins arrondis, 4 vis | Métal brossé, cadre biseauté, 4 vis | Métal brossé, 4 vis |
| Finitions | Champagne, argent, noir | Champagne, argent, noir | Champagne, argent, noir |
| Finition d'origine (image) | Champagne | Noir (anthracite) | Argent (aluminium) |
| LCD | Bleu | Ambre | Cyan |

- Les **trois finitions** utilisent les textures existantes : `metal_brosse_{champagne,argent,noir}_2048.png`, leurs cartes de rugosité et `metal_brosse_2048_normales.png`. La plaque, les touches, les boutons rotatifs et les bagues des instruments prennent la finition choisie.
- Éléments fixes, indépendants de la finition : capuchon rouge du bouton SECTEUR, cadrans crème des VU-mètres, aiguilles, verre, couleurs des LCD et des voyants.
- Résolution des choix au démarrage, dans l'ordre :
  1. options `--radio-facade 1|2|3` et `--radio-finish champagne|argent|noir` (l'option `--finish` existante reste celle du lecteur de CD) ;
  2. variables d'environnement `CDPLAT_IN3D_RADIO_FACADE` et `CDPLAT_IN3D_RADIO_FINISH` ;
  3. fichier `webradio.conf` écrit par l'installeur (§7) ;
  4. façade 1, champagne.

  Une valeur invalide en ligne de commande arrête le programme (code 2), comme `--finish` aujourd'hui.

### 4.3 Boutons rotatifs moletés (VOLUME : trois façades ; STATION : façades 2 et 3)

- **Géométrie** : cylindre de hauteur 18 (STATION) ou 14 (VOLUME), jupe moletée de 72 stries (36 en qualité basse), chanfrein supérieur, capuchon légèrement concave brossé de façon concentrique. Ombre portée sur la plaque et cuvette de 2 unités autour de la base.
- **Façade 1** : bouton VOLUME dans la finition de la façade, rayon 48, hauteur 14, légende `VOLUME` gravée au-dessus.
- **Repère** : trait cyan émissif (façade 1), point orange émissif (façade 2, STATION), trait clair (façade 2, VOLUME) ou trait rouge (façade 3), qui tourne avec le capuchon. Les reflets restent fixes, comme ceux du disque du lecteur de CD.
- **Interaction au doigt et à la souris : rotation circulaire.** Le bouton tourne **dans le sens où le doigt tourne autour de lui** : un cercle dans le sens horaire le tourne dans le sens horaire, un cercle dans le sens antihoraire le tourne dans le sens antihoraire. Le même geste vaut pour la souris, bouton gauche enfoncé.
  - **Angle du doigt** : à chaque événement, le point de contact est projeté sur le plan du dessus du bouton, par le même rayon que le picking. L'angle se mesure autour de l'axe du bouton avec `atan2`, dans ce plan et non en pixels d'écran : la perspective et le parallaxe ne faussent ni le sens ni l'amplitude.
  - **Rotation 1:1** : entre deux événements, le capuchon tourne exactement de l'écart d'angle du doigt. L'écart est ramené dans ]−180°, +180°], ce qui supprime le saut au passage de ±180°. Il est cumulé tant que le doigt reste posé.
  - **Sens** : le sens horaire est celui de la façade vue de face, comme le voit l'utilisateur.
  - **Capture** : le geste commence par un appui sur le bouton, puis reste attaché à ce bouton jusqu'au lever du doigt, même si le doigt sort du bouton. Pendant ce temps, le parallaxe est gelé et aucun autre élément ne réagit.
  - **Zone morte centrale** : tant que le doigt est à moins de 25 % du rayon du centre, l'angle est trop instable. Le bouton ne tourne pas, et la mesure reprend dès que le doigt s'en éloigne, sans à-coup.
  - **Conversion** : STATION, un cran tous les 15° cumulés, soit la commande ⏮ ou ⏭ (§2.4) ; VOLUME, 270° pour 0 à 100, avec arrêt aux butées. Au-delà d'une butée, l'excédent est ignoré, et revenir en arrière fait repartir le bouton aussitôt.
  - **Distinction avec un appui simple** : la rotation ne commence qu'après 4° de déplacement angulaire. Un simple contact ne fait rien.
  - Molette de la souris au-dessus du bouton : un cran, vers le haut = sens horaire.
- **STATION** : 24 crans par tour ; chaque cran envoie la commande de ⏮ ou de ⏭ (§2.4), avec un léger effet d'aimantation visuelle vers le cran. Rotation rapide (≥ 6 crans/s) : pas de 4 stations.
- **VOLUME** : continu, butées à ±135°.

### 4.4 VU-mètres (façade 2)

- **Boîtier** : fenêtre rectangulaire encastrée de 6 unités, bague biseautée dans la finition, verre bombé (reflet de `glass.frag`), cadran crème rétroéclairé chaud (éteint en veille : cadran gris foncé).
- **Cadran** : texture générée par le code, sans fichier graphique : arc gradué −20, −10, −5, −2, 0, +1, +3 ; zone rouge de 0 à +3 ; mention `VU`.
- **Aiguille** : lame 3D noire effilée (longueur 0,9 × hauteur du cadran), à 1,5 unité au-dessus du cadran, pivot sous le bord inférieur caché par une calotte noire. Son **ombre décalée** sur le cadran suit l'angle.
- **Mesure** : RMS par canal du PCM réellement envoyé à la sortie, à calculer dans un nouveau `LevelMeter` alimenté comme `SpectrumLCDAdapter::push_audio_samples`. Référence : **0 VU = −18 dBFS** (réglable).
- **Balistique VU** : système du second ordre, 99 % de la déviation en **300 ms ± 10 %**, dépassement de **1 % à 1,5 %**. Pas de temps fixe de 1/120 s, indépendant de la fréquence d'affichage. Le niveau reste à −20 (butée gauche) à l'arrêt, en pause et en veille.

### 4.5 Cadran et aiguille d'accord (façade 3)

- La partie basse de la fenêtre LCD est une **bande de verre imprimée**, et non des points de la matrice :
  - graduation de 1 à `N`, grands traits tous les 8 ;
  - numéros 1, N/4, N/2, 3N/4, N ;
  - noms des zones de genre centrés sur leur zone (§3.2), en petites capitales espacées, le genre en cours plus clair.
- **Aiguille** : tige 3D rouge (section 3 × 1,5 unités, légèrement brillante) qui coulisse sur un rail invisible, devant la graduation et derrière le verre. Ombre portée sur la bande.
- **Mouvement** : position cible `index / (N − 1)` sur la largeur de la graduation. Poursuite amortie critique, 250 ms pour un pas, continue pendant la rotation du bouton STATION.
- En veille : bande non éclairée, aiguille immobile à sa dernière position.
- Si la bande compte moins de stations que `N`, la graduation est recalculée sur le nombre réel de stations.

### 4.6 Analyseur de spectre (façade 1)

- Réutilisation de `SpectrumLCDAdapter` et du rendu `equalizer` du lecteur de CD, en **20 colonnes** de 20 segments, mono. Le nombre de colonnes et de segments est réglable (`equalizerColumns`, `equalizerRows`).
- Dégradé bleu du bas vers le haut et retombée de `equalizerDecayMs`, comme sur le lecteur de CD.
- Alimentation par le PCM décodé, à l'endroit où le lecteur de CD l'alimente avec les secteurs audio.

### 4.7 Touches, voyants et boutons de marche

| Type | Façade 1 | Façade 2 | Façade 3 |
|---|---|---|---|
| Touches de commande | Grandes, arrondies, brossage concentrique, icône gravée | Arrondies, dessus légèrement bombé, icône gravée | Rectangulaires épaisses, ombre basse marquée, icône et légende gravées |
| Touches mémoire | Basses, voyant rond à gauche du chiffre | Voyant au-dessus du chiffre, légende rétroéclairée dessous | Basses ; **barre lumineuse cyan** sous la touche active |
| Voyants isolés | Icône Wi-Fi à arcs, légendes STÉRÉO / HD | Trois voyants ronds (vert, orange, rouge) | Barre SIGNAL de 8 segments rectangulaires |
| Marche | Touche ; anneau d'icône cyan | Touche ; icône orange | **Bouton rond** à bague chromée et capuchon rouge concave |
| Touche PAYS (à la place de ♥) | Grande touche de commande, globe et code pays rétroéclairés | Touche anthracite, globe et code pays | Touche de fonction, globe et légende `PAYS` |
| Coupure du son | Grande touche 🔊 | Touche 🔇 | Touche de fonction MUET (haut-parleur barré) |
| Bouton VOLUME | Moleté, finition de la façade, repère cyan | Moleté, repère clair | Moleté, repère rouge |
| Touche CD (bascule) | Style touche mémoire, disque et `CD` rétroéclairés | Style touche anthracite, disque et `CD` | Style touche de fonction, disque et légende `CD` |

Comportement physique de toutes les touches : enfoncement, ressort au relâchement et voyant, avec les réglages `animations` du lecteur de CD (`press_ms`, `release_ms`, `release_overshoot`).

### 4.8 Afficheurs à matrice de points

- Tailles : lignes d'état en points de taille 1 ; nom de la station en taille 2 ; titre en taille 1,4 (façade 1) ou 1,2 (façades 2 et 3).
- **Défilement** d'un texte trop long : pause de 1,5 s, défilement à 40 unités/s, pause en fin de texte, retour au début.
- Messages temporaires (confirmation de mémoire, volume, erreurs) : 2 s par-dessus la ligne concernée, puis retour à l'affichage normal.

### 4.9 Logo de la station (façade 1)

- **Icône** : adresse `favicon` de l'annuaire, téléchargée par libcurl (10 s, 512 Ko au plus), puis convertie par `image_convert` (PNG, JPEG, WebP). Les fichiers ICO contenant une image PNG sont décodés. Mise en cache par `stationuuid` dans `cacheDir()/webradio/logos/`.
- **Logo généré** si l'icône est absente ou illisible, comme dans l'image :
  - cercle fin dans la couleur d'accent de la façade, avec un pictogramme d'ondes ;
  - nom de la station en capitales espacées ;
  - trois premiers tags séparés par ` · `.
- Fondu de 300 ms au changement de logo, comme la pochette du lecteur de CD.

### 4.10 Interface 2D de secours

Le tuner a, comme le lecteur de CD, une **interface 2D** dans la WebView, utilisée quand la 3D ne peut pas démarrer ou sur demande (`--ui 2d`). Le mode d'interface est le même pour les deux appareils.

- **Même logique** : la page 2D lit le modèle de vue de `RadioUiController` et lui transmet les entrées, par le même pont que le lecteur de CD (`web_bridge`). Aucune règle n'est réécrite en JavaScript.
- **Même mise en page** : la page est construite à partir de la section de la façade dans `webradio.json` (§6), en 1024 × 600, comme `app.js` le fait avec `ressources.json`.
- **Apparence** : plaque en image de fond tirée de la **texture de la finition choisie** (`web/assets/textures`, réduite à 1024 px) ; touches, voyants et légendes en HTML et CSS avec les icônes du tuner ; LCD à matrice de points dans la couleur de la façade, avec le rendu 2D existant ; logo de la station (façade 1).
- **Instruments** en SVG : VU-mètres à aiguille, cadran et aiguille d'accord, boutons rotatifs. Les **angles des aiguilles** (balistique VU, poursuite de l'aiguille d'accord) sont calculés en C++ et transmis par le modèle de vue : 2D et 3D affichent les mêmes valeurs.
- **Boutons rotatifs** : même geste circulaire que la 3D (§4.3), calculé dans le plan de l'écran.
- **Bascule** : changement de page immédiat, sans animation de mini-chaîne (§3.12).

---

## 5. Mise en page en 1024 × 600 unités

Les éléments sont repris des images, dont l'échelle passe de 1020 × 660 à **1024 × 600** : x × 1,004, y × 0,909. Les coordonnées sont celles de la mise en page : origine en haut à gauche, y vers le bas, rectangles `[x, y, largeur, hauteur]`. Elles sont **indicatives** : elles se règlent dans le fichier de configuration (§6), et un test vérifie l'absence de chevauchement (§9).

### 5.1 Façade 1

| Élément | Rectangle / centre |
|---|---|
| Vis | centres (20, 18), (1004, 18), (20, 582), (1004, 582), rayon 11 |
| **Touche CD** | [35, 32, 94, 61] |
| Bandeau « INTERNET radio » (à droite de la touche CD) | [140, 27, 849, 71] |
| Indicateur Wi-Fi (dans le bandeau) | [160, 50, 200, 24] |
| Légendes STÉRÉO · HD (dans le bandeau) | [800, 50, 170, 24] |
| Fenêtre du logo | [35, 114, 261, 333] |
| LCD | [314, 114, 675, 333] ; dans le LCD : état y + 27, nom y + 64, titre y + 106, tampon y + 135, analyseur [29, 164, 613, 154] |
| Légende « MÉMOIRES » | [34, 469, 100, 16] |
| Mémoires 1 à 8 | y = 462, hauteur 31, largeur 82, x = 156 + 89,25 × i |
| Commandes **PAYS** ⏮ ▶ ⏭ ■ 🔊 ⏻ | y = 507, hauteur 67, largeur 110, x = 35 + 120,8 × i (dernière touche jusqu'à x = 870) |
| **Bouton VOLUME** | centre (934, 518), rayon 48 ; légende `VOLUME` [884, 450, 100, 10] |

### 5.2 Façade 2

| Élément | Rectangle / centre |
|---|---|
| Inscription « WEBRADIO · TUNER » | origine (35, 34) |
| Voyants WI-FI, FLUX, ENREG. | centres (753, 34), (841, 34), (919, 34), diamètre 8, légende à droite |
| LCD | [35, 58, 690, 210] ; état y + 24, nom y + 80, titre y + 142, détails y + 192, barres de signal [620, 172, 40, 24] |
| VU-mètres gauche et droit | [35, 284, 336, 157], [389, 284, 336, 157] |
| Légende « ◀ STATION ▶ » | centrée en (869, 80) |
| Bouton STATION | centre (869, 205), rayon 80 (moletage) |
| Bouton VOLUME | centre (822, 360), rayon 32 |
| Légende et valeur du volume | [868, 343, 110, 14], [868, 362, 110, 16] |
| **Touche CD** | [878, 402, 108, 38] |
| Mémoires 1 à 8 | y = 456, hauteur 46, largeur 110, x = 35 + 120,4 × i |
| Commandes **PAYS** ⏮ ⏯ ⏭ ■ 🔇 ⏻ | y = 517, hauteur 57, largeur 125, x = 35 + 138 × i (pas relevé sur l'image : au pas de la façade 1, 120,8, des touches de 125 se chevaucheraient) |

### 5.3 Façade 3

| Élément | Rectangle / centre |
|---|---|
| Inscription « STREAM·DIAL » | origine (35, 34) |
| Légende « SIGNAL » et barre de 8 segments | légende alignée à droite sur x = 885 ; barre [893, 29, 96, 11], segments de 10 avec un écart de 2 |
| Fenêtre LCD (cadre chromé de 5) | [35, 59, 954, 282] ; état y + 26, nom y + 60, titre y + 105 ; genres y + 217 ; graduation y + 230 à y + 245 ; numéros y + 258 ; aiguille de y + 182 à y + 247, course de x + 33 à x + 921 |
| **Touche CD** | [41, 360, 74, 44] |
| Bouton SECTEUR | centre (78, 455), rayon 33 ; légende à y = 502 |
| Mémoires 1 à 8 | y = 411, hauteur 29, largeur 63, x = 151 + 69,3 × i |
| Fonctions **PAYS** PRÉC LIRE SUIV STOP **MUET** | y = 450, hauteur 70, largeur 86, x = 151 + 92,6 × i (6 touches, comme sur l'image) |
| Boutons STATION et VOLUME | centres (786, 455) et (931, 455), rayon 55 ; légendes à y = 523 |

---

## 6. Configuration

- **Fichier de mise en page** `webradio/ressources/webradio.json`, installé dans `web/assets/` comme `ressources.json`, avec une section par façade :

```json
{
  "version": 1,
  "bande": { "stations": 64, "places_par_genre": 4 },
  "genres": [ { "nom": "JAZZ", "tags": ["jazz", "blues", "swing", "soul", "funk"] } ],
  "audio": { "tampon_demarrage_s": 2, "tampon_capacite_s": 8, "vu_reference_dbfs": -18 },
  "annuaire": { "compter_ecoutes": false, "cache_h": 24 },
  "facades": {
    "1": { "lcd_couleur": "#3A7BFF", "elements": { "lcd": [314, 114, 675, 333] } },
    "2": { "...": "..." },
    "3": { "...": "..." }
  }
}
```

- Chaque élément de `elements` porte un **type** (`touche`, `touche_memoire`, `bouton_rotatif`, `bouton_rond`, `voyant`, `barre_voyants`, `lcd`, `logo`, `vu_metre`, `cadran`, `gravure`), son rectangle ou son cercle, sa commande et ses réglages de matière. Le rendu ne contient **aucune coordonnée en dur**.
- Les valeurs hors limites sont bornées, comme dans `scene_config.cpp`.

---

## 7. Installation

### 7.1 Windows (NSIS)

- **Un seul setup**, celui de CDPlat-in3D (`CDPlat-in3D-<version>-win64-setup.exe`, script `installer/cdplat-in3d.nsi`), installe le programme complet : lecteur de CD et tuner.
- **Pages**, après le choix du dossier :
  1. **Finition du lecteur de CD** : page existante (`installer/finition.nsh`), inchangée.
  2. **Façade du tuner** : trois boutons radio avec une vignette de chaque façade (rendu de référence réduit, §9). Façade 1 présélectionnée.
  3. **Finition du tuner** : champagne, argent, noir. Champagne présélectionnée. Même construction que la page de la finition du lecteur de CD.
  4. **Pays de prédilection** : liste déroulante des pays (nom français et code ISO), **dans le même ordre que la popup PAYS** (France, États-Unis, Royaume-Uni, puis les autres par ordre alphabétique), présélectionnée sur la région de Windows (`GetUserDefaultGeoName`), sinon France. La liste est **intégrée à l'installeur** : l'installation ne dépend pas du réseau.
- **Résultat** : `finition.txt` (existant) et `webradio.conf` à côté de l'exécutable, ce dernier au format `clé=valeur` en UTF-8 :

```
facade=1
finition=champagne
pays=FR
# facultatif (§3.14)
decodeurs_aac=mediafoundation,ffmpeg
ffmpeg_aac_dossier=
```

  Noms reconnus dans `decodeurs_aac` : `mediafoundation` (Windows), `ffmpeg` (FFmpeg de l'utilisateur sous Windows, `libavcodec` du système sous Linux), `fdk` (`libfdk_aac` par `libavcodec`, Linux), `gstreamer` (Linux). Valeur par défaut : `mediafoundation,ffmpeg` sous Windows, `ffmpeg,fdk,gstreamer` sous Linux.

- **Installation silencieuse** : options existantes, plus `/PAYS=BE`. La façade et la finition du tuner découlent de la couleur choisie une seule fois pour les trois appareils (`/FINITION=champagne|noir|argent|acajou` : champagne → façade 1, anthracite → façade 2, argenté → façade 3, acajou → façade 1) ; la langue (`/LANGUE=`, sinon langue officielle du pays : français ou anglais) est déduite du pays demandé une seule fois. Une valeur absente garde le choix d'une installation précédente, sinon la valeur par défaut ; une valeur invalide est ignorée, avec la valeur par défaut.
- La réinstallation présélectionne les choix précédents. La désinstallation retire `webradio.conf`, mais **conserve** les mémoires de l'utilisateur (`settingsDir()`).
- FFmpeg (DLL LGPL) et sa licence sont ajoutés aux fichiers installés et à la liste des fichiers obligatoires de `publish_windows.ps1`. Ce FFmpeg est compilé par un **port vcpkg de surcharge** (`vcpkg-overlay/ffmpeg`) avec `--disable-everything` puis seulement les éléments utiles : protocoles `http`, `https`, `hls` ; démultiplexeurs `mp3`, `aac`, `ogg`, `flac`, `mpegts`, `hls` ; analyseurs `aac`, `mpegaudio`, `opus`, `vorbis`, `flac` ; décodeurs `mp3`, `mp3float`, `vorbis`, `opus`, `flac`. **Aucun décodeur ni encodeur AAC** (`aac`, `aac_fixed`, `aac_latm`), ni aucun autre format breveté.
- `publish_windows.ps1` **refuse de publier** si une DLL FFmpeg fournie contient un décodeur AAC (contrôle par `test_codecs_fournis`, §9) ou si une bibliothèque AAC (`libfdk-aac`, `faad`) figure parmi les fichiers.
- Aucun décodeur AAC n'est installé : Media Foundation fait partie de Windows ; un FFmpeg complet reste à la charge de l'utilisateur (§3.14).

### 7.2 Debian

- **Un seul paquet**, `cdplat-in3d_<version>_<arch>.deb`, construit par `build_deb.sh`.
- Questions **debconf** ajoutées aux existantes : façade du tuner, finition du tuner, pays (`select`, valeur par défaut tirée du territoire de `LANG`, sinon `FR`). Les réponses sont écrites dans `/etc/cdplat-in3d/webradio.conf`.
- Dépendances ajoutées : `libavformat`, `libavcodec`, `libswresample`, **paquets de la distribution** (le paquet n'embarque aucune bibliothèque FFmpeg). Le décodeur AAC éventuel est donc celui de la distribution, installé par l'utilisateur ou son système.
- `Recommends` : `gstreamer1.0-libav` (troisième décodeur AAC possible, §3.14).

---

## 8. Architecture logicielle

### 8.1 Vue d'ensemble

```
cdplayer (exécutable unique)
 ├─ Hôte                        main, SourceSwitcher : appareil actif, bascule, marche/veille,
 │                              fenêtre et mode d'interface (3D ou 2D) ; aucune règle d'appareil
 ├─ Appareil « lecteur de CD »  sources actuelles : core/player_engine, src/,
 │                              plugins/player_champagne_web (UiController), plugins/player_champagne_gles
 ├─ Appareil « tuner »          sources séparées : radio/ (moteur), radio/ui (RadioUiController),
 │                              plugins/radio_gles (façades 3D), plugins/radio_web (page 2D)
 └─ Bibliothèques communes      cdp_platform, cdp_audio (AudioOutput, analyseur de spectre, LevelMeter),
                                cdp_ui_services (pochettes et logos, conversion d'images),
                                cdp_gles_core (rendu 3D), cdp_web_core (pont et LCD 2D)
```

- **Contrat commun** `IAppliance` (bibliothèque commune) : nom, mise en marche et en veille, modèle de vue, entrées, prise et libération de la sortie audio, dessin de la façade (active ou éteinte) en 3D, page en 2D. Le lecteur de CD et le tuner l'implémentent chacun dans leurs sources ; l'hôte ne connaît que ce contrat.
- **Tuner** :

```
RadioEngine                 thread de commandes, comme PlayerEngine
 ├─ StationDirectory        Radio Browser, miroirs, cache, composition de la bande
 ├─ StreamPlayer            FFmpeg : ouverture, découpage, décodage des formats libres,
 │    │                     rééchantillonnage, tampon, reconnexion
 │    ├─ AacDecoderChain    IAacDecoder : MediaFoundationAac (Windows), FfmpegAac, FdkAac,
 │    │                     GstreamerAac (chargés à l'exécution, §3.14)
 │    └─ AudioOutput        commun ; SpectrumLCDAdapter (commun) et LevelMeter (nouveau, commun)
 ├─ PresetStore             mémoires, état persistant (§3.11)
 └─ NetworkStatus           type de liaison et qualité Wi-Fi
RadioUiController           logique d'écran ; modèle de vue RadioViewModel
```

- `RadioEngine` reçoit des commandes (station suivante, rappel de mémoire…) et envoie des **événements** (`STATION_CHANGED`, `STREAM_STATE`, `STREAM_INFO`, `TITLE_CHANGED`, `BUFFER_LEVEL`, `SIGNAL_QUALITY`, `BAND_CHANGED`, `PRESETS_CHANGED`, `COUNTRY_LIST`, `ERROR`). Le mécanisme de rejeu de l'état au branchement de l'interface (`DiscStateReplay`) est repris : aucun événement n'est perdu au démarrage.
- `RadioUiController` est testable sans fenêtre ni réseau, comme `UiController`.
- **Les deux moteurs** existent pendant toute la vie du programme ; seul celui de l'appareil actif est en marche et tient la sortie audio.

### 8.2 Extraction du socle commun (phase P0)

Les fichiers génériques de `plugins/player_champagne_gles/` passent dans une bibliothèque statique **`cdp_gles_core`**, dossier `plugins/common/gles_core/` : `gl`, `gl_window`, `gfx`, `camera`, `quality`, `texgen`, `finish`, `surface`, `geometry` (primitives, boîtier, maillage de l'analyseur), `anim`, `keymap`, `types`, ainsi que les shaders et leur incorporation. Le plugin du lecteur de CD est lié à cette bibliothèque **sans changement de comportement** : ses tests et ses images de référence restent identiques. Les déplacements se font avec `git mv`. Les parties propres au lecteur de CD forment les cibles `cdp_cd_gles_core` et `cdp_cd_gles_render` ; la façade est séparée des primitives (`core/facade`).

**`interaction` et `popup_layout` restent dans le lecteur de CD** (décision de la phase P0) : le premier produit des commandes de `UiController`, le second décrit les popups Bluetooth, PIN et IR. Les placer dans le socle romprait la règle 7. Le tuner aura ses propres contacts (phase P3), bâtis sur les primitives communes (`Camera`, `quadContains`) ; ce qui s'avérera commun aux deux sera extrait à ce moment-là.

L'animation de mini-chaîne (§3.13) dessine les deux appareils dans la même scène :
- la **séquence** (`player_sequence`, `sequence_config.h`) et le **boîtier** passent dans `cdp_gles_core` ;
- chaque appareil fournit le dessin de **sa** façade par le contrat `IAppliance` : le tiroir et le disque restent dans les sources du lecteur de CD, les façades du tuner dans les siennes.

Chaque façade se dessine en deux modes : **active** (état venant du modèle de vue) et **éteinte** (aucun état). La séquence devient une `StackSequence` qui gère un ou deux boîtiers, l'appareil de départ et celui d'arrivée. Avec un seul boîtier, elle reproduit **exactement** la séquence actuelle, ce que vérifient les images de référence existantes.

### 8.3 Nouveaux éléments de rendu

À ajouter dans `cdp_gles_core`, car ils sont génériques :

- `knob` : bouton moleté ;
- `round_button` : bouton rond ;
- `led` : voyant et barre de voyants ;
- `needle_gauge` : VU-mètre ;
- `dial` : cadran à aiguille linéaire ;
- `logo_window` : fenêtre de logo.

### 8.4 Hôte et bascule

**Réalisation (phase P6)** : la logique d'écran du lecteur de CD vit dans le plugin d'interface ; les deux appareils et le `SourceSwitcher` sont donc créés par le plugin hôte (`plugins/host_gles` en 3D), et `main.cpp` lui transmet les options par l'environnement, comme les autres. Le dossier des états (`source.json`, tuner) et le serveur d'annuaire peuvent être remplacés par `CDPLAT_IN3D_STATE_DIR` et `CDPLAT_IN3D_RADIO_SERVER` : les tests n'utilisent ni le cache de l'utilisateur ni Internet.

`SourceSwitcher`, dans l'hôte :
- garde l'appareil actif, l'état de marche commun et les enregistre (`cacheDir()/source.json`) ;
- exécute la bascule (§3.12) : veille et libération de l'audio par l'appareil quitté, activation de l'autre, déclenchement de l'animation de mini-chaîne en 3D ;
- transmet les entrées à l'appareil actif seulement ;
- lit l'option `--source cd|radio`.

Les **plugins d'interface** deviennent des hôtes : le plugin 3D ouvre la fenêtre, la caméra et la séquence, puis demande à chaque appareil de dessiner sa façade ; le plugin 2D charge la page de l'appareil actif. Le repli automatique 3D → 2D reste celui d'aujourd'hui.

### 8.5 Modifications du lecteur de CD

| Fichier | Modification |
|---|---|
| `plugins/player_champagne/ressources/ressources.json` | Bouton `tuner` **déjà déplacé** (1ᵉʳ décembre 2026) de (457, 120, 150 × 45), qui chevauchait le tiroir et le logo « COMPACT disc », à `[26, 86, 106, 32]` : à gauche du tiroir, centré sur sa hauteur, aligné sur le cadre de la pochette. Placement vérifié sur le fond 2D par un montage ; hors de l'ouverture du tiroir 3D (marge de 4 respectée). Reste à faire : `disabled: false`, bouton momentané, sans `key_event` (l'action revient à l'hôte, pas au moteur) |
| `UiController` (`cdp_ui_core`) | Gestion du bouton `tuner` : nouveau crochet `UiHooks::switchSource`, appelé à l'appui ; le repli 2D en profite sans autre modification. Implémentation du contrat `IAppliance` pour le lecteur de CD |
| Plugin 3D | Devient l'hôte 3D (§8.4) ; raccourci Ctrl+Tab ; icône « antenne » existante (`texgen.cpp`) ; séquence de mise sous tension toujours en mini-chaîne (§3.13) |
| `main.cpp` | Crée les deux appareils et le `SourceSwitcher` ; options `--source`, `--radio-facade`, `--radio-finish` |
| `installer/cdplat-in3d.nsi`, paquet Debian | Pages et questions du tuner, FFmpeg (§7) |
| Tests | `test_scene3d_config` et `test_ui_controller` attendent aujourd'hui un bouton `tuner` absent ou désactivé : les mettre à jour. `test_geometry` vérifie que le tiroir est conservé avec le bouton activé. Images de référence 3D régénérées pour le nouveau bouton et pour la séquence en mini-chaîne |

Le reste du lecteur de CD ne change pas.

### 8.6 Bibliothèques et licences

| Composant | Usage | Licence |
|---|---|---|
| FFmpeg (`libavformat`, `libavcodec`, `libswresample`) | Flux HTTP/ICY/HLS, décodage MP3, Vorbis, Opus, FLAC | LGPL 2.1, **sans** `--enable-gpl` ; liaison dynamique ; licence copiée à l'installation. Sous Windows, compilé **sans AAC** (§7.1) ; sous Linux, bibliothèques de la distribution |
| Décodeurs AAC (Media Foundation, FFmpeg complet, `libfdk_aac`, GStreamer) | Décodage AAC, HE-AAC, HE-AAC v2 | **Jamais fournis** : système d'exploitation ou installation par l'utilisateur, à ses frais (règle 8, §3.14) |
| libcurl, nlohmann/json, SDL3, ANGLE, GLM, stb, libwebp, earcut | Déjà utilisés | Déjà cités dans `THIRD_PARTY.md` |
| Données de Radio Browser | Annuaire | **Usage privé**, sans redistribution des données ; service cité dans `THIRD_PARTY.md` |

`THIRD_PARTY.md` et `docs/README_BUILD.md` sont mis à jour.

---

## 9. Tests et validation

### 9.1 Automatiques (`ctest`)

| Test | Vérifie |
|---|---|
| `test_station_directory` | Lecture des réponses JSON (fichiers d'exemple), filtrage, table des genres, composition de la bande (N, places par genre, ordre), zones du cadran, cache expiré ou absent |
| `test_stream_player` | Serveur HTTP local qui diffuse un petit fichier MP3 de test avec métadonnées ICY : démarrage à 2 s de tampon, titre lu, coupure du serveur, puis reconnexion selon les délais, état ERREUR après les échecs |
| `test_aac_decoders` | Chaîne de décodeurs avec des décodeurs simulés : ordre par défaut et ordre de `decodeurs_aac`, nom inconnu ignoré, décodeur indisponible sauté, décodeur limité à l'AAC-LC retenu pour du HE-AAC seulement en dernier recours (`AAC+ (LC)`), bascule sur le suivant après 5 erreurs, aucun décodeur → état `DÉCODEUR AAC ABSENT` et popup une seule fois par session, texte de la popup choisi selon le système. Sur la machine de test, décodage réel d'un petit fichier ADTS (AAC-LC et HE-AAC v2) par chaque décodeur **présent** ; ceux qui sont absents sont signalés, sans échec |
| `test_codecs_fournis` | Les DLL FFmpeg du dossier d'installation Windows ne contiennent **aucun** décodeur ni encodeur AAC (`avcodec_find_decoder(AV_CODEC_ID_AAC)` nul), et aucun fichier `fdk-aac` ou `faad` n'est fourni ; lancé aussi par `publish_windows.ps1` |
| `test_icy` | Découpage `StreamTitle`, UTF-8 et Latin-1, titre vide |
| `test_presets` | Rappel, appui long sur une mémoire vide puis occupée (écrasement), mémoire vide rappelée, aucune station sélectionnée ; persistance et fichier corrompu |
| `test_radio_ui_controller` | Modèle de vue des trois façades : textes du LCD, voyants, débounce de 600 ms, **mêmes commandes produites par les trois façades** (un même scénario d'entrées donne le même résultat sur chacune), crans du bouton STATION identiques à ⏮/⏭, popup PAYS (France, États-Unis, Royaume-Uni en tête, puis ordre alphabétique sans tenir compte des accents ; saut par lettre ; validation ; annulation), volume, veille |
| `test_vu_ballistics` | Réponse à un échelon : 99 % en 300 ms ± 10 %, dépassement entre 1 % et 1,5 %, indépendance de la fréquence d'affichage |
| `test_knob` | Trajectoires de doigt simulées : cercle horaire → rotation horaire, cercle antihoraire → rotation antihoraire, pour un point de départ quelconque ; passage de ±180° sans saut ; plusieurs tours cumulés ; changement de sens en cours de geste ; doigt qui sort du bouton (capture) ; zone morte centrale ; seuil de 4° ; 15° = un cran de STATION ; butées du volume ; même résultat avec la caméra inclinée par le parallaxe ; molette |
| `test_radio_layout` | Pour chaque façade : éléments dans la scène, aucun chevauchement des zones de contact, configuration bornée |
| `test_radio_render` | Images de référence : **3 façades × 3 finitions** en lecture, plus la popup PAYS, le mode « mémoires pleines » et la veille, pour chaque façade |
| `test_source_switcher` | Bascule dans les deux sens avec deux appareils simulés : arrêt sans éjection, sortie audio libérée puis reprise par l'autre, un seul appareil actif, bascule refusée en veille, appui répété ignoré, appareil actif enregistré puis rétabli au lancement, option `--source` |
| `test_dependencies` | Graphe des cibles CMake (`--graphviz`) : aucune cible du tuner ne dépend d'une cible du lecteur de CD, ni l'inverse ; seules les bibliothèques communes et l'hôte les relient |
| Interface 2D du tuner | Page chargée par la WebView pour chaque façade et chaque finition, commandes transmises à `RadioUiController`, aiguilles conformes au modèle de vue |
| `test_stack_sequence` | Durées des phases dans les deux sens ; pose de départ égale à la pose de repos de l'appareil d'origine, pose d'arrivée égale à celle de l'appareil choisi ; cadrage des deux boîtiers à 10 % de marge, tiroir sorti compris ; tuner posé directement sur le lecteur de CD, sans interpénétration ni jour entre les boîtiers ; avec un seul boîtier, résultats identiques à `player_sequence` |
| Rendu de la mini-chaîne | Images de référence de chaque phase, dans les deux sens. **Première image** comparée à l'image de repos de l'appareil d'origine (écart moyen sous le seuil habituel). Façade inactive éteinte |
| Lecteur de CD | **Tous les tests existants** inchangés, images de référence comprises, sauf ceux du bouton `tuner` et les images régénérées (§8.5). Lecture d'un CD vérifiée après un aller-retour vers le tuner |
| Installeur | Installations silencieuses du setup unique : valeurs par défaut, chaque option (`/FINITION`, `/PAYS`, `/LANGUE`), valeur invalide, réinstallation qui conserve les choix ; scripts debconf avec un faux `debconf` |

Aucun test automatique ne dépend d'Internet. Les réponses de l'annuaire et les flux sont servis localement.

### 9.2 Recette manuelle

- Sur Windows et chaque cible matérielle : écoute d'au moins une station par codec (MP3, AAC+, Opus, FLAC, HLS) ; coupure du réseau puis rétablissement ; changement de pays ; mémorisation par appui long, écrasement d'une mémoire occupée ; bascule CD ⇄ tuner en 3D et en 2D ; fluidité des aiguilles et des boutons rotatifs.
- Décodeurs AAC : station AAC+ écoutée avec chaque décodeur disponible (Media Foundation ; FFmpeg de l'utilisateur ; `libavcodec` du système sur Raspberry Pi OS) ; sur une machine sans décodeur AAC (Windows N sans Media Feature Pack, ou machine virtuelle), popup et état `DÉCODEUR AAC ABSENT`, puis lecture après installation de la bibliothèque indiquée.
- Les VU-mètres réagissent au son réel ; l'aiguille de la façade 3 suit le bouton STATION sans saccade.

### 9.3 Critères d'acceptation

- Les trois façades sont fidèles aux images, à la recomposition en 1024 × 600 près, dans les trois finitions.
- Le premier son arrive en moins de 4 s après ▶ sur une connexion de 10 Mbit/s.
- Raspberry Pi 3 : au moins 30 images/s en qualité basse, et moins de 35 % d'un cœur pour décoder un flux MP3 à 128 kbit/s.
- Aucune requête externe ne contient de donnée personnelle.

---

## 10. Risques

| Risque | Mesure |
|---|---|
| Indisponibilité de Radio Browser | Miroirs multiples ; cache local ; les mémoires conservent les adresses des flux |
| Adresses de flux périmées | `lastcheckok`, rafraîchissement par `byuuid`, état ERREUR explicite |
| Taille et compilation de FFmpeg (vcpkg sous Windows, armhf) | Port vcpkg limité aux composants utiles ; paquets Debian sur Linux ; mesure dès la phase P1 |
| Brevets AAC / HE-AAC | Réglé par la règle 8 : aucun décodeur AAC fourni ; décodage par Media Foundation ou par une bibliothèque installée par l'utilisateur (§3.14) ; contrôle `test_codecs_fournis` avant chaque publication |
| Windows « N » ou distribution sans décodeur AAC | Les stations AAC ne jouent pas tant que l'utilisateur n'a rien installé ; popup explicite, état `DÉCODEUR AAC ABSENT`, les autres formats restent lisibles |
| Media Foundation : décodeur limité ou trames mal acceptées (ADTS ou LATM, configuration HE-AAC implicite) | Trames transmises au format ADTS (`MF_MT_AAC_PAYLOAD_TYPE = 1`) ; flux LATM convertis en ADTS ; essais réels dès la phase P1 |
| Remplissage du GPU du Raspberry Pi 3 (verres, halos, VU-mètres) | Niveau de qualité bas sans reflets animés ; mesure sur cible |
| Régression du lecteur de CD pendant l'extraction du socle | Phase P0 dédiée ; images de référence identiques exigées |
| Deux façades à dessiner pendant l'animation de mini-chaîne (Raspberry Pi 3, Orange Pi PC) | La façade inactive est éteinte : pas d'afficheur animé, de halo ni de reflet animé. En qualité basse, moletages et graduations simplifiés. Mesure sur cible en phase P7 |

---

## 11. Découpage en phases

| Phase | Branche | Contenu | Fin de phase |
|---|---|---|---|
| P0 | `feature/webradio-p0-socle` | Extraction de `cdp_gles_core` (§8.2) | Lecteur de CD identique, tous ses tests au vert |
| P1 | `feature/webradio-p1-moteur` | `StationDirectory`, `StreamPlayer`, chaîne de décodeurs AAC (§3.14), FFmpeg sans AAC (port de surcharge), `PresetStore`, `NetworkStatus` ; outil en ligne de commande `webradio_probe` (liste, lecture, métadonnées, `--decodeurs`) | Écoute réelle sous Windows et Linux, mesures de CPU sur Pi 3 |
| P2 | `feature/webradio-p2-logique` | `RadioUiController`, modèle de vue, clavier | Tests de logique au vert |
| P3 | `feature/webradio-p3-facade1` | Rendu de la façade 1, logo, analyseur, bouton VOLUME, popup PAYS | Images de référence de la façade 1 |
| P4 | `feature/webradio-p4-facade2` | Boutons rotatifs, VU-mètres, voyants | Images de référence de la façade 2, balistique VU |
| P5 | `feature/webradio-p5-facade3` | Cadran, aiguille, bouton SECTEUR, barre SIGNAL | Images de référence de la façade 3 |
| P6 | `feature/webradio-p6-hote` | Contrat `IAppliance`, `SourceSwitcher`, hôtes 3D et 2D, programme unique ; touche CD du tuner, bouton `tuner` du lecteur de CD (§8.4, §8.5) | Bascule dans les deux sens en 3D et en 2D ; `test_dependencies` au vert |
| P7 | `feature/webradio-p7-mini-chaine` | `StackSequence`, animation de mini-chaîne (§3.13) | Images de référence dans les deux sens ; 30 images/s sur Pi 3 en qualité basse pendant l'animation |
| P8 | `feature/webradio-p8-2d` | Interface 2D du tuner (§4.10) | Les trois façades en 2D, dans les trois finitions |
| P9 | `feature/webradio-p9-installation` | Setup unique et paquet Debian : pages et questions du tuner, FFmpeg | Cas silencieux et debconf vérifiés |
| P10 | — | Recette sur les cibles (§9.2), documentation `docs/REALISATION_WEBRADIO.md` | Critères du §9.3 |

---

## 12. Glossaire

| Terme | Sens |
|---|---|
| Bande | Liste ordonnée des stations parcourue par ⏮/⏭ et le bouton STATION (§3.2) |
| Mémoire | L'une des 8 touches numérotées, qui contient une station |
| Pays de prédilection | Pays choisi à l'installation, pays actif par défaut |
| Pays actif | Pays dont les stations forment la bande |
| ICY | Protocole de métadonnées des flux SHOUTcast/Icecast (titre en cours) |
| Tampon | Réserve de son décodé qui absorbe les irrégularités du réseau |
| VU | Unité de volume ; échelle normalisée des VU-mètres à aiguille |
