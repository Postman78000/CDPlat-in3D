# Lecteur USB : scénarios manuels

Les 17 scénarios du §12 du cahier des charges, plus ceux de l'installation et des pochettes en
ligne. À jouer sur Windows et sur Debian 13 (et en interface 2D pour le scénario 16) avant de
déclarer la version acceptée. Colonnes **Résultat** et **Remarques** : à remplir pendant la recette.
Les exigences couvertes sont dans la [matrice de traçabilité](traceability.md).

Préparation commune :

- Un programme construit comme pour la livraison (`publish_windows.ps1`, `build_deb.sh`), installé
  sur une machine propre ou avec `CDPLAT_IN3D_STATE_DIR` pointant un dossier vide.
- Une clé FAT32 de 500 pistes MP3 (scénario 1), un album FLAC « live » (7), un album sans étiquettes
  rangé en `Artiste/Album (Année)/NN - Titre.mp3` (8), un album connu de MusicBrainz sans image
  locale (9), un partage réseau (5, 6).
- **Aucune requête vers MusicBrainz ou Cover Art Archive sans l'accord de l'auteur** (scénarios 9 et
  22) : ces deux scénarios se jouent avec son autorisation et une adresse de contact réelle.

| # | Scénario | Résultat attendu | Exigences | Résultat | Remarques |
| --- | --- | --- | --- | --- | --- |
| 1 | Brancher une clé FAT32 de 500 pistes MP3 | Animation d'insertion, musique jouable en moins de 1 s après la phase 5 | EF-SRC-01/02, EF-ANI-03, ENF-02 | à faire | |
| 2 | Arracher la clé pendant la lecture | Arrêt en moins de 200 ms, animation de retrait, aucun plantage | EF-SRC-04, EF-ANI-04 | à faire | |
| 3 | Rebrancher la même clé | Proposition « REPRENDRE », reprise 2 s avant la position, fondu d'entrée de 300 ms | EF-PLY-12/13 | à faire | |
| 4 | Bouton Source → + AJOUTER UN DOSSIER → dossier local | Sélecteur natif, clé virtuelle créée, animation d'insertion | EF-SRC-05, EF-UI-05 | à faire | |
| 5 | Ajouter `\\nas\musique` (Windows) ou `/mnt/nas` (Linux) | Clé réseau créée, scan progressif | EF-SRC-06/09 | à faire | |
| 6 | Couper le Wi-Fi 5 s puis 20 s pendant la lecture réseau, tampon plein | Aucune coupure audible à 5 s ; pause et message à 20 s | EF-SRC-08 | à faire | |
| 7 | Album live FLAC lu en entier | Aucun blanc entre les pistes | EF-PLY-05/06 | à faire | |
| 8 | Album sans tags rangé en `Artiste/Album (Année)/NN - Titre.mp3` | Artiste, album, année et titres corrects | EF-ID-02/04 | à faire | |
| 9 | Album sans image locale, connu de MusicBrainz *(avec l'accord de l'auteur)* | Pochette affichée en moins de 3 s avec un réseau normal, puis instantanée au second affichage | EF-COV-02 à 08 | à faire | |
| 10 | Navigation Artistes → Albums → Pistes au clavier et à la souris | Déplacement, entrée, retour et sortie automatique après 8 s | EF-PLY-01 à 03 | à faire | |
| 11 | Aléatoire Albums + Répétition Portée sur un artiste | Albums mélangés, pistes dans l'ordre, reprise du cycle | EF-PLY-14, §8.2 | à faire | |
| 12 | Clic pendant l'animation d'insertion | Saut immédiat à l'état final, rendu stable | EF-ANI-06 | à faire | |
| 13 | Depuis chaque appareil, aller vers chacun des deux autres, puis lire sur chacun, avec un vrai CD | Animation correcte, le son fonctionne sur les trois après chaque bascule | EF-NAV-01 à 05, EF-FMT-10 | à faire | |
| 14 | Éjecter la clé par le système (retrait en toute sécurité) pendant la lecture | Le système accepte l'éjection ; animation de retrait | EF-SRC-12 | à faire | |
| 15 | Piste AAC sur une machine sans décodeur AAC, puis après installation | Popup et pistes sautées ; lecture après installation | EF-FMT-12 | à faire | |
| 16 | Scénarios 1, 3 et 4 en interface 2D | Mêmes résultats, sans animation | EF-UI-07 | à faire | |
| 17 | Sur le lecteur de CD avec un vrai disque, puis sur le lecteur USB : glisser le curseur à la souris et au doigt, couper et rétablir le son, utiliser les flèches ; sur le lecteur de CD, la télécommande | Volume continu, sans clic ni craquement, effet immédiat, curseur et afficheur à jour ; à 100, son identique à celui d'avant | EF-VOL-01 à 09 | à faire | |

## Installation et pochettes en ligne (J6)

| # | Scénario | Résultat attendu | Exigences | Résultat | Remarques |
| --- | --- | --- | --- | --- | --- |
| 18 | Installeur Windows, mode interactif : à la page de la finition, saisir une adresse valide, puis réinstaller sans rien changer | Le champ « adresse e-mail » est sous les trois finitions ; `usb.conf` contient `contact=…` ; la réinstallation reprend la valeur | EF-INST-01, EF-COV-10 | à faire | La compilation du script et l'installation silencieuse sont vérifiées (voir `docs/REALISATION_USB.md`) |
| 19 | Installeur Windows : saisir `pas valide` | Message d'erreur, la page reste affichée ; un champ vide est accepté | EF-COV-10 | à faire | |
| 20 | `setup.exe /S /USB_CONTACT=nom@domaine.fr`, puis désinstaller | `usb.conf` créé, puis supprimé à la désinstallation | EF-INST-01 | essayé (silencieux) | Joué par l'IA le 2 décembre 2026 |
| 21 | Paquet Debian : `sudo dpkg-reconfigure cdplat-in3d`, adresse valide puis invalide ; `apt purge` | `/etc/cdplat-in3d/usb.conf` écrit (adresse invalide : vide), supprimé à la purge | EF-INST-01 | à faire | Scripts essayés avec un faux debconf (`test_debconf.sh`) |
| 22 | Premier lancement sans adresse de contact et sans `usb.conf` *(avec l'accord de l'auteur pour le réseau)* | Popup « POCHETTES EN LIGNE » une seule fois ; Lecture le ferme ; avec adresse, les pochettes arrivent ; sans, l'afficheur indique une fois « ADRESSE REQUISE » | EF-COV-10 | à faire | |
| 23 | Réseau coupé pendant l'affichage d'un album sans pochette, puis rétabli, puis album revu | Aucun message d'erreur ; la pochette arrive au second affichage | EF-COV-07 | à faire | |
| 24 | Lire un album du lecteur de CD identifié (pochette en cache), puis le même album sur la clé USB | Aucun téléchargement (cache commun) | EF-COV-06 | à faire | Nécessite un vrai disque et l'accord de l'auteur pour le réseau |
| 25 | Choisir un dossier de plusieurs centaines d'albums sans image locale, jouer pendant l'enrichissement, puis basculer sur le tuner *(avec l'accord de l'auteur pour le réseau)* | Lecture et tuner fluides, sans coupure ; les pochettes arrivent peu à peu | EF-COV-11, 12, 15 | à faire | |
| 26 | Fermer le programme au milieu de l'enrichissement, le relancer | L'enrichissement reprend sans refaire les albums traités | EF-COV-13 | à faire | |
| 27 | Pendant l'enrichissement d'un dossier, en ajouter un autre et y choisir un album | La pochette et les titres de cet album arrivent tout de suite ; l'enrichissement du premier dossier continue | EF-COV-12 | à faire | |

## Carrousel des pochettes (issue #25)

| # | Scénario | Résultat attendu | Exigences | Résultat | Remarques |
| --- | --- | --- | --- | --- | --- |
| 28 | Choisir un dossier d'albums, en 3D puis dans la page 2D | Le carrousel s'ouvre par-dessus la façade ; pochette centrale de face, voisines pivotées avec reflet ; « artiste - album » et « n / total » dessous | EF-CAR-01, 02 | à faire | |
| 29 | Même dossier, premier passage, pochettes pas encore trouvées *(avec l'accord de l'auteur pour le réseau)* | Les albums inconnus montrent tous le même CD vierge sur fond de boîtier noir, artiste au-dessus du trou, album en dessous ; les pochettes trouvées remplacent le CD en fondu | EF-CAR-03, 04 | à faire | |
| 30 | Parcourir : flèches du clavier, molette, glissé du doigt ou de la souris, appui sur une voisine, boutons « ‹ » « › », saisie de lettres | La sélection glisse d'une position à l'autre ; la saisie saute au premier album de l'artiste | EF-CAR-05 | à faire | Écran tactile si possible |
| 31 | Lancer un album par appui sur la pochette centrale, puis NAVIG. trois fois | L'album joue ; le carrousel revient centré sur lui après Artistes et Dossiers ; Échap le ferme | EF-CAR-01, 05 | à faire | |
| 32 | Sur Android, ouvrir le carrousel puis appuyer sur Retour | Le carrousel se ferme, le lecteur reste affiché | EF-CAR-05 | à faire | |

## Base de données unique (issue #26)

| # | Scénario | Résultat attendu | Exigences | Résultat | Remarques |
| --- | --- | --- | --- | --- | --- |
| 33 | Premier lancement sur une machine neuve | `cdplat.db` apparaît dans le dossier des données, à côté de `covers` ; le journal indique son emplacement | EF-DB-01 | à faire | |
| 34 | Désinstaller le programme puis le réinstaller | La bibliothèque, les reprises, les pochettes, les stations et mémoires sont retrouvées | EF-DB-01 | à faire | |
| 35 | Mettre à jour depuis la 3.5.x avec un cache existant | Tout est repris (bibliothèque, reprises, infos CD, pochettes, stations) ; les anciens fichiers restent en place | EF-DB-02, 03 | à faire | |
| 36 | Fermer le programme pendant la première importation, relancer | L'importation reprend, sans doublon | EF-DB-02 | à faire | |
| 37 | Remplacer `cdplat.db` par un fichier quelconque, lancer | L'ancien fichier devient `.corrompue`, une base neuve est créée, le programme démarre | EF-DB-05 | à faire | |
| 38 | Lire la base d'une version plus récente avec ce programme | Le journal avertit ; la base n'est pas modifiée | EF-DB-04 | à faire | |

## Boutons DOSS., STOP et LECTURE (issue #27)

| # | Scénario | Résultat attendu | Exigences | Résultat | Remarques |
| --- | --- | --- | --- | --- | --- |
| 27 | DOSS. : appui court source choisie, source débranchée, puis appui long | Carrousel ; choix de la source ; choix de la source sans action au relâchement | #27 | à faire | |
| 28 | Stop pendant la lecture, Stop encore, Stop jusqu'à la racine ; Lecture sur un dossier, sur une piste ; appui long sur Lecture sur un dossier d'artiste ; clic sur un album du carrousel | Arrêt ; répertoire de l'album ; remontée ; entrée ; lecture ; carrousel sur son premier album ; album affiché et lu ; titre en cours noir, gras, halo bleu | #27 | à faire | |

## Carrousel plein fenêtre (issue #28)

| # | Scénario | Résultat attendu | Exigences | Résultat | Remarques |
| --- | --- | --- | --- | --- | --- |
| 39 | Ouvrir le carrousel en 3D, fenêtre paysage puis redimensionnée en portrait | Il occupe toute la fenêtre, façade recouverte ; pochette centrale très grande ; voisines, légende « artiste - album », « n / total » et flèches visibles | EF-CAR-07 | à faire | |
| 40 | Mode pile (trois appareils), ouvrir le carrousel du lecteur USB | Il recouvre toute la fenêtre, pas seulement la bande du lecteur ; fermé, la pile réapparaît telle quelle | EF-CAR-07 | à faire | |
| 41 | Dans la page 2D, ouvrir le carrousel, redimensionner la fenêtre (large, haute) | Il suit la fenêtre sans déformation ; le toucher de la pochette centrale, d'une latérale et des flèches agit à l'endroit dessiné, y compris hors de la zone de la façade | EF-CAR-07 | à faire | |
| 42 | Sur téléphone et tablette Android, en portrait puis en paysage | Carrousel plein écran ; glisser, toucher une latérale (elle se centre), toucher la centrale (l'album est lu) ; Retour ferme | EF-CAR-05, 07 | à faire | |
| 43 | Carrousel ouvert : Échap, toucher du fond, molette, flèches, saisie d'une lettre, volume au clavier | Fermeture par Échap et par le fond ; les autres gestes comme avant ; le volume reste réglable | EF-CAR-05, 07 | à faire | |
