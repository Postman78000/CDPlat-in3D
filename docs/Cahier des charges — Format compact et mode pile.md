# Cahier des charges — Format compact, main gauche/droite et mode pile

3 décembre 2026 · version 1.1 (largeur limitée à 1920 px, hauteur de pile limitée à 1080 px, pieds entre les appareils), établie à partir du code de CDPlat-in3D 3.2.2 (branche `main`)

## Comment lire ce document

Chaque exigence porte un identifiant (EF = fonctionnelle, ENF = non fonctionnelle) à citer dans le code, les commits et les tests, comme dans les cahiers du lecteur USB et du tuner.

Trois repères :

- **[Constat]** : fait relevé dans le code actuel, avec le fichier ;
- **[H1…]** : hypothèse prise en lisant la demande, **à confirmer** (§15.1) ;
- **[À ajuster sur image]** : valeur de départ, à régler par rendu comme le cahier USB l'a fait à J4 ; le rendu est soumis à l'auteur.

En cas de contradiction entre ce document et le code existant, poser la question avant d'avancer.

## 1. Contexte et objectifs

Aujourd'hui, chaque appareil (lecteur de CD, tuner, lecteur USB) est une façade de **1024 × 600 unités** vue de face. Un seul est affiché à la fois ; la bascule joue la séquence « recul, rotation, retour » de la mini-chaîne.

Le but est d'ajouter, **sans modifier ni casser l'existant** :

1. un **format compact** : chaque appareil est **2 fois moins haut et presque 2 fois plus large**, soit 1920 × 300 unités (la largeur est plafonnée à 1920 px, soit 1,875 fois l'existant au lieu de 2), avec les boutons et le tiroir d'un côté et les afficheurs de l'autre ;
2. le **choix de la main** : par défaut les commandes (boutons, tiroir) sont à gauche et les afficheurs à droite ; pour un gaucher, l'inverse ; la question est posée à l'installation ;
3. un **mode pile** : les trois appareils compacts sont affichés ensemble, superposés et posés sur des **pieds**, dans une scène de **1920 × 1080 unités** au plus (Full HD, une unité = un pixel à l'échelle 1), **réservé aux écrans 16/9 et 16/10** ;
4. un **mode simple** : le fonctionnement actuel (un appareil à la fois), **réservé aux écrans 4/3** ;
5. le **type d'écran** (16/9, 16/10 ou 4/3) est choisi par l'utilisateur à l'installation.

Objectifs mesurables :

1. Avec une installation sans les nouveaux réglages, ou avec « écran 4/3 », le programme se comporte **exactement** comme la version 3.2.2 (rendu identique au pixel, mêmes tests verts).
2. En mode pile, les trois appareils sont lisibles et utilisables simultanément à l'écran, sans bascule préalable pour les voir.
3. Passer de droitier à gaucher ne change que la position des deux blocs, jamais le contenu ni le sens de lecture des textes.

## 2. État actuel du code

| Sujet | Constat | Fichier |
|---|---|---|
| Taille de scène | Constantes globales `kSceneWidth = 1024`, `kSceneHeight = 600` | `plugins/common/gles_core/types.h:31` |
| Usage des constantes | 97 occurrences dans 22 fichiers : 78 dans le code (caméra 14, usb_scene 12, scene 9, geometry 7…) et 19 dans les tests | voir §12 |
| Pile | `kStackStep = kSceneHeight` ; un seul boîtier cadré au repos, la façade « occupe exactement l'écran » | `gles_core/stack.h`, `stack.cpp` |
| Ordre de la pile | CD (0), tuner (1 pas), USB (2 pas) | `host_gles/gles_host.cpp` (`stackOffset`) |
| Cadrage | `StackBox::framed` : un boîtier peut ne pas compter dans le cadrage | `gles_core/stack.h` |
| Appareil 3D | Interface `IAppliance3d` : contacts en coordonnées de scène, `render`, `drawInScene`, `boundingPoints` | `plugins/common/host/appliance3d.h` |
| Une seule source active | `SourceSwitcher` : un appareil actif, bascule refusée si l'actif est en veille | `plugins/common/host/source_switcher.*` |
| Géométrie | `piercedPlate` « plaque de façade 1024x600 », `buildPlayerBody`, `extrudedPlate`, `knobMeshes`, `screwHead` | `gles_core/geometry.h` |
| Mise en page CD | `SceneLayout` : `lcdFrame {324,175,677,284}`, `coverFrame {26,175,283,283}`, `drawer {142,49,758,104}`, curseur `{926,48,56,96}` | `player_champagne_gles/core/scene_config.h` |
| Mise en page USB | `usb.json` embarqué : section `scene` 1024 × 600, `afficheur`, `curseur_volume`, `elements` | `usb/ressources/usb.json` |
| Mise en page tuner | `webradio.json`, trois façades `"1"`, `"2"`, `"3"` en coordonnées 1024 × 600 | `radio/ressources/webradio.json` |
| Réglages d'installation | `finition` (`finition.nsh`), `usb.conf` (clé `contact=`), `webradio.conf` (façade, finition, pays) écrits dans `$INSTDIR` ; Linux : debconf | `installer/*.nsh`, `installer/debian/` |
| Réglages utilisateur | `%APPDATA%\CDPlat-in3D\usb.json` prioritaire sur `usb.conf` | `usb/settings/usb_settings.cpp` |
| Options de lancement | `--ui`, `--finish`, `--source`, `CDPLAT_IN3D_UI`, `_FINISH`, `_SOURCE`… | `main.cpp` |
| Références de rendu | Dossiers `3d`, `chaine`, `chaine3`, `radio`, `usb` | `tests/references/` |
| Interface 2D | Plugin web distinct, repli quand la 3D est absente | `plugins/player_champagne_web/` |

## 3. Vocabulaire

- **Format standard** : 1024 × 600, l'existant.
- **Format compact** : 1920 × 300, nouveau. Largeur maximale : 1920 unités.
- **Pied** : support de 40 unités de haut sous chaque appareil en mode pile ; il fait partie de la pile, pas du format de l'appareil.
- **Pile** : scène de 1920 × 1080 unités, hauteur maximale 1080.
- **Bloc commandes** : boutons, touches de bascule, tiroir du CD, curseur de volume non compris (voir §7.2).
- **Bloc afficheurs** : pochette, afficheur LCD et ses fenêtres surgissantes (Bluetooth, infrarouge, messages), curseur de volume.
- **Mode simple** : un appareil visible à la fois, format standard (l'existant).
- **Mode pile** : trois appareils compacts visibles ensemble.
- **Main droite / main gauche** : réglage `main`. Par défaut (dit « droitier » à l'installation), commandes à gauche et afficheurs à droite ; « gaucher » : commandes à droite et afficheurs à gauche.

**[H1]** Le mode simple (4/3) garde le **format standard**, pas le format compact : un appareil de 1920 × 300 occuperait un cinquième de la hauteur d'un écran 4/3. La question de la main ne concerne que le format compact (§10, EF-SIM-03).

## 4. Principe de non-régression

- **ENF-01.** Aucun fichier de ressources existant n'est modifié pour porter une donnée du format compact : `ressources.json`, `usb.json`, `webradio.json` restent identiques. Le format compact vit dans de **nouveaux fichiers** (§7.1).
- **ENF-02.** Aucune signature publique existante n'est supprimée ni changée. Les nouveautés sont des surcharges ou des paramètres avec valeur par défaut égale à l'existant (format standard).
- **ENF-03.** Les constantes `kSceneWidth` et `kSceneHeight` restent définies, avec la même valeur, comme alias du format standard. Le code qui les utilise reste valide tant qu'il n'est pas migré.
- **ENF-04.** Tous les tests existants passent sans modification de leurs attentes, et les images de référence de `tests/references/{3d,chaine,chaine3,radio,usb}` restent identiques au pixel dans le format standard.
- **ENF-05.** Une installation existante qui met à jour le programme sans passer par les nouvelles pages garde le comportement 3.2.2 (valeur par défaut : mode simple, format standard).
- **ENF-06.** L'interface 2D (`--ui 2d` ou repli) n'est pas modifiée et ignore les nouveaux réglages.
- **ENF-07.** Le travail se fait sur une branche dédiée ; chaque jalon (§14) laisse le dépôt compilable, tests verts.

## 5. Réglages d'affichage

### 5.1 Valeurs

| Réglage | Clé | Valeurs | Défaut |
|---|---|---|---|
| Type d'écran | `ecran` | `4-3`, `16-9`, `16-10` | `4-3` |
| Main | `main` | `droite`, `gauche` | `droite` |

« `droite` » est la valeur par défaut, c'est-à-dire commandes à gauche et afficheurs à droite (§3). **[H2]** Le mot de l'installeur est « Je suis droitier / gaucher » ; la correspondance exacte avec la position des blocs est celle de la demande et n'est pas inversée.

### 5.2 Déduction et priorité

- **EF-CFG-01.** Le mode se déduit de `ecran` : `16-9` et `16-10` donnent le **mode pile**, `4-3` donne le **mode simple**.
- **EF-CFG-02.** Ordre de priorité, du plus fort au plus faible : option de lancement (`--ecran`, `--main`), variable d'environnement (`CDPLAT_IN3D_ECRAN`, `CDPLAT_IN3D_MAIN`), `affichage.json` de l'utilisateur, `affichage.conf` de l'installeur, valeurs par défaut.
- **EF-CFG-03.** `affichage.conf` est écrit par l'installeur dans `$INSTDIR` (Windows) ou `/etc/cdplat-in3d/` (Linux), lignes `clé=valeur`, `#` pour un commentaire, comme `usb.conf`. `affichage.json` est dans le dossier des réglages (`%APPDATA%\CDPlat-in3D\`, `$XDG_CONFIG_HOME/cdplat-in3d/`), écriture atomique (fichier temporaire puis renommage).
- **EF-CFG-04.** Une valeur invalide est ignorée (on passe au niveau suivant) et signalée dans le journal (`runtime_log`), sans empêcher le démarrage.
- **EF-CFG-05.** Une nouvelle unité `core/display_settings.{h,cpp}` porte la lecture, la priorité et l'écriture ; elle ne dépend pas d'OpenGL, pour être testée seule.
- **EF-CFG-06.** Le choix est relu à chaque lancement. Il n'y a pas de changement à chaud ; un changement demande de relancer le programme.

## 6. Format compact : les objets 3D

### 6.1 Dimensions

- **EF-GEO-01.** Un format de scène est un couple `SceneFormat { largeur, hauteur }`. Deux valeurs nommées : `kStandardFormat {1024, 600}` et `kCompactFormat {1920, 300}`.
- **EF-GEO-02.** Le plan de la façade reste z = 0, la caméra à axe décalé est conservée : le plan z = 0 coïncide au pixel près avec la mise en page, quel que soit le parallaxe (propriété du §3.3 du cahier 3D, à préserver).
- **EF-GEO-03.** Seules les dimensions **dans le plan** changent. Restent identiques, en unités absolues : épaisseur de façade (18), rayon de coin (14), chanfrein (3), rayon de vis (11), profondeur de boîtier, course et profondeur des boutons. Un appareil compact est donc plus plat dans le plan, pas plus mince en relief.
- **EF-GEO-11.** Plafonds : largeur de tout format de scène ≤ 1920 unités ; hauteur cumulée de la pile (appareils, pieds, marges) ≤ 1080 unités. Ces deux plafonds sont des constantes nommées (`kMaxSceneWidth`, `kMaxStackHeight`) vérifiées à la compilation (`static_assert`) et par test.
- **EF-GEO-04.** Les boutons gardent leur hauteur de relief et leur apparence ; seule leur zone dans la mise en page change.

### 6.2 Copie des constructeurs de maillage

Les constructeurs de `gles_core/geometry.cpp` supposent 1024 × 600 (7 occurrences des constantes, plus `piercedPlate` documenté pour 1024 × 600).

- **EF-GEO-05.** Pour chaque constructeur qui lit `kSceneWidth` ou `kSceneHeight`, ajouter une **surcharge** qui reçoit un `SceneFormat`. La version actuelle appelle la nouvelle avec `kStandardFormat` ; elle ne contient plus de logique propre. Un test vérifie que les maillages standard produits avant et après sont identiques (sommets, indices).
- **EF-GEO-06.** Concerné : `piercedPlate`, `buildPlayerBody` (même contour que la façade), les fonctions de `painter.cpp` (3 occurrences) et `texgen.cpp` (3).
- **EF-GEO-07.** Les textures de finition (métal brossé 2048, `finishTile` 1024 unités par répétition) se répètent près de deux fois sur 1920 unités (1,875). Vérifier sur image l'absence de raccord visible à x = 1024 ; sinon, un `finishTile` propre au format compact, dans la configuration compacte seulement.
- **EF-GEO-08.** Les trois finitions (champagne, argent, noir) sont disponibles dans le format compact, comme aujourd'hui.

### 6.3 Caméra et viewport

- **EF-GEO-09.** `Camera` reçoit un `SceneFormat` (défaut : standard). Sa distance (`(hauteur/2)/tan(fov/2)`) et son œil (14 occurrences) en dépendent. En mode pile, la caméra est construite sur la **hauteur de la pile** (voir §9.1), pas sur celle d'un appareil.
- **EF-GEO-10.** `Viewport::fit(largeurFenêtre, hauteurFenêtre)` reçoit le format cadré (standard, ou pile : 1920 × 1080) ; sans argument, comportement actuel.

## 7. Mise en page du format compact

### 7.1 Nouveaux fichiers

- **EF-LAY-01.** Trois fichiers neufs, embarqués par le même mécanisme que les mises en page actuelles (`embed_layout.cmake`) :
  - `plugins/player_champagne/ressources/ressources_compact.json` (lecteur de CD) ;
  - `usb/ressources/usb_compact.json` ;
  - `radio/ressources/webradio_compact.json` (trois façades compactes `"1"`, `"2"`, `"3"`, pour garder le choix fait à l'installation).
- **EF-LAY-02.** Ils reprennent la structure des fichiers actuels (mêmes sections, mêmes types d'éléments), avec `scene` = 1920 × 300. Les chargeurs existants (`parseSceneResources`, `usb_layout`, `radio_layout`) les lisent sans nouveau code de format ; seul le choix du fichier est nouveau.
- **EF-LAY-03.** Chaque élément appartient à un **bloc** : champ `bloc` valant `commandes` ou `afficheurs` (les vis et le cadre de la plaque n'ont pas de bloc : ils restent aux coins).
- **EF-LAY-04.** Le fichier est écrit une seule fois, pour **commandes à gauche**. Le cas inverse est calculé (§8), jamais dupliqué.

### 7.2 Découpage horizontal (valeurs retenues à J3, 1920 × 300)

| Zone | x | largeur | Contenu |
|---|---|---|---|
| Vis | 30 et 1890 | | quatre vis, à 30 des bords latéraux, 26 du haut et 35 du bas (mêmes cotes qu'en 1024 × 600) |
| Bloc commandes | 50 | 740 | tiroir du CD (haut), touches USB et TUNER (milieu), rangée de sept boutons (bas) |
| Gouttière | 790 | 52 | écart entre les deux blocs |
| Bloc afficheurs | 842 | 1026 | pochette, LCD, curseur de volume et touche muet |
| Marge | 1868 | 52 | |

Les éléments restent à 50 des bords latéraux, car les vis occupent les coins jusqu'à x = 41. Valeurs du lecteur de CD, relevées dans `ressources_compact.json` (rendu validé sur image à J3) :

| Élément | Rectangle `[x, y, l, h]` |
|---|---|
| Tiroir | `[50, 24, 740, 70]` |
| Touches USB, TUNER | `[50, 104, 106, 32]`, `[166, 104, 106, 32]` |
| Sept boutons (Bluetooth, précédent, lecture, suivant, arrêt, éjection, marche) | `[50 + 106·i, 148, 100, 128]` |
| Pochette (carrée) | `[842, 24, 252, 252]` |
| Afficheur LCD | `[1114, 24, 690, 252]`, haut `[1114, 24, 690, 124]`, bas `[1114, 148, 690, 128]` |
| Égaliseur | `[1146, 150, 626, 124]`, 16 colonnes, 12 rangées |
| Curseur de volume, zone / rainure / muet | `[1812, 60, 56, 96]` / `[1837, 70, 6, 76]` / `[1812, 156, 56, 18]` |
| Fenêtres Bluetooth et infrarouge | `[842, 24, 962, 252]` |

Les rectangles des boutons du tuner et du lecteur USB sont déduits de leurs listes actuelles, en conservant leur ordre ; ils restent à régler sur image aux jalons J4 et J5.

- **EF-LAY-05.** Les contraintes vérifiées par un test (§13) : tout rectangle est dans `[0, 1920] × [0, 300]` ; les rectangles d'un même appareil ne se recouvrent pas, sauf les paires déclarées (fenêtre surgissante sur afficheur) ; aucun élément du bloc commandes ne dépasse la largeur du bloc, aucun élément du bloc afficheurs ne sort du sien.
- **EF-LAY-06.** Zone tactile minimale : 96 × 96 unités pour un bouton, 44 unités dans la plus petite dimension pour le curseur. À 1280 × 720 en mode pile, l'échelle est de 0,625 pixel par unité ; la plus petite zone tactile reste alors au-dessus de 27 pixels. **[À ajuster sur image]**
- **EF-LAY-07.** Contenu de l'afficheur : l'afficheur compact (730 × 252) est plus bas que l'actuel (677 × 284). Les sections `afficheur` (lignes, colonnes, rangées, tailles de police) et `equalizer` des fichiers compacts sont recalculées : l'égaliseur garde 14 colonnes et passe de 12 à 9 rangées, le texte garde sa taille et gagne en largeur. Le contenu textuel (`lcd_content`, `usb_lcd`, `radio_view`) lit ces sections et n'a pas de coordonnée en dur ; toute coordonnée en dur trouvée est un défaut à corriger dans la même tâche, au profit des deux formats.
- **EF-LAY-08.** Les fenêtres surgissantes (Bluetooth, infrarouge, messages USB, popups de l'installation) appartiennent au bloc afficheurs et sont centrées sur l'afficheur compact. Leur texte doit tenir : la contrainte « lignes en petits caractères, aucune ligne coupée » de la version 3.2.2 s'applique.

### 7.3 Les trois appareils

- **EF-LAY-09. Lecteur de CD.** Tiroir et boutons dans le bloc commandes ; pochette, LCD, curseur dans le bloc afficheurs. Le tiroir se déploie vers l'utilisateur (axe z) comme aujourd'hui ; sa largeur de 770 unités doit rester supérieure au disque dessiné (à vérifier sur `cd_tray`).
- **EF-LAY-10. Tuner.** Trois façades compactes. Les molettes et touches de présélection (selon la façade) sont dans le bloc commandes ; la bande de fréquences, le nom de station et le VU-mètre dans le bloc afficheurs.
- **EF-LAY-11. Lecteur USB.** Touches TUNER, CD, ALÉA, RÉPÉT., NAVIG. et rangée de sept boutons dans le bloc commandes ; l'emplacement de la clé et l'afficheur dans le bloc afficheurs. La séquence d'insertion de la clé reste (§9.5).

## 8. Main gauche : échange des blocs

- **EF-MAIN-01.** Pour `main = gauche`, on **échange les deux blocs**, on ne retourne pas l'image. Le bloc de gauche prend la place du bloc de droite, aligné sur son bord extérieur, et réciproquement ; avec `Lc` = 740 et `La` = 1026, le bloc afficheurs passe de x = 842 à x = 50 et le bloc commandes de x = 50 à x = 1128. La position d'un élément **à l'intérieur** de son bloc ne change pas, et l'écart entre les blocs (52) non plus.
- **EF-MAIN-02.** Conséquences voulues : les textes, icônes, gravures et pictogrammes ne sont jamais en miroir ; l'ordre des boutons (précédent, lecture, suivant…) est conservé ; la lumière et le brossage du métal sont inchangés.
- **EF-MAIN-03.** Les vis et le cadre de la plaque ne bougent pas.
- **EF-MAIN-04.** L'échange est la fonction pure `swapBlocks(layout, config)`, appliquée une fois au chargement sur la mise en page déjà lue. Chaque élément porte son bloc (`bloc` : `commandes` ou `afficheurs`) et la scène déclare les deux étendues (`scene3d.format.commandes` et `.afficheurs`, en `[x, largeur]`). Elle est symétrique : appliquée deux fois, elle redonne la mise en page d'origine, exactement (`test_compact_layout`).
- **EF-MAIN-05.** Les zones tactiles, la projection (`Camera::project`, `unproject`) et la sélection par pointage (`test_picking`) travaillent sur la mise en page **après échange** ; il n'y a pas de seconde table.
- **EF-MAIN-06.** Le curseur de volume et la touche muet suivent le bloc afficheurs et gardent leur place dans ce bloc : à main gauche, ils se trouvent donc du côté des commandes (bord intérieur du bloc afficheurs).

## 9. Mode pile

### 9.1 Cadrage

- **EF-PILE-01.** La pile est une scène de **1920 × 1080 unités**. De bas en haut : marge basse 30, puis trois fois « pied 40 + appareil 300 », puis marge haute 30. Total : 30 + 3 × (40 + 300) + 30 = 1080. Les appareils gardent l'ordre actuel de `stackOffset` (CD en bas, tuner, USB en haut) ; le pas entre appareils, `kStackStep`, vaut 340 (hauteur du format + pied) au lieu de la hauteur du format.
- **EF-PILE-02.** Au repos, les trois boîtiers sont **cadrés** (`StackBox::framed = true` pour tous) et la pile de 1920 × 1080 occupe la fenêtre en conservant ses proportions ; l'espace restant est rempli par le fond de la scène (§9.6).
- **EF-PILE-03.** **Limites imposées.** Largeur de la scène ≤ 1920 unités et hauteur cumulée ≤ 1080 unités, soit le Full HD à l'échelle 1 (une unité = un pixel). Un test (§13.2) lit les tailles compilées et échoue si l'une dépasse. Conséquence : la pile a le rapport exact 16/9 (1,78) ; elle remplit un écran 16/9 en entier et un écran 16/10 à 90 % en hauteur (bandes de 60 unités en haut et en bas sur 1920 × 1200). Sur un écran plus petit, tout est réduit proportionnellement.
- **EF-PILE-03b. Pieds.** Chaque appareil repose sur deux pieds visibles de face (deux autres, cachés, à l'arrière), de 100 unités de large et 40 de haut, placés à 80 unités de chaque bord, nouvelle fonction `applianceFeet(...)` dans `geometry`. Matière : noir mat (caoutchouc), indépendante de la finition choisie. **[À ajuster sur image]** Les pieds font partie de la pile : ils suivent leur appareil dans toutes les séquences, projettent une légère ombre de contact sur l'appareil ou la marge qu'ils touchent, et leurs points entrent dans `boundingPoints` pour le cadrage. Ils ne sont pas tactiles : un contact sur un pied ou sur un jeu entre appareils n'a pas de destinataire. Le pied du dessous du CD repose sur le fond, dans la marge basse. Les pieds n'existent pas dans le mode simple.
- **EF-PILE-04.** Pointage : le contact est converti en coordonnées de la pile, puis dans le repère de l'appareil touché (soustraction de son décalage). Les méthodes `pointerDown/Move/Up` de `IAppliance3d` restent inchangées ; c'est l'hôte (`gles_host.cpp`) qui désigne le destinataire. Pendant un appui, tous les événements suivants vont au même appareil (capture), même si le doigt sort de sa façade.

### 9.2 Source active et son

- **EF-PILE-05.** La règle « un seul appareil joue » est conservée : `SourceSwitcher` désigne l'appareil actif, qui détient la sortie audio. Les deux autres sont affichés **en veille** (afficheurs noirs, comportement existant de `drawInScene` pour une façade éteinte).
- **EF-PILE-06.** Un appui sur la touche de bascule d'un appareil (TUNER, CD, USB) appelle `requestSwitch` avec la cible, comme aujourd'hui. Un appui sur le bouton marche d'un appareil en veille le désigne actif ; il n'y a pas de bascule tant que l'actif est en veille (règle actuelle de `requestSwitch`).
- **EF-PILE-07.** En mode pile, le démarrage est sur le lecteur de CD (la dernière source n'est plus restaurée, modification de `SourceSwitcher` faite dans cette session). L'avertissement du lecteur USB sur ses données obligatoires (adresse de contact) apparaît à la demande de l'USB, pas au démarrage.
- **EF-PILE-08.** Le clavier agit sur l'appareil actif. La touche Tab fait tourner CD, tuner, USB comme aujourd'hui.

### 9.3 Séquences d'animation

- **EF-PILE-09.** La séquence de bascule (recul, rotation, retour devant l'appareil d'arrivée) est conservée. Au repos les trois appareils sont déjà visibles ; la séquence sert de **signal de changement de source** : la pile recule, tourne, puis revient. Ses constantes (`recoilMs`, `returnMs`, angles) restent celles de `sequence` ; les distances qui dépendent de la largeur (`framed.z − 2·kSceneWidth − playerDepth`, `stack.cpp`) sont recalculées avec la largeur de la pile.
- **EF-PILE-10.** La séquence d'insertion de la clé USB se joue sur place ; en pile, le cadrage ne change pas (les trois restent cadrés) et l'on vérifie sur image que la rotation n'écarte aucun appareil hors de l'écran.
- **EF-PILE-11.** Le mode « mouvement réduit » (`CDPLAT_IN3D_REDUCE_MOTION`) supprime recul et rotation, comme aujourd'hui.

### 9.4 Performance

- **EF-PILE-12.** Trois appareils dessinés à chaque image ne doivent pas dépasser le budget actuel du mode simple de plus de 50 %. Mesure : `CDPLAT_IN3D_DEBUG_FPS` et `FrameStats`, comparée à `docs/mesures_3d_p0.md`. Au repos, un appareil en veille ne demande pas de nouvelle image (`needsFrame` faux).
- **EF-PILE-13.** La qualité (`quality.cpp`) peut réduire les segments de maillage des appareils en veille ; c'est facultatif si le budget est tenu.

### 9.5 Fenêtres surgissantes

- **EF-PILE-14.** Une fenêtre surgissante ne couvre que l'afficheur de son appareil ; les deux autres restent visibles et utilisables, sauf un popup modal qui, comme aujourd'hui, bloque les contacts de son appareil seulement.

### 9.6 Fond

- **EF-PILE-15.** Hors de la pile, l'écran est rempli avec le fond actuel de la scène (`fond_ecran` de `ressources.json`) ou, à défaut, un noir doux. Aucun nouvel élément décoratif n'est ajouté.

## 10. Mode simple (4/3)

- **EF-SIM-01.** Le mode simple est le fonctionnement 3.2.2 : un appareil de 1024 × 600, bascule par séquence. Aucune modification de ses ressources ni de ses références de rendu (ENF-04).
- **EF-SIM-02.** Le mode simple est réservé aux écrans 4/3 : en 16/9 et 16/10, le programme démarre en mode pile.
- **EF-SIM-03.** **[H1]** La question de la main n'a pas d'effet en mode simple. Elle est tout de même enregistrée dans `affichage.conf` pour qu'un changement d'écran n'oblige pas à tout redemander.
- **EF-SIM-04.** Un utilisateur 16/9 qui veut garder l'ancien affichage le peut en choisissant `4-3` : l'écran est un choix libre, pas une détection.

## 11. Installeur

### 11.1 Windows (NSIS)

- **EF-INST-01.** Deux nouvelles pages personnalisées, sur le modèle de `finition.nsh` et `tuner.nsh` : **type d'écran** (trois boutons radio) puis **main** (deux boutons radio). Elles sont placées après les pages de finition de la façade.
- **EF-INST-02.** Présélection du type d'écran : le rapport de l'écran principal est calculé (`GetSystemMetrics`), `16-9` ou `16-10` choisi au plus proche, `4-3` si le rapport est inférieur à 1,45. Ce n'est qu'une présélection : l'utilisateur choisit.
- **EF-INST-03.** Écriture dans `$INSTDIR\affichage.conf` (lignes `ecran=` et `main=`). Installation silencieuse : `setup.exe /S /ECRAN=16-9 /MAIN=droite`. Sans option, une réinstallation conserve les valeurs précédentes ; à la première installation sans option, `4-3` et `droite`.
- **EF-INST-04.** La désinstallation supprime `affichage.conf`, laisse `affichage.json` de l'utilisateur.
- **EF-INST-05.** Les textes des pages sont en français, dans le même fichier de messages que les autres.

### 11.2 Linux (debconf)

- **EF-INST-06.** Deux questions ajoutées à `installer/debian/templates`, traitées par `config` et `postinst` ; écriture dans `/etc/cdplat-in3d/affichage.conf`. Les questions existantes (pays du tuner, etc.) ne changent pas. `tests/test_debconf.sh` est étendu.

### 11.3 Tests d'installeur

- **EF-INST-07.** Un test en ligne de commande (sur le modèle de `test_installer_countries`) vérifie : lecture de chaque valeur valide, rejet des invalides, priorité des niveaux (EF-CFG-02), défaut sans fichier.

## 12. Plan de modification du code

Les modifications suivent l'ordre « d'abord ce qui ne change aucun rendu » (§14).

| Fichier | Changement | Risque |
|---|---|---|
| `gles_core/types.h` | `SceneFormat`, `kStandardFormat`, `kCompactFormat`, alias `kSceneWidth/Height` | nul |
| `gles_core/camera.{h,cpp}` | `Camera(const CameraConfig&, SceneFormat = standard)`, `Viewport::fit` avec format | moyen : 14 occurrences, tests `test_picking`, `test_geometry` |
| `gles_core/geometry.{h,cpp}` | surcharges par format (EF-GEO-05) | faible, vérifié par comparaison de maillages |
| `gles_core/painter.cpp`, `texgen.cpp` | idem | faible |
| `gles_core/stack.{h,cpp}` | `kStackStep` devient celui du format ; `renderStack` cadre plusieurs boîtiers à la fois | élevé : cœur de la pile |
| `gles_core/player_sequence.{h,cpp}` | distances de recul selon la largeur du format | moyen : `test_player_sequence`, `test_stack_sequence` |
| `player_champagne_gles/core/scene_config.{h,cpp}` | chargement de `ressources_compact.json` | faible |
| `player_champagne_gles/core/facade.cpp`, `cd_tray.cpp`, `render/scene.cpp` | constantes remplacées par le format de l'appareil | moyen |
| `usb/surface/usb_layout.cpp`, `plugins/usb_gles/render/usb_scene.cpp` | idem (12 occurrences) | moyen |
| `radio/surface/radio_layout.cpp`, `plugins/radio_gles/render/radio_scene.cpp` | idem | moyen |
| `plugins/common/host/appliance3d.h` | méthodes **virtuelles non pures** avec valeur par défaut : `format()`, `setHand(Hand)` | faible |
| `plugins/host_gles/gles_host.cpp` | construction des appareils selon le mode, cadrage pile, destinataire du pointage (EF-PILE-04) | élevé |
| `core/display_settings.{h,cpp}` (nouveau) | EF-CFG | faible |
| `main.cpp` | options `--ecran`, `--main`, variables d'environnement | faible |
| `installer/*.nsh`, `installer/debian/*` | EF-INST | faible |
| `CMakeLists.txt` | nouveaux fichiers, nouveaux tests | faible |

Règle de travail : **aucune correction sur un appareil du format standard sans demander**. Si le passage au format paramétré révèle un défaut dans l'existant, le noter et poser la question.

## 13. Tests et non-régression

### 13.1 Non-régression (à écrire en premier)

- **ENF-08.** Avant toute modification, figer des **empreintes** (hash) des maillages standard (façade, boîtier, bouton, tiroir, vis) et les enregistrer dans `tests/references/`. Un test compare les maillages produits après chaque jalon.
- **ENF-09.** Les images de référence des dossiers `3d`, `chaine`, `chaine3`, `radio`, `usb` sont rendues dans le mode simple avec tolérance nulle. Un écart bloque le jalon.
- **ENF-10.** `test_gles_plugin`, `test_scene3d_config`, `test_picking`, `test_stack_*`, `test_player_sequence`, `test_source_switcher`, `test_usb_*` et `test_radio_*` restent verts sans que leurs attentes soient changées.

### 13.2 Nouveaux tests

| Test | Vérifie |
|---|---|
| `test_display_settings` | EF-CFG-01 à 05, valeurs invalides, priorité, écriture atomique |
| `test_compact_layout` | EF-LAY-05, contraintes de recouvrement et de blocs, pour les trois appareils et les trois façades du tuner |
| `test_swap_blocks` | EF-MAIN-01 à 04 : conservation des tailles, position relative dans le bloc, involution |
| `test_format_geometry` | surcharges de `geometry` : standard identique à l'existant, compact aux bonnes dimensions |
| `test_stack_compact` | plafonds 1920 et 1080 (EF-GEO-11), somme 30 + 3 × (40 + 300) + 30 = 1080, cadrage des trois boîtiers, taux d'occupation 16/9 et 16/10, pieds non tactiles, destinataire du pointage, capture pendant l'appui |
| `test_compact_render` | images de référence du format compact, trois appareils, trois finitions, deux mains, en mode pile |
| `test_installer_display` | EF-INST-07 |

### 13.3 Vérifications à l'œil (soumises à l'auteur)

- Rendu compact de chaque appareil, main droite puis main gauche, finitions champagne/argent/noir.
- Raccord du brossage à x = 1024 (EF-GEO-07).
- Lisibilité de tous les popups (EF-LAY-08).
- Séquence de bascule et d'insertion de la clé en pile (EF-PILE-09, 10).

## 14. Jalons

| Jalon | Contenu | Livrable vérifiable |
|---|---|---|
| J0 | Empreintes et images de référence du format standard (ENF-08, 09) | tests verts, rien ne change |
| J1 | `SceneFormat`, alias, surcharges de géométrie et caméra | J0 toujours vert ; maillages standard identiques |
| J2 | Réglages d'affichage (`display_settings`, options, variables) | `test_display_settings` |
| J3 | Mise en page compacte du lecteur de CD, un appareil seul en format compact (option de développement) | image du CD compact, main droite et gauche |
| J4 | Idem pour le lecteur USB | images + `test_compact_layout` |
| J5 | Idem pour le tuner, trois façades | images + `test_compact_layout` |
| J6 | Mode pile : pieds, cadrage 1920 × 1080, pointage, source active, séquences | `test_stack_compact`, essai manuel |
| J7 | Installeur Windows et Linux | `test_installer_display`, installation silencieuse |
| J8 | Mesures de performance, réglages sur image, mise à jour de `README_BUILD.md` et du suivi de traçabilité | revue de l'auteur |

L'auteur valide l'image à la fin de J3, J4, J5 et J6 avant de continuer.

### Avancement

| Jalon | État | Remarques |
|---|---|---|
| J0 | fait | `test_format_baseline` : 11 empreintes de maillages ; les images de référence de `tests/references/{3d,chaine,chaine3,radio,usb}` sont inchangées |
| J1 | fait | `SceneFormat`, surcharges de `geometry`, `Camera`, `Viewport`, `Parallax` ; `SequenceConfig::format` pour le centre de rotation et le cadrage |
| J2 | fait | `core/display_settings` dans la bibliothèque `cdp_display` ; options `--ecran` et `--main` ; `test_display_settings` |
| J3 | fait | `ressources_compact.json`, blocs et `swapBlocks`, `test_compact_layout`, `test_compact_render` (références `tests/references/compact`) |
| J4 | fait | `usb/ressources/usb_compact.json`, `swapBlocks(FacadeLayout)`, `test_usb_compact_layout`, `test_usb_compact_render` |
| J5 | fait | `radio/ressources/webradio_compact.json` (trois façades), `swapBlocks`, popups compacts (`PopupLayout`), `test_radio_compact_layout`, `test_radio_compact_render` |
| J6 | fait | mode pile dans `gles_host.cpp` : pile de 1920 × 1080 (`pileFormat`, `pile.h`), pieds (`feet.h`, `applianceFeet`), pointage par appareil (`Camera::forFrame`) avec capture pendant l'appui, `SourceSwitcher::select`, `IAppliance3d::commandAt` ; `test_stack_compact` (références `pile_*`) |
| J7 | fait | `installer/affichage.nsh` (options `/ECRAN=` et `/MAIN=`, deux pages, `affichage.conf`, présélection par le rapport de l'écran), questions debconf `ecran` et `main`, `test_installer_display`, `tests/test_debconf.sh` étendu ; installation silencieuse essayée (valeurs valides, invalides, réinstallation, première installation, désinstallation) |
| J8 | fait | mesures (ci-dessus), `docs/README_BUILD.md`, `publish_windows.ps1` (vérifie `ressources_compact.json`), tableau de couverture ci-dessous |

Écarts avec le texte ci-dessus, décidés pendant J3 :

- l'option de développement du CD compact est `CDPLAT_IN3D_FORMAT=compact` (avec `CDPLAT_IN3D_MAIN=droite|gauche`) ; elle n'affiche que le lecteur de CD (tuner et USB non créés). Le choix par type d'écran la remplacera à J6 ;
- la profondeur du boîtier reste celle du format standard (`depthRatio` × 1024), conformément à EF-GEO-03 ;
- `test_swap_blocks` est fusionné dans `test_compact_layout` ;
- la fenêtre d'apprentissage infrarouge d'une scène compacte se règle par `scene3d.ir_popup` ;
- J4 et J5 : `Block`, `BlockSpan` et le calcul de l'échange sont partagés (`gles_core/blocks.h`) ; le format courant de dessin passe par `FormatScope` / `currentFormat()` (`gles_core/geometry.h`), ce qui évite de modifier chaque appel de placement ; l'ombre de façade (`facadeOcclusion`) suit ce format (les images du CD compact de J3 ont été régénérées) ;
- J4 : le port de la clé, la plaque et les touches de mode restent d'un seul tenant, dans le bloc commandes (la plaque ne se coupe pas) ; la clé insérée, qui sort de 40 mm vers l'utilisateur, est masquée dans les images d'un appareil seul (la caméra d'un appareil de 300 unités de haut la rapproche trop) et vue dans l'image `cle_en_place` ;
- J5 : les fichiers compacts du tuner portent `scene` et `blocs` par façade ; la liste des pays et l'aide du décodeur AAC deviennent un panneau posé sur l'afficheur (6 lignes au lieu de 9) ;
- le web (pages 2D) reste au format standard ;
- J6 : le mode est choisi par les réglages d'affichage (écran 16-9 ou 16-10 : pile ; 4-3 : mode simple) ; `CDPLAT_IN3D_FORMAT=compact` force la pile (essais). L'ancien essai « CD compact seul » disparaît ;
- J6 : en pile, la pile entière recule et tourne sur place pour la séquence de changement de source (pivot fixe au centre de la pile) ; la séquence de la clé USB fait de même, les trois appareils restant cadrés ;
- J6 : un appui sur un appareil qui n'est pas l'actif n'agit que sur son bouton marche (EF-PILE-06) : l'actif étant en veille, l'appareil touché devient actif (`SourceSwitcher::select`) et reçoit l'appui ; l'actif étant en marche, la bascule habituelle y mène et l'appareil se met en marche à l'arrivée ;
- J6 : la fenêtre est réduite pour tenir sur l'écran (95 % de la largeur, 90 % de la hauteur utiles), la pile gardant ses proportions ;
- J6 : l'ombre de contact des pieds n'est pas dessinée (les pieds sont noirs mats, sans reflet) ; à revoir à J8 si l'image la demande ;
- J6 : mesure sur la machine de développement, pile au repos, trois appareils éteints : 204 appels de dessin, 8 ms par image avec relecture de l'image (`test_stack_compact`) ; le démarrage mesure toujours le seul lecteur de CD.

### Couverture par les tests

| Exigences | Test |
|---|---|
| EF-GEO (format, plafonds, caméra), ENF-04 et 08 (rien ne change en standard) | `test_format_baseline`, images de `tests/references/{3d,chaine,chaine3,radio,usb}` |
| EF-CFG (réglages, priorité, défauts) | `test_display_settings` |
| EF-LAY, EF-MAIN (mises en page compactes, échange des blocs, involution) | `test_compact_layout`, `test_usb_compact_layout`, `test_radio_compact_layout` |
| EF-LAY-07 et 08 (afficheurs, fenêtres surgissantes) | images `test_compact_render`, `test_usb_compact_render`, `test_radio_compact_render` |
| EF-PILE-01 à 04 (pile, pieds, pointage, capture) | `test_stack_compact` (géométrie et pointage sans GPU, images `pile_*`) |
| EF-PILE-05 à 08 (source active, bouton marche d'un appareil éteint) | `test_source_switcher` (`select`) ; essai manuel du pointage à la souris |
| EF-PILE-09 à 11 (séquences) | images `pile_recul_*` et `pile_pause_*` ; essai manuel |
| EF-INST (installeurs) | `test_installer_display`, `test_debconf`, installation silencieuse Windows |

Essais manuels restant à la charge de l'auteur : pointage à la souris et au doigt sur
les trois appareils (touche d'un appareil éteint, curseur de volume tenu, molette),
séquence de changement de source à l'écran, insertion de la clé USB dans la pile,
fenêtre à 16/10 et sur un écran inférieur à 1920 × 1080.

## 15. Questions, hypothèses et risques

### 15.1 Hypothèses à confirmer

| Id | Hypothèse | Si faux |
|---|---|---|
| H1 | Le mode simple 4/3 garde le format standard actuel ; la main ne s'y applique pas | il faudrait une troisième mise en page, standard avec blocs échangés |
| H2 | « Droitier » = commandes à gauche, afficheurs à droite ; « gaucher » = l'inverse, tel que demandé | inverser la valeur par défaut, une ligne dans `display_settings` |
| H3 | En mode pile, un seul appareil joue ; les deux autres sont en veille | trois sources simultanées : changement profond de l'audio, hors périmètre |
| H4 | Les trois façades du tuner ont chacune une variante compacte | une seule variante compacte du tuner, choix de façade ignoré en pile |

### 15.2 Questions

- **[Q1]** Résolue en v1.1 : la pile fait 1920 × 1080 (16/9 exact) grâce aux pieds de 40 unités et aux marges de 30 (EF-PILE-01, 03). Reste à confirmer que les 90 % de hauteur occupés en 16/10 conviennent (bandes de 60 unités en haut et en bas) ; sinon il faudrait une scène 16/10 propre (1920 × 1200), non prévue.
- **[Q2]** La bascule de source en mode pile doit-elle garder la séquence de recul et de rotation (proposition), ou être instantanée, puisque tous les appareils sont déjà visibles ?
- **[Q3]** Le curseur de volume reste-t-il propre à chaque appareil (proposition) ou devient-il unique pour la pile ?

### 15.3 Risques

| Risque | Gravité | Parade |
|---|---|---|
| Régression silencieuse du rendu standard en paramétrant caméra et géométrie | élevée | ENF-08 à 10 en J0, jalon bloquant |
| Séquence de recul mal dimensionnée avec une pile large | moyenne | distances recalculées, essai manuel à J6 |
| Textes d'afficheur trop serrés en 730 × 252 | moyenne | EF-LAY-07, test de non-débordement |
| Zones tactiles trop petites sur petits écrans 16/9 | moyenne | EF-LAY-06, essai à 1280 × 720 |
| Charge de travail du tuner (trois façades à décliner) | moyenne | H4 permet de réduire à une façade si besoin |
| Plusieurs dépôts et installeurs à garder cohérents (Windows, Linux) | faible | tests d'installeur partagés |

## Annexe A. Arithmétique des rapports d'écran

| Affichage | Dimensions de scène | Rapport | Écran 16/9 (1,78) | Écran 16/10 (1,60) | Écran 4/3 (1,33) |
|---|---|---|---|---|---|
| Un appareil standard | 1024 × 600 | 1,71 | 100 % (96 % en largeur) | 94 % | 78 % |
| Un appareil compact | 1920 × 300 | 6,40 | 28 % | 25 % | 21 % |
| Pile de trois appareils compacts avec pieds | 1920 × 1080 | 1,78 | **100 %** | **90 %** | 75 % |

Lecture : part de la hauteur de la fenêtre occupée quand la scène est ajustée à la fenêtre en conservant ses proportions. Elle justifie les choix : pile en 16/9 et 16/10 (§9), mode simple standard en 4/3 (§10).
