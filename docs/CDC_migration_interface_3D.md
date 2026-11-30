# Cahier des charges technico-fonctionnel
## Migration de l'interface de CDPlat-in3D de la 2D vers une façade 3D temps réel (OpenGL ES natif)

| Élément | Valeur |
|---|---|
| Projet | `CDPlat-in3D` (racine de ce dépôt), à partir de la version 2.0.2 |
| Nouveau composant | `plugins/player_champagne_gles/` : plugin d'interface natif C++ / OpenGL ES |
| Composant conservé | `plugins/player_champagne_web/` : interface 2D actuelle (WebView), conservée comme repli |
| Cibles | Windows 10/11 x64 ; Debian 13 x86_64 ; Raspberry Pi 3 (arm64) ; Orange Pi PC (armhf) ; Orange Pi 4 Pro (arm64) ; Raspberry Pi 4/5 (arm64) — détail §1.4 |
| Matériel le plus faible | Raspberry Pi 3 (VideoCore IV) et Orange Pi PC (Mali-400) : OpenGL ES 2.0 |
| Rendu | OpenGL ES 2.0 (socle commun), fonctions d'OpenGL ES 3 utilisées si disponibles. Sous Windows : OpenGL ES traduit en **Direct3D 11** par ANGLE. Sous Linux : Mesa, ou pilote propriétaire sur l'Orange Pi 4 Pro |
| Affichage Linux | Plein écran sous Wayland si un compositeur tourne, sinon directement sur DRM/KMS sans compositeur (obligatoire sur l'Orange Pi 4 Pro) |
| Vue | Façade vue de face, relief visible, léger parallaxe |
| Modèles et textures | Entièrement générés par le code, aucun fichier graphique à produire |
| Licences | Uniquement des composants libres ou open source (§8), **sauf le pilote GPU propriétaire de l'Orange Pi 4 Pro** (dérogation §8.2) |
| Document de référence | [CDC_conversion_webview_windows_debian.md](CDC_conversion_webview_windows_debian.md) (architecture v2) |

---

## 0. Règles impératives pour la réalisation

1. **La logique ne bouge pas.** `UiController` (bibliothèque `cdp_ui_core`) reste la seule source de vérité : états des boutons, appuis longs, minuteries, popups, Bluetooth, IR. Le plugin natif l'utilise exactement comme le plugin web : il lit `viewModel()` et dépose des `UiInput`. Aucune règle métier dans le code de rendu.
2. **L'interface 2D actuelle reste disponible** (plugin web, inchangé) et sert de repli automatique si la 3D ne peut pas démarrer (§3.4). Elle n'est supprimée dans aucune phase.
3. **Les tests existants passent à chaque étape** (`ctest`), ainsi que les builds Windows, Linux x86_64, arm64 et armhf.
4. **Aucun lien direct avec les bibliothèques du pilote graphique** (`libEGL`, `libGLESv2`) : les fonctions OpenGL ES sont chargées à l'exécution par SDL (§3.2). C'est ce qui permet au même binaire arm64 de fonctionner avec Mesa et avec le pilote propriétaire de l'Orange Pi 4 Pro.
5. **Une branche par phase** (`feature/3d-p0-prototype`, `feature/3d-p1-socle`, …, §11), une pull request par phase vers `main`, avec les mesures de performance sur cible dans la description.
6. Les fichiers remplacés sont déplacés dans `legacy/` avec `git mv`, jamais supprimés.

---

## 1. Objectifs

### 1.1 Fonctionnels

- Afficher une **scène 3D** représentant la façade du lecteur : plaque en aluminium brossé champagne, boutons en relief, fenêtres LCD encastrées sous verre, cadre de pochette, popups en panneaux flottants.
- **Toutes les fonctions actuelles restent identiques** : mêmes boutons, mêmes commandes, mêmes popups, même texte LCD à matrice de points 5×7, même égaliseur 14×12, mêmes délais.
- **Retour visuel physique** sur chaque appui : enfoncement, ressort au relâchement, allumage du voyant, ombre qui se resserre.
- **Animations** de transitions : mise sous tension, extinction, ouverture et fermeture des popups, changement de pochette, clignotement Bluetooth, progression de l'appui long.
- **Parallaxe discret** : la caméra bouge de quelques degrés pour faire sentir le volume, sans jamais gêner la saisie (§4.3).

### 1.2 Techniques

- Plugin natif C++17 implémentant le contrat `IInterfacePlugin` existant, en boucle graphique sur le thread principal (`wantsMainThread()`, comme le plugin web).
- OpenGL ES 2.0 comme socle commun (seule API disponible sur Raspberry Pi 3 et Mali-400), extensions et OpenGL ES 3 en option.
- Fenêtre, contexte EGL et entrées par **SDL3** : Wayland, DRM/KMS, Windows.
- Trois niveaux de qualité (bas, moyen, haut) choisis automatiquement au démarrage (§7.2).
- Géométrie, textures, normales, occlusion ambiante et icônes **générées par le code** au démarrage, de façon déterministe.
- Mise en page toujours pilotée par `ressources.json`, étendu d'une section `scene3d` (§6) ; le plugin web l'ignore.

### 1.3 Hors périmètre

- Changement de la logique de lecture, du protocole de commandes ou du moteur.
- Modification du plugin web (2D), sauf corrections de bogues.
- Rotation libre de la caméra, vue isométrique de biais (remplacée par la vue de face avec parallaxe).
- Production de modèles par un graphiste, formats glTF ou FBX.
- Prise en charge du récepteur infrarouge intégré de l'Orange Pi PC : lot séparé (§1.5).

### 1.4 Matériel cible

| Cible | Système | GPU / pilote | Affichage | Contraintes principales | Niveau visé |
|---|---|---|---|---|---|
| Raspberry Pi 3 (B/B+) | Raspberry Pi OS 64 bits (arm64), Wayland | VideoCore IV, Mesa `vc4`, OpenGL ES 2.0 | Wayland (labwc) ou DRM/KMS | 1 Go de RAM partagée, textures ≤ 2048 px, faible débit de remplissage | Bas |
| Orange Pi PC (Allwinner H3, Cortex-A7) | Debian **32 bits (armhf)**, Wayland | Mali-400 MP2, Mesa `lima`, OpenGL ES 2.0 | Wayland ou DRM/KMS | **Fragment shaders en `mediump` uniquement** (pas de `highp`), 1 Go de RAM ; nouvelle cible armhf (§1.6) ; récepteur IR intégré | Bas |
| Orange Pi 4 Pro (Allwinner A733) | Image Orange Pi (noyau du fournisseur), arm64 | PowerVR BXM-4-64 MC1, **pilote propriétaire** (OpenGL ES 3.2, dérogation §8.2) | **DRM/KMS uniquement** : le pilote propriétaire ne fonctionnerait pas sous Wayland | Noyau et pilote figés sur ceux de l'image Orange Pi | Moyen |
| Raspberry Pi 4 / 5 | Raspberry Pi OS 64 bits | VideoCore VI / VII, Mesa `v3d`, OpenGL ES 3.1 | Wayland ou DRM/KMS | — | Moyen |
| PC Linux | Debian 13 x86_64 | Mesa ou pilote du GPU | Fenêtre Wayland / X11 | Développement et tests | Haut |
| PC Windows 10/11 | x64 | Direct3D 11 via ANGLE | Fenêtre | — | Haut |

### 1.5 Récepteur infrarouge de l'Orange Pi PC

`config/ir_sbc_config.json` contient déjà les profils `orange_pi_pc` et `orange_pi_successors` (type `lirc_mode2`, `/dev/lirc0`), mais `src/ir_remote_handler.cpp` ne gère que le type `gpio_nec` (`libgpiod`). Le récepteur intégré passe par le contrôleur CIR du SoC (pilote noyau `sunxi-cir`) : il faut une lecture LIRC MODE2 dans le moteur. Ce travail ne touche pas l'interface (la popup d'apprentissage IR reste la même) et fait l'objet d'un lot séparé ; il est cité ici parce que la recette de l'Orange Pi PC (§9.2) en dépend.

### 1.6 Conséquences sur la compilation

- **Cible armhf** : la chaîne `cmake/toolchains/debian-armhf.cmake` existe déjà, mais sans preset ni paquet. À ajouter : preset `linux-armhf-release`, paquet `cdplat-in3d_<version>_armhf.deb`, dépendances `:armhf` dans la procédure de préparation de la VM.
- **SDL3** : paquet Debian `libsdl3-dev` sur Debian 13 et Raspberry Pi OS récents ; sinon (image Orange Pi plus ancienne, vcpkg sous Windows) compilé depuis les sources par CMake, avec les backends Wayland, KMSDRM et OpenGL ES activés.
- **ANGLE** sous Windows : port vcpkg `angle` ; `libEGL.dll` et `libGLESv2.dll` installés à côté de `cdplayer.exe`.

---

## 2. Analyse de l'existant

### 2.1 Chaîne d'affichage actuelle (v2)

```
main.cpp ── charge un plugin d'interface (défaut : player_champagne_web)
UiController (cdp_ui_core) --viewModel() JSON--> WebBridge --eval--> app.js (DOM + canvas 2D)
entrées : app.js -> cdp_pointer({phase, target}) / cdp_popup(...) / cdp_key({key, ctrl}) -> UiInput
pochette : CoverArtService -> URI data: (base64)       spectre : engine->getSpectrumLevels()
police 5x7 : table kFont5x7 de plugins/player_champagne/matrix_display.h (font5x7.js généré par CMake)
```

Scène logique de 1024×600, mise à l'échelle et centrée. Ordre de superposition par `layer`. L'ancien plugin `player_champagne` (framebuffer / SDL2 GLES, option `CDP_BUILD_LEGACY_FB_PLUGIN`) montre que l'architecture plugin accepte déjà un rendu natif.

### 2.2 Inventaire des widgets (d'après `ressources.json`)

| Widget | Position (x, y) | Taille | Couche | Commande | Comportement à reproduire |
|---|---|---|---|---|---|
| `fond_ecran` (boîtier) | 0, 0 | 1024×600 | -1 | — | Image `boitier.png` |
| `lcd_fond` | 324, 175 | 677×284 | 0 | — | Fond des deux LCD |
| `lcd_top` | 324, 175 | 677×134 | 1 | — | 2 lignes de texte à points, ligne 2 défilante ; masqué pendant une popup |
| `lcd_bottom` | 324, 309 | 677×150 | 1 | — | Égaliseur 14 colonnes × 12 segments (bleu 0-5, orange 6-9, rouge 10-11, éteint RGB 20,10,8) |
| `cover_art` | 26, 175 | 283×283 | 2 | — | Pochette à 85 % du cadre, visible sous tension |
| `reflet_lcd` | 336, 188 | 650×256 | 2 | — | Reflet de verre au-dessus des LCD |
| `tuner` | 457, 120 | 150×45 | 1 | — | Bouton à deux états |
| `bluetooth` | 26, 470 | 129×80 | 1 | `t` | Appui court / long (3 s), clignotement 450 ms pendant l'écoute |
| `previous` | 165, 470 | 129×80 | 1 | `b` | Momentané (allumé 1 s) |
| `play` | 304, 470 | 129×80 | 1 | `p` | Bascule |
| `next` | 445, 470 | 129×80 | 1 | `n` | Momentané |
| `stop` | 584, 470 | 129×80 | 1 | `s` | Momentané |
| `eject` | 724, 470 | 129×80 | 1 | `e` | Momentané |
| `power` | 865, 470 | 129×80 | 1 | — | Marche / arrêt, compte à rebours d'extinction 5 s |
| Popup Bluetooth | 200, 158 | 624×284 | 10 | — | Attente défilante, puis liste de 5 lignes, sélection centrée, glisser et molette |
| Popup code PIN | (même zone) | 624×284 | 11 | — | Titre, 6 chiffres, pavé 3×4 (`1`…`9`, `EFF`, `0`, `OK`) |
| Popup apprentissage IR | 192, 90 | 640×420 | 12 | — | 3 lignes de texte, boutons `VALIDER` (désactivable) et `ANNULER` |
| Assombrissement | plein écran | — | — | — | Noir à 50 % autour d'une popup |

### 2.3 Modèle de vue disponible (`UiController::viewModel()`)

`power`, `powerOffCountdownMs`, `buttons.<nom>.{on, enabled, blinking}`, `lcd.{top, bottom, message, enabled, hidden}`, `eq.{enabled, columns, rows}`, `cover.visible`, `popups.bt.{visible, mode, items[{label, connected}], selected, lines}`, `popups.pin.{visible, digits}`, `popups.ir.{visible, decision, question, progress, command, status}`, `caps.{bluetooth, ir}`.

Ce modèle suffit au rendu 3D. L'état « bouton enfoncé » est connu localement par le plugin (pointeur), ce qui permet une réaction immédiate. Les entrées sont les `UiInput` existants : `PointerDown/Up/Cancel` (nom de widget), `BtSelect`, `BtScroll`, `PinKey`, `IrValidate`, `IrCancel`, `Key` (nom de touche au format `KeyboardEvent.key`).

---

## 3. Architecture cible

### 3.1 Vue d'ensemble

```
main.cpp ── choix du plugin (§3.4) ──► player_champagne_gles (3D)   ou   player_champagne_web (2D, repli)

plugins/player_champagne_gles/
  gles_plugin.cpp     contrat IInterfacePlugin, boucle principale (runMainThread), file d'événements
  platform/           SDL3 : fenêtre plein écran, Wayland / KMSDRM / Windows, contexte EGL,
                      entrées (tactile, souris, clavier -> UiInput), vsync
  gfx/                chargeur GLES (via SDL_GL_GetProcAddress), programmes, textures, maillages,
                      cibles hors écran, état GL, mesure des capacités
  scene/              façade, boutons, LCD, égaliseur, pochette, vitre, popups, caméra, picking,
                      ordre de dessin, rendu à la demande
  texgen/             textures procédurales (rendu GPU hors écran)
  geometry/           rectangles arrondis, extrusion, chanfreins, triangulation (earcut.hpp)
  text/               matrice 5x7 (port de lcd-matrix.js), texte TrueType des popups
  anim/               interpolations, ressorts, chronologies
  perf/               mesures, choix et dégradation de la qualité, surimpression de débogage
  shaders/            sources GLSL ES 1.00, embarquées dans le binaire à la compilation

Partagé, inchangé : cdp_ui_core (UiController, LayoutModel, text_utils), cdp_platform
Partagé, à adapter : CoverArtService (octets bruts en plus de l'URI data:), police 5x7 (§7.5)
```

### 3.2 Choix structurants

| Décision | Choix | Justification |
|---|---|---|
| Moteur | **Un seul moteur 3D, natif C++** | Fonctionne sur toutes les cibles, y compris l'Orange Pi 4 Pro sans Wayland ; pas de surcoût de WebKitGTK (mémoire, composition) sur les cartes à 1 Go ; une seule implémentation à maintenir |
| API | OpenGL ES 2.0, extensions et ES 3 en option | Seule API commune avec Raspberry Pi 3 et Mali-400 ; ANGLE la traduit en Direct3D 11 sous Windows |
| Fenêtre et entrées | SDL3 (zlib) | Wayland, DRM/KMS (sans compositeur), Windows, tactile evdev/libinput, avec un seul code |
| Chargement GL | Pointeurs de fonctions obtenus par `SDL_GL_GetProcAddress`, chargeur généré par glad | Pas de lien avec `libEGL` / `libGLESv2` : le paquet ne dépend pas des bibliothèques GL de Debian, qui pourraient masquer le pilote propriétaire de l'Orange Pi 4 Pro |
| Moteur 3D | Moteur minimal dédié (environ 3 000 lignes) | La scène compte une quinzaine d'objets fixes ; un moteur généraliste apporterait des dépendances lourdes sans gain |
| Caméra | Perspective à focale longue (champ vertical ≈ 20°), face à la façade | Le plan z = 0 correspond exactement aux coordonnées de `ressources.json` (1 unité = 1 pixel) ; les zones tactiles ne bougent presque pas |
| Textures | Générées sur le GPU au démarrage (rendu hors écran) | Aucun fichier à livrer ; quelques centaines de ms même sur Pi 3 |
| Éclairage | Matcap (bas), Blinn-Phong ou GGX simplifié (moyen, haut), occlusion précalculée partout | Le débit de remplissage du Pi 3 et du Mali-400 ne permet pas d'ombres dynamiques |
| Rendu à la demande | Dessin seulement si quelque chose change | Économise le GPU et la chauffe des cartes |
| Fil d'exécution | Boucle graphique sur le thread principal ; `UiController::tick()` sur ce même thread | Même modèle que le plugin web ; `UiController` exige un thread unique pour `tick()` |

### 3.3 Repère et unités

- x vers la droite, y vers le haut, z vers l'utilisateur. Conversion depuis la mise en page : `y3d = 600 - y`.
- La face avant de la plaque est en z = 0. Les boutons dépassent jusqu'à z = +14, les LCD et la pochette sont en creux (z = -6 à -10).
- Caméra sur l'axe à `d = (600 / 2) / tan(fov / 2)` (≈ 1 700 unités pour 20°) : à parallaxe nul, un point en z = 0 tombe exactement sur le pixel de la mise en page 2D ; un point en z = +14 est agrandi de moins de 1 %.
- La scène 1024×600 est mise à l'échelle et centrée dans la résolution réelle de l'écran (bandes noires si le rapport diffère), comme en v2.

### 3.4 Choix du plugin et repli au démarrage

1. Option `--ui auto|3d|2d` de `cdplayer` et variable `CDPLAT_IN3D_UI` (même valeurs, `auto` par défaut). `--plugin <chemin>` garde la priorité.
2. En `auto` ou `3d`, `main.cpp` charge `player_champagne_gles`. Son `initialize()` échoue proprement (retour `false`, message dans `runtime.log`) si :
   - aucun contexte OpenGL ES 2.0 ne peut être créé ;
   - le pilote est un rendu logiciel (`GL_RENDERER` contient `llvmpipe`, `softpipe` ou `SwiftShader`), sauf en `3d` forcé ;
   - la mesure de démarrage (60 images de la scène complète au niveau bas) donne un temps d'image médian supérieur à 33 ms, sauf en `3d` forcé.
3. En `auto`, après un échec, `main.cpp` libère le plugin 3D (fenêtre et contexte fermés) et charge `player_champagne_web` (2D). En `3d` forcé, l'échec arrête le programme avec un message clair.
4. Perte du périphérique graphique (ANGLE sous Windows, `EGL_CONTEXT_LOST`) : recréation de toutes les ressources GPU, qui sont toutes reconstructibles par le code ; repli 2D après deux pertes.
5. Le choix et sa raison sont journalisés.

---

## 4. Spécification fonctionnelle de la scène

### 4.1 Façade

- Plaque de 1024×600 et 18 d'épaisseur, coins arrondis (rayon 14), chanfrein avant de 3.
- Matière : aluminium brossé champagne (teinte de base RGB ≈ 214, 196, 160), brossage horizontal.
- Ouvertures : une cuvette par bouton (marge 4, profondeur 6, chanfrein 2), une fenêtre pour l'ensemble LCD (677×284, profondeur 8, lèvre chromée de 3), un cadre pour la pochette (283×283, profondeur 10).
- Triangulation des ouvertures par `earcut.hpp`. Occlusion ambiante précalculée dans une texture 1024×512 à partir d'un champ de distance des ouvertures.
- Bouton `tuner` : même construction que les autres boutons, format 150×45.

### 4.2 Boutons

| Aspect | Spécification |
|---|---|
| Forme | Pavé à coins arrondis (rayon 10) aux dimensions de la mise en page moins 6, chanfrein 2, hauteur 14 au repos |
| Matière | Aluminium un ton plus foncé que la plaque, brossage concentrique ou horizontal selon `scene3d` |
| Icône | Tracé vectoriel (`icons.cpp`, chemins de type SVG) gravé sur 1,5 de profondeur (carte de hauteur puis de normales) ; fond de la gravure émissif |
| Voyant | La gravure s'allume de la couleur de l'état `on` (teintes des PNG `_on` actuels, paramétrables) et s'éteint en `off` |
| Désactivé (`enabled = false`) | Gravure non éclairée et désaturée ; l'appui reste visible mais avec une course réduite de moitié |
| Zone de contact | Rectangle de la mise en page 2D (inchangée), projeté à l'écran (§4.6) |

Icônes à tracer : lecture, stop, précédent, suivant, éjection, marche/arrêt, Bluetooth, tuner, en s'inspirant des PNG actuels (conservés pour le plugin 2D).

### 4.3 Caméra et parallaxe

- Au repos : orientation de face, inclinaison verticale de base `pitch` = 4° (le dessus des boutons est légèrement visible).
- Parallaxe : rotation autour du centre de la façade de ±3° maximum (lacet) et ±2° (tangage).
- Source :
  - souris : position du pointeur, filtrée (constante de temps 250 ms) ;
  - écran tactile : dérive lente au repos (courbe de Lissajous, période 20 s, amplitude 1,5°) ;
  - **gel immédiat dès qu'un doigt ou un bouton de souris est enfoncé**, retour au repos en 300 ms, pour que la cible ne bouge jamais sous le doigt.
- Désactivable : `scene3d.camera.parallax = false` ou `CDPLAT_IN3D_REDUCE_MOTION=1` (animations alors réduites au seul enfoncement des boutons).
- Au niveau bas, la dérive au repos est désactivée par défaut, pour que le rendu à la demande puisse s'arrêter complètement.

### 4.4 LCD et égaliseur

- Fenêtre encastrée au fond noir bleuté (matière sombre légèrement rugueuse, remplaçant `lcd_fond`).
- Les deux lignes de `lcd_top` : **port C++ fidèle de `lcd-matrix.js`** (`textWidth`, `renderScroll`, `renderLine`, mêmes constantes : points ×1,5, zone de texte à 80 %, décalage de 8 px, défilement de 2 px par pas de 1/60 s, message temporaire fixe s'il tient dans la ligne). Le texte est dessiné dans un tampon mémoire, puis envoyé en texture uniquement quand le contenu ou le pas de défilement change.
- Rendu des points dans le shader : points arrondis ; léger halo aux niveaux moyen et haut, aucun au niveau bas.
- Égaliseur : un seul maillage statique de 168 segments (14×12) portant leurs indices de colonne et de rangée en attributs ; les niveaux arrivent en tableau `uniform` (14 valeurs, 28 en stéréo). Un seul appel de dessin, aucun envoi de géométrie. Couleurs identiques à la v2. Option `scene3d.equalizer.decay_ms` (0 par défaut = comportement actuel). Niveaux lus par `engine->getSpectrumLevels()` à 20 Hz, comme le plugin web.
- Vitre : plan transparent au-dessus des LCD avec reflet procédural (dégradé diagonal + faible réflexion de l'environnement), remplaçant `reflet_lcd`.
- `lcd.hidden` (popup ouverte) : contenu LCD et égaliseur estompés en 120 ms.

### 4.5 Pochette et popups

- **Pochette** : panneau carré dans son cadre. Image JPEG ou PNG reçue en octets de `CoverArtService` (§7.5), décodée par `stb_image`, redimensionnée en 512×512 (`stb_image_resize2`) pour les mipmaps, affichée à 85 % du cadre comme en v2. Décodage hors du thread graphique, envoi au GPU sur le thread graphique. Changement de pochette : rotation de 180° autour de l'axe vertical en 400 ms (niveau bas : fondu de 200 ms). Sans pochette ou hors tension : surface noire mate.
- **Popups** : panneaux 3D de 12 d'épaisseur, en z = +60, au-dessus de la scène assombrie (noir à 50 % par uniforme du shader, sans passe supplémentaire).
  - Bluetooth : lignes en matrice 5×7 (port de `renderLine` et `renderScroll`, icône de liaison, surlignage de la sélection), mêmes couleurs et vitesses qu'en v2.
  - Code PIN : titre et chiffres en police TrueType (DejaVu Sans Mono, rendue par `stb_truetype` dans un atlas), pavé 3×4.
  - Apprentissage IR : trois lignes en matrice 5×7 (fond et couleurs de la v2), boutons `VALIDER` / `ANNULER` en TrueType.
  - Les touches du pavé PIN et les boutons de la popup IR sont des **boutons 3D** du même composant que la façade (mêmes animations).
- Liste Bluetooth : glisser vertical et molette avec les mêmes seuils qu'aujourd'hui (une ligne par hauteur de ligne), conversion pointeur → coordonnées du panneau par intersection rayon / plan ; un appui sans glisser sélectionne la ligne (`BtSelect`).

### 4.6 Tests de contact (picking)

- Pour chaque widget actif : le rectangle de sa face avant est projeté à l'écran avec la caméra courante (4 sommets), test point-dans-polygone. Priorité à la couche la plus haute (popups d'abord).
- Le résultat est un nom de widget identique à ceux du plugin web, envoyé en `UiInput::PointerDown/Up/Cancel`. Le widget touché au `down` est conservé jusqu'au `up` (équivalent de la capture du pointeur de la v2).
- Pas de lecture de pixels (`glReadPixels`) : trop coûteuse sur Pi 3.

### 4.7 Entrées

| Source | Événements SDL | Traduction |
|---|---|---|
| Écran tactile | `SDL_EVENT_FINGER_DOWN/MOTION/UP/CANCELED` (premier doigt seulement) | Coordonnées normalisées → pixels de la fenêtre → picking |
| Souris | `SDL_EVENT_MOUSE_BUTTON_DOWN/UP` (bouton gauche), `MOUSE_MOTION`, `MOUSE_WHEEL` | Idem ; molette → `BtScroll` dans la liste Bluetooth |
| Clavier | `SDL_EVENT_KEY_DOWN` (répétition ignorée) | Table de correspondance vers les noms `KeyboardEvent.key` attendus par `UiController::handleKey` (`" "`, `"Enter"`, `"Escape"`, flèches, `"MediaPlayPause"`, `"MediaTrackNext"`, `"MediaTrackPrevious"`, `"MediaStop"`, lettres, chiffres), `ctrl` d'après les modificateurs |
| Fermeture | `SDL_EVENT_QUIT`, `requestStop()`, signal | Arrêt propre de la boucle |

La table de correspondance clavier est testée unitairement. En DRM/KMS, aucun curseur n'est affiché en usage tactile ; si une souris est détectée, le plugin dessine son propre curseur.

---

## 5. Animations

Toutes les animations sont **basées sur le temps** (pas sur le nombre d'images) : un ralentissement du rendu ne ralentit pas l'interface. Durées et courbes paramétrables dans `scene3d.animations`. Elles sont purement visuelles, interruptibles à tout moment, et ne retardent jamais l'envoi d'une commande.

| Animation | Déclencheur | Spécification par défaut |
|---|---|---|
| Enfoncement | Appui sur un bouton (local, immédiat) | Course de 8 en 70 ms (sortie cubique) ; ombre de contact resserrée ; gravure assombrie de 15 % |
| Relâchement | Relâchement ou annulation | Retour en 160 ms par ressort amorti (dépassement 8 %) |
| Changement d'état du voyant | `buttons.X.on` | Fondu de 80 ms vers la couleur `on` ou `off` |
| Momentané | `on` pendant 1 s puis `off` (piloté par `UiController`) | Même fondu ; décroissance de 250 ms à l'extinction |
| Clignotement Bluetooth | `blinking` + bascule de `on` toutes les 450 ms | Fondu de 60 ms à chaque bascule |
| Appui long (Bluetooth, 3 s) | Bouton maintenu (local) | Anneau lumineux qui se remplit autour de la gravure en 3 s ; disparaît au relâchement |
| Mise sous tension | `power` passe à vrai | Rétroéclairage LCD de 0 à 100 % en 400 ms, balayage de l'égaliseur de gauche à droite en 300 ms, pochette en fondu |
| Compte à rebours d'extinction | `powerOffCountdownMs > 0` | Voyant marche/arrêt pulsé à 1 Hz, LCD atténué progressivement sur 5 s |
| Ouverture de popup | `popups.X.visible` vrai | Panneau de z = -40 à +60, échelle 0,92 → 1, opacité 0 → 1 en 180 ms ; assombrissement 0 → 50 % |
| Fermeture de popup | `visible` faux | Inverse en 120 ms |
| Sélection Bluetooth | `selected` change | Surlignage glissé vers la nouvelle ligne en 100 ms |
| Changement de pochette | Nouvelle image | Rotation 400 ms (moyen, haut) ou fondu 200 ms (bas) |
| Défilement LCD | Inchangé | 60 pas/s comme en v2 |
| Parallaxe | §4.3 | — |

Le module `anim/` fournit des interpolations (linéaire, cubique, ressort amorti critique ou sous-amorti), des chronologies annulables, et un indicateur « animation en cours » utilisé par le rendu à la demande.

---

## 6. Extension de `ressources.json`

Ajout d'une section facultative. Toutes les valeurs ont un défaut dans le code ; un fichier v2 sans cette section doit donner la scène décrite ici.

```json
"scene3d": {
  "camera":  { "fov_deg": 20, "pitch_deg": 4, "parallax": true,
               "parallax_yaw_deg": 3, "parallax_pitch_deg": 2, "idle_period_s": 20 },
  "quality": "auto",
  "materials": {
    "facade": { "color": [214, 196, 160], "brush": "horizontal", "brush_strength": 0.6, "roughness": 0.35 },
    "button": { "color": [190, 172, 138], "brush": "concentric", "roughness": 0.3 },
    "lcd":    { "background": [8, 10, 18] }
  },
  "facade":  { "thickness": 18, "corner_radius": 14, "bevel": 3 },
  "button_defaults": { "height": 14, "travel": 8, "corner_radius": 10, "bevel": 2, "well_depth": 6 },
  "buttons": {
    "power":     { "icon": "power",     "led_on": [255, 60, 40],  "led_off": [70, 20, 15] },
    "bluetooth": { "icon": "bluetooth", "led_on": [60, 140, 255], "led_off": [20, 30, 60] }
  },
  "animations": { "press_ms": 70, "release_ms": 160, "release_overshoot": 0.08,
                  "popup_open_ms": 180, "popup_close_ms": 120, "power_on_ms": 400, "cover_ms": 400 },
  "equalizer": { "decay_ms": 0 }
}
```

Lecture par un nouveau `Scene3dConfig::parse` (nlohmann/json), testé unitairement ; `LayoutModel::parse` reste inchangé. Les positions et tailles restent celles des sections existantes : une seule source de mise en page pour les deux plugins.

---

## 7. Exigences techniques du rendu

### 7.1 Compatibilité OpenGL ES 2.0

- Shaders GLSL ES 1.00 ; **`precision mediump float` dans tous les fragment shaders** (Mali-400). Les calculs sensibles (coordonnées de matrice LCD, profondeur) sont faits dans le vertex shader ou en coordonnées locales de faible amplitude.
- Textures en puissances de 2 dès qu'elles utilisent mipmaps ou répétition ; textures dynamiques non puissances de 2 en `GL_CLAMP_TO_EDGE` sans mipmaps.
- Taille maximale de texture : 2048. Pas de textures flottantes, pas de cibles de rendu multiples ; rendu hors écran en RGBA8 uniquement.
- Index 16 bits (pas de dépendance à `GL_OES_element_index_uint`).
- Extensions utilisées seulement si présentes : `GL_OES_standard_derivatives` (halo), `GL_EXT_texture_filter_anisotropic` (brossage), `GL_OES_vertex_array_object` (optimisation).
- Anticrénelage par multiéchantillonnage demandé à la création du contexte (`SDL_GL_MULTISAMPLESAMPLES`) aux niveaux moyen et haut ; nouvel essai sans multiéchantillonnage si le contexte est refusé.
- Toutes les ressources GPU sont reconstructibles à partir du code (§3.4, point 4).

### 7.2 Niveaux de qualité

| Paramètre | Bas (Pi 3, Orange Pi PC) | Moyen (Pi 4/5, Orange Pi 4 Pro) | Haut (PC) |
|---|---|---|---|
| Éclairage | Matcap + occlusion précalculée | Blinn-Phong, 1 lumière + environnement | GGX simplifié, 2 lumières + environnement |
| Cartes de normales | Boutons seulement | Toutes surfaces | Toutes surfaces |
| Anticrénelage | Non (chanfreins pour adoucir les arêtes) | MSAA 4× | MSAA 4× |
| Halo LCD | Non | Oui | Oui |
| Parallaxe au repos | Non | Oui | Oui |
| Texture de brossage | 256² | 512² | 1024² |
| Fréquence visée | 60 images/s | 60 | 60 |
| Budget appels de dessin | ≤ 40 | ≤ 80 | libre |
| Budget sommets | ≤ 30 000 | ≤ 80 000 | libre |
| Budget mémoire GPU | ≤ 24 Mo | ≤ 64 Mo | ≤ 128 Mo |

Choix automatique : `GL_RENDERER` (VideoCore IV / Mali-400 → bas ; V3D / PowerVR → moyen ; autres → haut), puis mesure de démarrage. Un niveau est abaissé si le temps d'image au 95e centile dépasse 20 ms pendant 5 s consécutives, jamais relevé en cours d'exécution. Forçage : `--quality low|medium|high`, `CDPLAT_IN3D_QUALITY` ou `scene3d.quality`.

### 7.3 Génération procédurale

| Ressource | Méthode | Taille |
|---|---|---|
| Géométrie de la façade | Contour arrondi + ouvertures (`earcut.hpp`), extrusion et chanfreins | — |
| Boutons, cadres, lèvres | Générateur commun « rectangle arrondi extrudé et chanfreiné » | — |
| Aluminium brossé (couleur, rugosité) | Bruit 1D étiré + bruit de valeur, rendu GPU hors écran, raccordable | 256² à 1024² |
| Normales du brossage | Dérivée du bruit dans la même passe | idem |
| Icônes | Tracés vectoriels → carte de hauteur (rastérisation CPU avec anticrénelage) → normales par filtre de Sobel | atlas 512×256 (8 icônes de 128²) |
| Occlusion ambiante de la façade | Champ de distance des ouvertures, flou | 1024×512 |
| Matcap / environnement | Dégradés d'un studio simple (lumière douce en haut à gauche) | 256² |
| Reflet de la vitre | Dégradé diagonal + bande lumineuse | 256² |

Exigences : génération **déterministe** (graine fixe, même résultat à chaque démarrage), durée totale ≤ 500 ms sur Pi 3, aucune écriture sur disque.

### 7.4 Boucle de rendu et performance

- Boucle : traitement des événements SDL → `UiController::tick()` → comparaison du modèle de vue avec le précédent → mise à jour des animations → dessin seulement s'il faut redessiner (modèle de vue modifié, spectre reçu, défilement LCD actif, animation ou parallaxe en cours) → `SDL_GL_SwapWindow` avec vsync.
- Quand rien ne change : attente bloquante des événements (`SDL_WaitEventTimeout`, au plus 50 ms pour les minuteries de `UiController`), pas de dessin ni d'échange de tampons.
- Ordre de dessin : opaques de l'avant vers l'arrière (façade et boutons), puis égaliseur et LCD, puis vitre et popups transparentes de l'arrière vers l'avant.
- Regroupement des boutons par matière (un programme, un atlas, uniformes par bouton).
- Mesures intégrées (`perf/`) : images/s, temps d'image médian et au 95e centile, appels de dessin, mémoire texture estimée. Surimpression avec `CDPLAT_IN3D_DEBUG_FPS=1` (variable existante) ; résumé dans `runtime.log` toutes les 60 s.
- Option `--screenshot <fichier.png>` : rend une image de la scène et quitte (documentation, tests §9.1).

### 7.5 Modifications du code existant

| Fichier | Modification |
|---|---|
| `main.cpp` | Options `--ui auto|3d|2d` et `--quality` ; plugin par défaut `player_champagne_gles` ; repli vers `player_champagne_web` (§3.4) |
| `plugins/player_champagne_web/cover_art_service.*` | Déplacé dans une bibliothèque commune (`cdp_ui_services`) ; fournit les octets et le type MIME de l'image en plus de l'URI `data:` (le plugin web garde l'URI) |
| `plugins/player_champagne/matrix_display.h` (table `kFont5x7`) | Table déplacée dans `core/font5x7.h`, source unique pour le plugin natif et pour `tools/gen_font_js.cmake` |
| `CMakeLists.txt` | Option `CDP_BUILD_GLES_PLUGIN` (ON par défaut), cible `player_champagne_gles`, shaders embarqués, dépendances, installation, presets armhf |
| `CMakePresets.json` | Preset `linux-armhf-release` |
| `build_deb.sh` | Architecture armhf ; dépendance `libsdl3-0` (ou SDL3 fournie dans le paquet si absente de la cible) ; **aucune dépendance** à `libegl1` / `libgles2` |
| `installer/cdplat-in3d.nsi`, `publish_windows.ps1` | Ajout de `player_champagne_gles.dll`, `SDL3.dll`, `libEGL.dll`, `libGLESv2.dll` |
| `UiController` | **Aucune modification attendue.** Si un besoin apparaît, il est ajouté au modèle de vue sans changer la logique, avec un test dans `test_ui_controller` |

### 7.6 Spécificités DRM/KMS (sans compositeur)

- Utilisé d'office sur l'Orange Pi 4 Pro ; sur les autres cartes, quand aucun compositeur Wayland ne tourne (`WAYLAND_DISPLAY` absent), ou forcé par `SDL_VIDEO_DRIVER=kmsdrm`.
- Lancement par un service systemd au démarrage, utilisateur membre des groupes `video`, `render` et `input`, aucun autre serveur graphique sur le même écran. Fichier de service fourni dans le paquet (désactivé par défaut).
- Mode d'affichage : mode natif de l'écran, scène mise à l'échelle et centrée.
- Synchronisation verticale par le retournement de page KMS ; aucun retournement quand rien ne change.
- Sortie propre : restauration du mode d'affichage et de la console à l'arrêt (Ctrl+Q, extinction, signal).
- Journal au démarrage : pilote vidéo SDL, plateforme EGL, `GL_VENDOR`, `GL_RENDERER`, `GL_VERSION`, mode d'affichage.

### 7.7 Exigences non fonctionnelles

| Exigence | Valeur cible |
|---|---|
| Latence appui → enfoncement visible | ≤ 1 image (≤ 17 ms) après l'événement d'entrée |
| Latence appui → commande envoyée | ≤ celle de la v2 |
| Temps de démarrage de l'interface | ≤ 2 s sur Pi 3, ≤ 500 ms sur PC |
| Mémoire du processus | Inférieure à celle du plugin web 2D sur la même carte |
| Charge CPU au repos (rien ne bouge) | ≤ 2 % d'un cœur sur Pi 3 |
| Taille ajoutée au paquet | ≤ 2 Mo (hors SDL3 si fournie) |
| Réseau | Aucun accès propre à l'interface |

---

## 8. Bibliothèques et licences

### 8.1 Composants autorisés

| Composant | Rôle | Licence | Provenance |
|---|---|---|---|
| SDL3 (SDL2 en secours) | Fenêtre, Wayland, DRM/KMS, EGL, entrées | zlib | Debian / vcpkg / sources |
| glad (code généré) | Chargeur des fonctions OpenGL ES | MIT (générateur), Apache 2.0 (registre Khronos) | Copié dans `third_party/` |
| GLM | Mathématiques 3D | MIT | Debian / vcpkg |
| earcut.hpp | Triangulation des polygones à trous | ISC | `third_party/` |
| stb_image, stb_image_resize2, stb_truetype, stb_image_write (tests) | Pochette, texte des popups, captures | Domaine public / MIT | `third_party/` |
| DejaVu Sans Mono | Police des popups PIN et IR | Licence libre Bitstream Vera / domaine public | Embarquée dans le binaire |
| nlohmann/json | Lecture de `scene3d` | MIT | Déjà utilisé |
| ANGLE | OpenGL ES → Direct3D 11 sous Windows | BSD-3-Clause | vcpkg |
| Mesa (`vc4`, `lima`, `v3d`…) | Pilotes OpenGL ES sous Linux | MIT | Système |

Toute nouvelle dépendance : licence vérifiée, fichier de licence copié, version figée notée dans `third_party/README.md` et dans `THIRD_PARTY.md` (à créer, également installé avec le programme).

### 8.2 Dérogation : pilote GPU propriétaire de l'Orange Pi 4 Pro

Sur l'Orange Pi 4 Pro uniquement, le pilote GPU propriétaire fourni par Orange Pi / Allwinner (bibliothèques `libEGL`, `libGLESv2` d'Imagination et module noyau associé) est autorisé, faute de pilote libre OpenGL ES utilisable sur l'A733 (le pilote libre de Mesa pour ce GPU ne fournit que Vulkan). Cette dérogation est limitée :

- **pas de lien à la compilation** : chargement à l'exécution par SDL (règle 0.4) ; le même paquet arm64 fonctionne avec Mesa sur les autres cartes. Si les bibliothèques du pilote ne sont pas aux emplacements standard, leur chemin est donné par `SDL_VIDEO_EGL_DRIVER` et `SDL_OPENGL_ES_DRIVER` dans le fichier de service ;
- **pas de redistribution** : le pilote n'est ni copié dans le dépôt ni inclus dans le paquet, et le paquet n'en dépend pas ; il vient de l'image système Orange Pi ;
- **pas de code spécifique** au pilote, hormis la détection de `GL_RENDERER` (niveau de qualité) et d'éventuels contournements de bogues documentés ;
- aucune autre carte n'est concernée.

**Affichage retenu : DRM/KMS sans compositeur** (§7.6), le pilote propriétaire ne fonctionnant pas sous Wayland d'après des retours d'utilisateurs d'autres cartes A733. À vérifier en P0 : le pilote fournit EGL sur GBM (plateforme utilisée par le backend `kmsdrm` de SDL). S'il ne fournit que EGL sur `fbdev` ou une plateforme « null », le plugin crée sa surface EGL sur cette plateforme par un petit module dédié. Si aucune ne fonctionne, la carte utilise l'interface 2D. Le résultat est consigné dans le rapport de P0, avec les versions exactes de l'image, du noyau et du pilote.

Remarque : sous Windows, le plugin web 2D de repli utilise toujours WebView2 (composant Microsoft gratuit mais non open source), comme en v2. Le rendu 3D, lui, n'en dépend pas.

---

## 9. Tests et validation

### 9.1 Automatiques (`ctest`)

- Les tests C++ existants passent sans modification.
- Nouveaux tests unitaires, sans GPU :
  - `test_geometry` : générateurs (nombre de sommets, normales unitaires, absence de triangles dégénérés, ouvertures correctement percées) ;
  - `test_picking` : le centre de chaque widget de `ressources.json` renvoie le bon nom, à parallaxe nul et maximal ; les bords et les zones vides ne renvoient rien ;
  - `test_lcd_matrix` : le port C++ de la matrice donne les mêmes largeurs et positions que les formules de `lcd-matrix.js` (valeurs de référence notées dans le test) et la même image pour des textes de référence ;
  - `test_anim` : interpolations aux bornes, ressort qui se stabilise, annulation ;
  - `test_keymap` : correspondance des touches SDL vers les noms attendus par `UiController` ;
  - `test_scene3d_config` : valeurs par défaut, lecture et erreurs de `scene3d` ;
  - `test_quality` : choix du niveau selon `GL_RENDERER` et les mesures.
- Test de rendu `test_gles_render`, exécuté seulement si un contexte OpenGL ES peut être créé sans écran (EGL sans surface sous Mesa, ou fenêtre cachée) : rend des états de référence (repos, sous tension, popups, bouton enfoncé) avec une horloge figée et les compare à des images de référence (`tests/references/3d/`) avec une tolérance (écart moyen ≤ 2 niveaux sur 255).

### 9.2 Recette manuelle sur chaque cible

- Chaque bouton : appui court, appui long (Bluetooth), bouton désactivé, glissé hors du bouton puis relâché (même résultat qu'en v2).
- Mise sous tension, extinction avec compte à rebours, lecture d'un CD avec pochette, changement de disque.
- Popups Bluetooth (attente, liste, glisser, molette, sélection), code PIN, apprentissage IR (avec le récepteur intégré sur Orange Pi PC, une fois le lot §1.5 livré).
- Clavier (touches média, Ctrl+Q), écran tactile et souris.
- DRM/KMS et Wayland sur Raspberry Pi 3 et Orange Pi PC ; DRM/KMS sur Orange Pi 4 Pro ; retour correct à la console à l'arrêt.
- Repli 2D forcé (`--ui 2d`) et automatique (pilote logiciel, contexte impossible).
- Mesures `CDPLAT_IN3D_DEBUG_FPS=1` relevées et jointes à la pull request.

### 9.3 Critères d'acceptation

1. Toutes les fonctions de la v2 sont accessibles et se comportent à l'identique (recette §9.2).
2. Niveau bas sur Raspberry Pi 3 et Orange Pi PC : temps d'image médian ≤ 16,7 ms et 95e centile ≤ 25 ms pendant une lecture avec égaliseur actif.
3. Orange Pi 4 Pro avec le pilote propriétaire, en DRM/KMS : niveau moyen à 60 images/s, recette complète.
4. Aucune erreur OpenGL ni avertissement dans `runtime.log` sur une heure de fonctionnement (vérification `glGetError` en build de débogage).
5. Repli 2D fonctionnel sur une machine sans accélération GPU.

---

## 10. Risques

| Risque | Probabilité | Impact | Mesure |
|---|---|---|---|
| Débit de remplissage insuffisant (Pi 3, Mali-400 MP2) | Moyenne | 3D saccadée | Niveau bas, pas d'anticrénelage, rendu à la demande, DRM/KMS plutôt que Wayland ; critère de décision en P0 |
| Orange Pi 4 Pro : pilote propriétaire sans EGL sur GBM | Moyenne | Backend `kmsdrm` de SDL inutilisable | Surface EGL sur `fbdev` ou plateforme « null » (§8.2), sinon interface 2D |
| Orange Pi 4 Pro : pilote lié à un noyau et à une image précis | Moyenne | Mises à jour bloquées, bogues non corrigeables | Versions figées et notées ; pas de code dépendant du pilote ; repli 2D toujours actif |
| Précision `mediump` (Mali-400) : artefacts sur la matrice LCD ou la profondeur | Moyenne | Visuel | Calculs en coordonnées locales ; tests visuels sur Mali-400 |
| SDL3 absente de l'image Orange Pi ou de Raspberry Pi OS | Moyenne | Dépendance à fournir | Compilation de SDL3 par CMake et installation dans le paquet |
| Cible armhf nouvelle (Orange Pi PC) | Certaine | Effort de compilation et de paquet | Preset, paquet et dépendances armhf dès P1 |
| Fuite de la logique d'interface dans le code de rendu | Moyenne | Divergence entre 2D et 3D | Règle 0.1 ; relecture ; tests `test_ui_controller` inchangés |
| Écart visuel avec la v2 jugé non souhaité | Faible | Reprise | Validation des captures à la fin de P4 |

---

## 11. Découpage en phases

| Phase | Contenu | Livrable | Critère de fin |
|---|---|---|---|
| **P0 – Prototype et mesure** | Programme C++ minimal (SDL3 + OpenGL ES 2.0) : façade, 8 boutons, une ligne LCD, égaliseur, niveau bas, sans finition. Mesures sur Pi 3 (Wayland et DRM/KMS), Orange Pi PC (armhf, build manuel), Orange Pi 4 Pro (DRM/KMS, pilote propriétaire, plateformes EGL disponibles), Pi 4/5, Windows (ANGLE) | Rapport `docs/mesures_3d_p0.md` | **Décision écrite** : budgets confirmés ou ajustés ; plateforme EGL de l'Orange Pi 4 Pro ; mode d'affichage par défaut sur chaque carte |
| P1 – Socle | Plugin `player_champagne_gles` vide mais complet : fenêtre, contexte, entrées, boucle, `UiController`, repli 2D dans `main.cpp`, police 5×7 et `CoverArtService` partagés, SDL3 / ANGLE / armhf dans les builds et paquets | Plugin qui affiche une scène grise et pilote le lecteur | Commandes fonctionnelles, repli 2D, builds des 4 architectures |
| P2 – Moteur | `gfx/`, shaders embarqués, caméra, picking, rendu à la demande, niveaux de qualité, `perf/`, `--screenshot` | Scène grise tactile | `test_picking`, `test_quality` au vert |
| P3 – Génération | Géométrie complète, textures procédurales, icônes, occlusion | Façade texturée | ≤ 500 ms de génération sur Pi 3 ; `test_geometry` |
| P4 – Widgets | Boutons, LCD (port de la matrice 5×7), égaliseur, pochette, vitre | Façade fonctionnelle complète | Fonctions de la v2 hors popups ; `test_lcd_matrix` ; captures validées |
| P5 – Popups | Bluetooth, PIN, IR en panneaux 3D, texte TrueType | Interface complète | Recette §9.2 complète |
| P6 – Animations | §5 et parallaxe §4.3, réduction des mouvements | Interface animée | Latence §7.7 ; `test_anim` |
| P7 – Finition | Réglages par cible, service systemd, `test_gles_render`, documentation (`README_BUILD.md`, notes de version), paquets et installeur | Version 3.0.0 | Critères §9.3 ; la 3D devient l'interface par défaut |

---

## 12. Glossaire

- **ANGLE** : bibliothèque libre qui exécute OpenGL ES au-dessus de Direct3D sous Windows.
- **DRM/KMS** : interface du noyau Linux qui permet d'afficher directement sur l'écran, sans serveur graphique ni compositeur.
- **EGL / GBM** : interfaces qui relient OpenGL ES à l'affichage ; GBM est la variante utilisée en DRM/KMS.
- **Matcap** : texture qui donne la couleur d'une surface selon l'orientation de sa normale ; rendu métallique crédible pour un seul accès texture.
- **Occlusion ambiante** : assombrissement des creux et des angles, calculé une fois au démarrage.
- **Parallaxe** : léger déplacement apparent des éléments selon leur profondeur quand la caméra bouge.
- **Rendu à la demande** : l'image n'est recalculée que si quelque chose a changé.
- **Débit de remplissage** : nombre de pixels que le GPU peut colorier par seconde ; principale limite des Pi 3 et Mali-400.
