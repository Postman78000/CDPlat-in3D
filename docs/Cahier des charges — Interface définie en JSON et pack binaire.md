# Cahier des charges — Interface définie en JSON et pack binaire

4 décembre 2026 · version 1.2 (jalon J0 terminé : questions Q1 à Q8 du rapport J0 tranchées, §16.4), établie à partir du code de CDPlat-in3D 3.3.1 (branche `feature/format-compact`, commit `0a6c3f2`)

Destinataire : l'agent de développement (Claude Sonnet 5.5) chargé de la réalisation. L'auteur du projet valide les jalons et les rendus.

## Comment lire ce document

Chaque exigence porte un identifiant (EF = fonctionnelle, ENF = non fonctionnelle). Citez-le dans le code, les commits et les tests, comme dans les cahiers du lecteur USB, du tuner et du format compact.

Trois repères :

- **[Constat]** : fait relevé dans le code actuel, avec le fichier ;
- **[H1…]** : hypothèse prise pour compléter la demande, **confirmée** par l'auteur le 4 décembre 2026 (§16.1) ; elle a valeur de décision ;
- **[Décision]** : choix déjà validé par l'auteur ; ne pas le remettre en cause.

En cas de contradiction entre ce document et le code existant, ou d'un cas que ce document ne tranche pas, **posez la question avant d'avancer**.

## 1. Contexte et objectifs

Aujourd'hui, l'apparence de l'interface 3D est répartie entre :

- des fichiers JSON, lus à l'exécution (lecteur de CD) ou **incorporés au programme à la compilation** (tuner, lecteur USB) ;
- des **valeurs écrites dans le code** : épaisseurs, hauteurs et courses des touches, durées d'animation, couleurs des finitions, textes de l'afficheur, dessin des icônes, police matricielle, réglages de caméra ;
- des **textures calculées** par le programme (métal brossé, icônes, ombres) alors que des images de métal brossé existent déjà dans `resources/images/`.

Modifier un détail d'apparence oblige donc souvent à recompiler.

Le but :

1. **Toute la configuration de l'interface 3D** est décrite dans un ensemble de fichiers JSON, rangés dans un seul dossier source du dépôt. Les JSON désignent par un chemin relatif les images (textures, icônes), les polices et les autres ressources.
2. Ce dossier est **emballé dans un seul fichier binaire**, le **pack d'interface**, qui contient tous les JSON et toutes les ressources. **C'est ce fichier qui est livré par le setup.**
3. Le programme compilé **ne contient plus aucune information d'interface en dur**. Pour modifier l'interface, le programmeur ne touche qu'aux JSON et aux images, puis refait le pack, **sans recompiler**. Il ne recompile que s'il ajoute une **fonctionnalité nouvelle**, c'est-à-dire une commande ou un type d'élément que le programme ne connaît pas encore.

Objectifs mesurables :

1. **Non-régression au pixel** : après migration, toutes les images de référence de `tests/references/` sont reproduites avec les tolérances actuelles des tests de rendu, sans aucune régénération (`--update` interdit pendant la migration, sauf accord écrit de l'auteur).
2. **Modification sans recompiler** : les scénarios de l'annexe C (déplacer une touche, changer une couleur, remplacer une texture, modifier un texte, changer une durée d'animation, ajouter une touche liée à une commande existante) sont réalisés en ne modifiant que le dossier source, puis en refaisant le pack. Le binaire du programme reste **identique octet pour octet** (même SHA-256).
3. **Aucune donnée d'interface dans le code** : le test de l'ENF-HARD-01 (§12) passe.
4. **Un seul fichier livré** pour l'interface 3D : le setup installe le pack ; les JSON de mise en page, la police et les textures ne sont plus incorporés à l'exécutable.

## 2. Décisions déjà prises par l'auteur

| # | Sujet | Décision |
|---|---|---|
| D1 | Périmètre | **Rendu 3D GLES uniquement** : les trois appareils (CD, tuner, USB), formats standard et compact, mode pile, séquences, fenêtres surgissantes, caméra. Les interfaces web 2D et l'ancien plugin à images PNG sont **hors périmètre** (§3.2). |
| D2 | Profondeur | **Tout ce qui est paramétrable** sort du code : positions, tailles, couleurs, finitions, textes, icônes, polices, textures, hauteurs et courses des touches, animations, caméra, réglages visuels de la qualité. **Les shaders GLSL et le code de dessin restent compilés.** |
| D3 | Format du pack | **Archive ZIP** sous une extension propre (`.cdpack`), avec une empreinte SHA-256 vérifiée au chargement. |
| D4 | Chargement | En développement, une option charge **directement le dossier source**, sans emballer, avec **rechargement à chaud**. En production, **le pack seul**. Pack absent ou invalide : **message d'erreur clair et arrêt** de l'interface 3D, sans configuration de secours compilée. |
| D5 | Textures de métal | Le métal brossé vient **des images `resources/images/metal_brosse_*.png`** : le calcul par le programme (`brushedMetal`) n'est plus utilisé pour les finitions. |
| D6 | Textes | **Tous les textes visibles** sont dans le pack, **multilingue** : un fichier de messages par langue, langue choisie dans les réglages, repli sur le français. |
| D7 | Thèmes | **Un seul pack**, celui livré par le setup, à côté de l'exécutable. Pas de sélection de thème par l'utilisateur. |
| D8 | Version du pack | La version du pack **est celle du programme** (`project(... VERSION x.y.z)` de `CMakeLists.txt`) ; pas de numérotation propre (§7.2). |
| D9 | Journal | Les messages du **journal** émis par le code du périmètre sont **traduits** eux aussi, avec les mêmes fichiers de langue (EF-TXT-07). |
| D10 | Signature | Le pack est **signé** par l'auteur ; un pack modifié après signature est refusé (§10.5). |

## 3. Périmètre

### 3.1 Dans le périmètre

- Plugins `player_champagne_gles`, `radio_gles`, `usb_gles`, la bibliothèque `plugins/common/gles_core` et l'hôte `plugins/host_gles`.
- Les **noms de pays** (`radio/countries_fr.cpp`), qui produisent des textes visibles (Q1).
- Les parties partagées qui produisent ce que la 3D affiche : surfaces (`radio/surface`, `usb/surface`), vues et contrôleurs (`radio/ui`, `usb/ui`, `plugins/player_champagne_web/ui_controller.*`, utilisé aussi par la 3D). On y externalise les **textes visibles** et les **valeurs d'apparence** ; la **logique** reste dans le code.
- Le build (CMake), l'installation (`cmake --install`), le setup Windows (NSIS, `publish_windows.ps1`) et le paquet Debian, pour livrer le pack.

### 3.2 Hors périmètre (sans régression)

- **Interfaces web 2D** (`plugins/player_champagne_web/web`, `plugins/radio_web/web`, `plugins/usb_web/web`) : elles gardent leur fonctionnement et leurs fichiers `web/assets/*`. Elles ne lisent pas le pack. Mais certains fichiers qu'elles lisent ont aujourd'hui la même source que la 3D (`ressources.json`, `webradio.json`, `messages_decodeurs.json`, police 5 × 7). La règle est donc : **le dossier source du pack devient la seule source**, et le build **copie** ces fichiers vers `web/assets/` comme aujourd'hui (§10.3). Aucune modification du JavaScript n'est demandée, sauf pour suivre un renommage de chemin.
- **Ancien plugin** `plugins/player_champagne` (images PNG, framebuffer Linux) et `legacy/`.
- **Shaders GLSL** (`plugins/common/gles_core/shaders`) : ils restent incorporés au programme (D2).
- **Moteur audio, Bluetooth, réseau, base USB** : la logique ne change pas. Seuls les textes affichés à l'écran sont concernés.
- **Commandes de la télécommande Bluetooth** lues dans `ressources.json` par `PlayerEngine::loadBluetoothCommandsFromResources` (`core/player_engine.cpp:736`) [Constat] : ce n'est pas de l'interface. Ce bloc reste lu là où il l'est aujourd'hui (copie dans `web/assets/`), voir H5.

## 4. État actuel du code

| Sujet | Constat | Fichier |
|---|---|---|
| Mise en page CD | `ressources.json` et `ressources_compact.json`, lus **à l'exécution** dans `web/assets/` (recherche par `cdpui::findResourceRoot`) | `plugins/player_champagne/ressources/`, `plugins/host_gles/gles_host.cpp:223,243` |
| Valeurs par défaut CD | `SceneLayout`, `MaterialConfig`, `FacadeConfig`, `ButtonShape`, `AnimationConfig` ont des **valeurs par défaut d'interface** dans le code (ex. `pressMs{70}`, `thickness{18}`, curseur `knobWidth{40}`) ; `scene_config.cpp` les remplace par celles du JSON quand elles y figurent | `plugins/player_champagne_gles/core/scene_config.h`, `scene_config.cpp` |
| Mise en page tuner | `webradio.json`, `webradio_compact.json` **incorporés à la compilation** (`radio_embedded.h`, `radio_compact_embedded.h`) | `cmake/radio.cmake:54-75`, `radio/surface/embed_layout.cmake` |
| Mise en page USB | `usb.json`, `usb_compact.json` **incorporés** (`usb_embedded.h`, `usb_compact_embedded.h`) | `cmake/usb.cmake:147-168`, `usb/surface/embed_layout.cmake` |
| Textes USB | `usb_messages_fr.json` incorporé (`usb_messages_embedded.h`) ; test `test_usb_messages` : aucun littéral en majuscules dans les sources USB | `cmake/usb.cmake:12-21`, `usb/messages/` |
| Textes tuner et CD | Littéraux dans le code : environ 35 dans `radio/`, 30 dans `player_champagne_web/`, 11 dans `player_champagne_gles/` (ex. `kLoadingText`, « ÉCHEC CONNEXION BLUETOOTH ») | `radio/ui/radio_ui_controller.cpp`, `plugins/player_champagne_gles/render/scene.cpp:23`… |
| Constantes de scène | `kThickness`, `kCorner`, `kLcdDepth`, `kKeyHeight`, `kTravel`, `kPlateHeight`, `kScrollSpeed`, `kScrollPauseMs`, `kLogoFadeMs`, `kCoverFadeMs`, `kBlinkLedMs`… (29 `constexpr`) | `radio_scene.cpp:49-61`, `usb_scene.cpp:35-47`, `scene.cpp:20-21` |
| Valeurs dans le dessin | Littéraux numériques d'apparence dans les fonctions de dessin (ex. halo `1.68f`, ombre `0.5f - 0.15f * press`, pictogramme `0.62f`) | `*_scene.cpp`, `gles_core/painter.cpp` |
| Finitions | Couleurs par finition (`FinishStyle` : base, reflets, encre, voyants éteints, tons) **dans le code** ; textures lues dans `web/assets/textures/` | `gles_core/finish.h`, `finish.cpp` |
| Métal brossé | Images `metal_brosse_{champagne,argent,noir}_2048.png`, `_rugosite`, `metal_brosse_2048_normales.png`, faites par `brushed_metal.py` (racine du dépôt). Mais `brushedMetal()` **calcule encore** le brossage des boutons (`brush`, `brushRound` concentrique) | `resources/images/`, `gles_core/painter.cpp:104-105`, `scene.cpp:292-293` |
| Autres textures calculées | `matcap(256)`, `blurred()` (ombre et halo), `facadeOcclusion()` (déduite des ouvertures) | `painter.cpp:21,107-113`, `scene.cpp:294-298` |
| Icônes | Trois atlas **dessinés par le code** : `iconAtlas`, `usbIconAtlas`, `radioIconAtlas` ; noms `play`, `stop`, `previous`, `next`, `eject`, `power`, `bluetooth`, `tuner`, `usb`, `speaker`, `speaker_off`… | `gles_core/texgen.cpp` (458 lignes) |
| Polices | DejaVu Sans Mono incorporée (`embedded::kPopupFont`) ; police matricielle 5 × 7 de l'afficheur en tableau C++, convertie en `web/font5x7.js` pour le web | `cmake/gles_ui.cmake:69-74`, `core/font5x7.h`, `tools/gen_font_js.cmake` |
| Caméra | `CameraConfig` : `fovDeg{20}`, `pitchDeg{4}`, parallaxe, mouvement de repos | `gles_core/camera_config.h` |
| Séquences | `SequenceConfig` : durées et angles des séquences de bascule (en partie lus de `ressources.json`) | `gles_core/sequence_config.h` |
| Qualité | Seuils de performance (`kMaxStartupMedianMs = 33`, moniteur) et choix de ce qui est dessiné en qualité basse | `gles_core/quality.*`, `*_scene.cpp` |
| Commandes | Noms de commandes reconnus par contrôleur (ex. `kCommands` du tuner) ; les éléments JSON les désignent par `"commande"` | `radio/ui/radio_ui_controller.cpp:19` |
| Clavier | Correspondance touche SDL → nom de touche | `gles_core/keymap.cpp` |
| Bibliothèque ZIP | Aucune dans `vcpkg.json` (zlib est présent via curl, sans minizip) | `vcpkg.json` |
| Livraison | `publish_windows.ps1` vérifie une liste de fichiers obligatoires (dont `web\assets\ressources.json` et les textures) ; NSIS installe le contenu de `cmake --install` | `publish_windows.ps1:235-250`, `installer/cdplat-in3d.nsi` |

## 5. Vocabulaire

- **Dossier source d'interface** : le dossier `ui/` du dépôt, qui contient les JSON et les ressources. C'est **la seule source** de l'interface.
- **Pack** : le fichier `interface.cdpack`, archive ZIP produite à partir de `ui/`. C'est ce qui est livré.
- **Ressource** : un fichier du pack (JSON, PNG, TTF…), désigné par son **chemin logique** : chemin relatif à la racine du pack, séparateur `/`, sensible à la casse, sans `..`.
- **Manifeste** : `manifest.json`, à la racine du pack ; il décrit la version du format, les langues et les points d'entrée.
- **Index** : `index.json`, produit par l'outil d'emballage ; il donne la liste des ressources avec leur taille et leur SHA-256.
- **Clé de message** : identifiant d'un texte visible (ex. `radio.afficheur.echec_bluetooth`), traduit dans chaque fichier de langue.
- **Commande** : nom d'une action connue du programme (ex. `mute`, `bluetooth`), référencé par les éléments JSON.
- **Type d'élément** : sorte d'objet que le programme sait dessiner (ex. `touche`, `gravure`, `curseur_volume`). Ajouter une **instance** se fait en JSON ; ajouter un **type** demande du code.
- **Service de ressources** : le composant C++ qui ouvre le pack (ou le dossier source) et sert les ressources au reste du programme.

## 6. Principe de frontière : ce qui va dans le pack, ce qui reste dans le code

**EF-FRT-01** — Va dans le pack **toute valeur dont le changement modifie ce que l'utilisateur voit ou lit, sans modifier ce que fait le programme** :

| Catégorie | Exemples |
|---|---|
| Placement | rectangles, cercles, blocs commandes/afficheurs, ordre de la pile, pieds |
| Formes | épaisseurs, rayons d'angle, biseaux, hauteurs et courses des touches, profondeurs (afficheur, logo, VU-mètre, tiroir) |
| Matières | couleurs, teintes par finition, intensité du brossage, rugosité, reflets, tons des boutons |
| Images | textures de métal, icônes, images d'ombre et de halo si elles deviennent des images (§9.4) |
| Textes | libellés, gravures, messages de l'afficheur, titres des fenêtres, messages d'erreur visibles, unités |
| Typographie | polices, tailles, espacements, police matricielle de l'afficheur |
| Lumière | couleurs des voyants et du rétroéclairage, intensités des halos, opacités |
| Temps | durées d'animation, d'appui, de fondu, de défilement, de clignotement, de séquence |
| Caméra | champ de vision, inclinaison, parallaxe, mouvement de repos |
| Qualité | **ce qui change à l'image** selon le niveau (ex. « pas de libellé VOLUME en qualité basse ») |

**EF-FRT-02** — Reste dans le code :

- les **algorithmes** de dessin, de maillage, d'animation et d'interaction ;
- les **shaders** (D2) ;
- la **liste des types d'éléments** et des **commandes**, et ce que fait chaque commande ;
- les **seuils techniques** sans effet visuel direct : performance (`kMaxStartupMedianMs`, moniteur de qualité), protocoles, délais réseau, budgets d'appels de dessin vérifiés par les tests ;
- les **constantes mathématiques** et les conversions d'unités ;
- les **noms d'états de séquence** (`Idle`, `Recul`, `Ouverture`…), identifiants de journal et de test (Q6) ;
- les **durées de comportement** des contrôleurs : appui long, délai de syntonisation, délai de sauvegarde, reprise, rafraîchissement, retour au repos, délais Bluetooth (Q3) ;
- les **seuils de comportement** de la molette du tuner : zone morte, pas d'encoche (Q4) ;
- les messages **émis avant l'ouverture du pack** ou **sur l'échec de son ouverture** (EF-LOAD-04), seuls textes autorisés dans le code, en français et en anglais.

Les autres messages du journal ne restent **pas** dans le code : ils sont traduits (D9, EF-TXT-07).

**EF-FRT-04** (Q3, Q4) — Vont dans le pack, par appareil, les **durées d'affichage** : message, volume affiché, erreur affichée, écran d'accueil, voyant d'enregistrement, clignotement Bluetooth, frappe affichée (`kMessageDuration`, `kBtBlinkInterval`, `kMessage`, `kRecordLed`, `kSplash`, `kVolumeShown`, `kErrorShown`, `kTypedKeep`), ainsi que l'**angle de départ et le balayage** de la molette du tuner (`kStartDeg`, `kVolumeSweepDeg`), qui dessinent son repère.

**EF-FRT-03** — En cas de doute sur une valeur, appliquer le critère de l'EF-FRT-01 ; si le doute persiste, la mettre dans le pack et le signaler dans le compte rendu du jalon.

## 7. Le dossier source `ui/`

### 7.1 Arborescence

**EF-SRC-01** — Arborescence de départ. Les noms de fichiers sont en français et en minuscules, comme le reste du projet :

```
ui/
  manifest.json
  schemas/                       schémas JSON (§8.3), non emballés
  commun/
    finitions.json               couleurs et textures par finition (champagne, argent, noir)
    camera.json                  CameraConfig
    sequences.json               SequenceConfig (bascules, pile)
    pile.json                    pile, pieds, cadrage
    qualite.json                 effets visuels par niveau de qualité
    polices.json                 polices de texte et police matricielle
    icones.json                  nom d'icône → image
    clavier.json                 touche → commande, par appareil puis par contexte (EF-DIV-02)
  appareils/
    cd/
      standard.json              ex-ressources.json (partie interface)
      compact.json               ex-ressources_compact.json
      scene.json                 formes, matières, animations (ex-valeurs par défaut de scene_config.h)
    tuner/
      standard.json              ex-webradio.json
      compact.json               ex-webradio_compact.json
      scene.json                 ex-constantes de radio_scene.cpp
    usb/
      standard.json              ex-usb.json
      compact.json               ex-usb_compact.json
      scene.json                 ex-constantes de usb_scene.cpp
  messages/
    fr.json                      langue de référence, complète
    en.json                      (H1)
  images/
    textures/                    metal_brosse_*_2048*.png (D5), brossage concentrique (H2)
    icones/                      une image par icône (§9.5)
    effets/                      ombre, halo, matcap si ce sont des images (§9.4)
  polices/
    DejaVuSansMono.ttf
    LICENSE-DejaVu.txt
    matrice_5x7.json             ex-core/font5x7.h
```

**EF-SRC-02** — Les fichiers d'origine sont **déplacés** dans `ui/` avec `git mv`, pour garder l'historique ; ils ne sont pas copiés. `resources/images/metal_brosse_*.png` part dans `ui/images/textures/`. `brushed_metal.py` reste l'outil qui les produit ; son chemin de sortie est adapté.

**EF-SRC-03** — Le découpage en fichiers ci-dessus est un point de départ. L'agent peut le regrouper ou le subdiviser, **à condition** de garder un fichier par appareil et par format pour les mises en page, et de documenter l'arborescence finale dans `ui/LISEZMOI.md`.

### 7.2 Manifeste

**EF-SRC-04** — `manifest.json` contient au minimum (manifeste tel qu'il est **dans le pack** ; dans `ui/`, `version` est absent) :

```json
{
  "format": 1,
  "nom": "CDPlat-in3D",
  "version": "3.4.0",
  "langues": ["fr", "en"],
  "langue_par_defaut": "fr",
  "entrees": {
    "commun": ["commun/finitions.json", "commun/camera.json", "commun/sequences.json",
               "commun/pile.json", "commun/qualite.json", "commun/polices.json",
               "commun/icones.json", "commun/clavier.json"],
    "cd":    {"standard": "appareils/cd/standard.json",    "compact": "appareils/cd/compact.json",    "scene": "appareils/cd/scene.json"},
    "tuner": {"standard": "appareils/tuner/standard.json", "compact": "appareils/tuner/compact.json", "scene": "appareils/tuner/scene.json"},
    "usb":   {"standard": "appareils/usb/standard.json",   "compact": "appareils/usb/compact.json",   "scene": "appareils/usb/scene.json"}
  }
}
```

- `format` : version **du format des fichiers**. Le programme connaît la version qu'il sait lire ; un pack de format différent est refusé (EF-LOAD-05).
- `version` (D8) : **la version du programme** pour lequel le pack est fait. Elle n'est **pas écrite à la main** : `cdpack build` la reçoit de CMake (`--version ${PROJECT_VERSION}`) et l'écrit dans le manifeste emballé ; dans `ui/manifest.json`, le champ est absent ou ignoré. Le programme refuse un pack dont la version diffère de la sienne (EF-LOAD-05). Refaire le pack après une modification d'interface, sans recompiler, garde donc la même version ; `publish_windows.ps1` fait monter les deux ensemble.

## 8. Règles d'écriture des JSON

### 8.1 Conventions

**EF-JSON-01** — Encodage UTF-8 sans BOM. Les commentaires ne sont pas autorisés ; un champ `"_commentaire"` est permis à tout niveau et ignoré par le programme, comme dans `usb_messages_fr.json`.

**EF-JSON-02** — Unités, à rappeler en tête de chaque schéma :

| Grandeur | Unité | Exemple |
|---|---|---|
| Position, taille | unité de scène (1 unité = 1 pixel à l'échelle 1 ; repère en haut à gauche, y vers le bas) | `"rect": [586, 470, 104, 80]` |
| Profondeur, hauteur 3D | unité de scène | `"hauteur": 12` |
| Couleur | `"#RRGGBB"` ou `"#RRGGBBAA"` | `"#48E6F5"` |
| Durée | milliseconde | `"appui_ms": 70` |
| Vitesse | unités ou segments par seconde, précisé dans le nom | `"defilement_unites_s": 40` |
| Angle | degré | `"champ_deg": 20` |
| Facteur, opacité | nombre sans unité, de 0 à 1 sauf mention | `"opacite": 0.35` |

**EF-JSON-03** — Une ressource est désignée par son **chemin logique** (§5), relatif à la racine du pack : `"texture": "images/textures/metal_brosse_champagne_2048.png"`. Un chemin absolu, un chemin avec `..` ou un fichier absent du pack est une **erreur de validation**.

**EF-JSON-04** — Un texte visible est désigné par sa **clé de message**, préfixée par `@` : `"texte": "@commun.volume"`. Un texte littéral est permis **seulement** pour ce qui ne se traduit pas (nom de marque gravé « COMPACT disc », « INTERNET radio ») ; il doit alors être marqué `"traduire": false` dans l'élément. Toute autre chaîne visible sans `@` est une erreur de validation.

**EF-JSON-05** — Les noms de champs restent ceux déjà en usage dans chaque fichier (`rect`, `commande`, `icone`, `bloc`…, et les champs anglais du lecteur de CD comme `top_left`, `display_width`). **Aucun renommage massif** pendant cette migration ; un renommage éventuel fera l'objet d'un autre cahier.

### 8.2 Valeurs obligatoires, pas de valeurs par défaut cachées

**EF-JSON-06** — Une valeur d'interface **n'a plus de valeur par défaut dans le code**. Dans les structures C++ (`SceneLayout`, `ButtonShape`, `AnimationConfig`, `FinishStyle`, `CameraConfig`, `SequenceConfig`…), les initialiseurs d'interface sont retirés (ou mis à zéro), et le champ est **obligatoire** dans le JSON (schéma `required`).

**EF-JSON-07** — Exception : un champ peut rester facultatif si son absence a un sens **fonctionnel** documenté (ex. `"muet": null` = pas de touche muet sous le curseur). La valeur prise en son absence est alors une **valeur neutre** (0, vide, désactivé), jamais une valeur d'apparence.

**EF-JSON-08** — Pour éviter les répétitions, un fichier peut déclarer des **valeurs communes** réutilisées par ses éléments, comme `button_defaults` aujourd'hui dans `ressources_compact.json` [Constat]. Le mécanisme est le même pour les trois appareils : un bloc `"par_defaut"` par type d'élément, fusionné avec chaque élément avant validation.

### 8.3 Schémas et validation

**EF-JSON-09** — Chaque fichier JSON a un schéma **JSON Schema 2020-12** dans `ui/schemas/`. Le schéma décrit les types, les plages (ex. opacité 0..1), les champs obligatoires et les énumérations.

**EF-JSON-10** — Les **énumérations fermées** viennent du programme : liste des **commandes** par appareil, des **types d'éléments**, des **icônes connues du dessin** s'il en reste (§9.5). L'outil `cdpack` (§10.1) les obtient du programme lui-même (`cdpack schema --export`, à partir des tables C++), pour que schéma et code ne divergent jamais. Un élément qui cite une commande inconnue est **refusé** avec le message « commande inconnue "xxx" pour l'appareil tuner ; commandes connues : … ».

**EF-JSON-11** — La validation a lieu **à l'emballage** (le pack n'est pas produit si un fichier est invalide) et **au chargement** (le programme vérifie de nouveau, car le dossier source peut être chargé directement en développement). La bibliothèque de validation est au choix de l'agent (ex. `pboettch/json-schema-validator`, disponible dans vcpkg, licence MIT) ; elle est ajoutée à `vcpkg.json` et à `THIRD_PARTY.md`.

**EF-JSON-12** — Les vérifications que JSON Schema ne sait pas faire sont codées dans l'outil et le chargeur : ressource existante, clé de message existante dans la langue de référence, rectangles dans le format de l'appareil, éléments dans leur bloc (comme `test_*_compact_layout` aujourd'hui), commandes connues, pas deux éléments avec le même `id`.

**EF-JSON-13** — Message d'erreur : **fichier, chemin JSON, valeur, attendu**, en français, une erreur par ligne, toutes les erreurs d'un coup (pas seulement la première). Exemple : `appareils/usb/standard.json : /elements/12/rect/2 = -5 ; attendu : nombre positif`.

## 9. Contenu à externaliser

Pour chaque ligne : la donnée est **retirée du code** et lue depuis le pack, sans changer le rendu.

### 9.1 Mises en page

**EF-MEP-01** — Les six fichiers de mise en page (CD, tuner, USB × standard, compact) passent dans `ui/appareils/`. L'**incorporation à la compilation** est supprimée : `radio/surface/embed_layout.cmake`, `usb/surface/embed_layout.cmake`, `usb/messages/embed_messages.cmake` et les en-têtes produits (`radio_embedded.h`, `radio_compact_embedded.h`, `usb_embedded.h`, `usb_compact_embedded.h`, `usb_messages_embedded.h`) disparaissent.

**EF-MEP-02** — `radio_layout.cpp`, `usb_layout.cpp` et `scene_config.cpp` reçoivent le contenu JSON du **service de ressources** (§11), au lieu d'un tableau incorporé ou d'un fichier cherché sur le disque.

**EF-MEP-03** — **Le lecteur de CD standard n'a aucune section `scene3d`** (rapport J0, §4) : ses formes, animations, façade et tiroir viennent aujourd'hui des seules valeurs par défaut de `scene_config.h` et `cd_tray_config.h`. Le J2 crée `appareils/cd/scene.json` **en reprenant ces valeurs telles quelles** (rendu identique), puis retire les initialiseurs du code (EF-JSON-06). Les valeurs par défaut de `scene_config.h` (`lcdFrame`, `coverFrame`, `drawer`, curseur, etc.) passent dans `appareils/cd/scene.json` ou dans les fichiers de mise en page (EF-JSON-06).

### 9.2 Formes, matières et animations des scènes

**EF-SCN-01** — Les `constexpr` d'apparence de `radio_scene.cpp`, `usb_scene.cpp` et `scene.cpp` (§4) passent dans le `scene.json` de chaque appareil. Les valeurs communes aux trois appareils (épaisseur de façade 18, angle 14, hauteur de touche 12, course 6…) sont **dupliquées** dans chaque `scene.json` ou placées dans un fichier commun référencé. L'agent choisit et le documente.

**EF-SCN-02** — Les **littéraux numériques d'apparence** écrits dans les fonctions de dessin sont recensés (outil de recherche + lecture) et passent dans le JSON sous un nom explicite. Exemples :

| Code actuel | Champ proposé |
|---|---|
| halo `e.radius * 1.68f`, opacité `0.35f + 0.65f * led` | `bouton_rond.halo.rayon_facteur`, `.opacite_repos`, `.opacite_allume` |
| ombre ronde `e.radius + 8`, `0.5f - 0.15f * press` | `bouton_rond.ombre.marge`, `.opacite`, `.opacite_appui` |
| pictogramme `0.62f`, `0.82f` en standard | `touche.pictogramme.facteur` par format |
| inscription VOLUME `12`, `3`, décalage `30` | élément `gravure` dans la mise en page (EF-SCN-04) |

**EF-SCN-03** — `AnimationConfig` (CD) a un équivalent explicite pour le tuner et l'USB dans leur `scene.json` : appui, relâchement, voyant, clignotement, fondus, défilement, chute du spectre, etc.

**EF-SCN-05** (Q5) — **Pas d'uniformisation** pendant cette migration : le CD, le tuner et l'USB gardent chacun **leurs** valeurs, y compris quand elles diffèrent (`ButtonShape.height 14` et `travel 8` du CD contre `kKeyHeight 12` et `kTravel 6` du tuner et de l'USB ; fond d'afficheur ; rainure du curseur : `0.047/0.118` au CD, `12/30` sur 255 à l'USB). Chaque `scene.json` les porte. Unifier est l'objet d'un autre cahier.

**EF-SCN-06** — **Une seule source** pour les hauteurs de dessin et les hauteurs de pointage : `usb_interaction.h` (`kKey`, `kModeKey`, `kSlider`, `kMute`) et `radio_interaction`/`interaction.cpp` lisent les mêmes champs de `scene.json` que les scènes. Un test vérifie qu'elles ne divergent pas.

**EF-SCN-04** — Une inscription, un libellé ou un repère **dessiné par une fonction dédiée** alors qu'il pourrait être un élément de la mise en page (ex. `drawVolumeLabel`, `drawDrawerLabel` du lecteur de CD) devient un **élément** de type `gravure` (ou équivalent) dans le JSON, s'il existe un type capable de le dessiner à l'identique. Sinon, ses textes et valeurs passent dans le JSON et la fonction reste.

### 9.3 Finitions

**EF-FIN-01** — `finishStyle()` lit `commun/finitions.json` : pour chaque finition (`champagne`, `argent`, `noir`), les couleurs `base`, `reflets`, `encre`, `encre_alpha`, `voyant_eteint`, `ton_bouton`, `ton_biseau` et les textures (couleur, rugosité, normales).

**EF-FIN-02** — La liste des finitions vient du JSON. Ajouter une quatrième finition (ex. `bronze`) ne demande **que** le JSON et les images. Le choix de la finition (`--finish`, fichier d'installation, `finition.nsh`) accepte tout nom présent dans le JSON. Le setup NSIS, lui, garde sa liste propre (hors périmètre, H6).

### 9.4 Textures

**EF-TEX-01** (D5) — Le métal brossé des façades **et des boutons** vient des images du pack. `brushedMetal()` n'est plus appelé à l'exécution.

**EF-TEX-02** — Le **brossage concentrique** des boutons ronds et des touches (`brushRound`, calculé aujourd'hui avec `brushedMetal(..., true, kSeed + 11)`) devient une image du pack, produite **une fois** hors ligne (H2) :
- soit par `brushed_metal.py`, étendu d'une option concentrique ;
- soit par un petit outil C++ `tools/export_textures` qui appelle l'actuel `brushedMetal()` et écrit le PNG, pour que le rendu reste identique au pixel.
Le code de `brushedMetal()` peut ensuite être retiré du programme et ne rester que dans l'outil.

**EF-TEX-03** — Les textures **déduites de la géométrie** (`facadeOcclusion`, calculée à partir des ouvertures de la façade) restent calculées : elles dépendent de la mise en page et non d'un choix d'apparence. Leurs **réglages** (taille, intensité, flou) passent dans le JSON.

**EF-TEX-04** — `matcap(256)` et `blurred()` (ombre, halo) : même traitement que l'EF-TEX-02. Ce sont des images d'apparence ; elles sont exportées en PNG dans `ui/images/effets/` et chargées depuis le pack. Leurs dimensions et leur mode de répétition (`Wrap`) sont déclarés dans le JSON.

**EF-TEX-05** — Pour chaque texture, le JSON déclare : chemin, répétition (`repeter` / `bord`), mipmaps (oui/non), espace couleur (`srgb` / `lineaire`) et, s'il y a lieu, l'échelle couverte (`kBrushTile = 512`, `finishTile = 1024` aujourd'hui).

**EF-TEX-07** (Q7) — Les images exportées (brossage des touches et concentrique, `matcap`, ombre, halo) sont fournies **à la taille maximale utilisée aujourd'hui** (`brushSize` en qualité haute ; 512 pour le concentrique) et **réduites au chargement** selon la qualité, comme `loadFinishTextures` le fait pour les finitions. Le rendu doit rester identique au pixel **aux trois niveaux de qualité** (basse, moyenne, haute) ; `test_ui_textures` le vérifie niveau par niveau.

**EF-TEX-06** — Formats acceptés : PNG (obligatoire) et WebP (libwebp est déjà une dépendance). La taille des textures envoyées au processeur graphique reste celle que décide le programme selon la qualité (réduction à la puissance de 2, comme `loadFinishTextures`).

### 9.5 Icônes

**EF-ICO-01** — Les trois atlas dessinés par le code (`iconAtlas`, `usbIconAtlas`, `radioIconAtlas`) sont remplacés par **une image par icône** dans `ui/images/icones/` : PNG en niveaux de gris avec transparence, carré, **256 × 256** (H3). Le programme assemble l'atlas au chargement.

**EF-ICO-02** — `commun/icones.json` fait la correspondance nom → image : `{"play": "images/icones/play.png", ...}`. Les noms actuels sont conservés (`play`, `stop`, `previous`, `next`, `eject`, `power`, `bluetooth`, `tuner`, `usb`, `speaker`, `speaker_off`, `source`, `disc`, et ceux du tuner et de l'USB). Ajouter une icône = ajouter une image et une ligne, sans recompiler.

**EF-ICO-03** — Les images sont produites **une fois** par un outil (`tools/export_icons`) qui appelle les fonctions actuelles de `texgen.cpp`, pour un rendu identique. Ensuite, le dessin des icônes est retiré du programme.

### 9.6 Polices

**EF-POL-01** — DejaVu Sans Mono quitte `embedded.h` et vient du pack (`polices/DejaVuSansMono.ttf`). Sa licence l'accompagne dans le pack **et** reste installée à côté de l'exécutable (`LICENSE-DejaVu.txt`, contrôlée par `publish_windows.ps1`).

**EF-POL-02** — La police matricielle 5 × 7 de l'afficheur (`core/font5x7.h`) devient `polices/matrice_5x7.json` : un glyphe par caractère, 7 lignes de 5 bits. `tools/gen_font_js.cmake` produit `web/font5x7.js` **à partir de ce JSON** : le web reste identique, et il n'y a plus qu'une source.

**EF-POL-03** — `commun/polices.json` associe un rôle à une police et à ses réglages par défaut : `gravure`, `legende_touche`, `fenetre`, `afficheur_matriciel`.

### 9.7 Textes et langues

**EF-TXT-01** (D6) — Tous les textes visibles de l'interface 3D sont dans `ui/messages/<langue>.json` : afficheurs, fenêtres surgissantes (pays, Bluetooth, code PIN, pochettes, décodeur AAC), gravures traduisibles, libellés de touches, messages d'erreur affichés, textes de chargement (`kLoadingText`). `usb_messages_fr.json` et `messages_decodeurs.json` y sont fusionnés, sous les préfixes `usb.` et `decodeurs.`.

**EF-TXT-02** — Clés hiérarchiques, en minuscules, séparées par des points : `<appareil|commun>.<zone>.<sens>`. Exemple : `tuner.afficheur.echec_bluetooth`, `cd.fenetre.bluetooth.recherche`, `commun.volume`. Les paramètres gardent la syntaxe actuelle `{nom}` (`usb_messages_fr.json`).

**EF-TXT-03** — Langue : la langue choisie est, par priorité, `--lang`, puis `CDPLAT_IN3D_LANG`, puis le réglage d'installation, puis la langue du système si elle est disponible, puis `langue_par_defaut` du manifeste. Une clé absente d'une langue est prise **dans le français**, avec un avertissement dans le journal (une fois par clé).

**EF-TXT-04** — Afficheurs matriciels : le texte d'une clé passe par la translittération actuelle (`usbsurf::lcdText` et équivalents : majuscules ASCII, accents retirés, EF-UI-08). Une langue dont les caractères ne sont pas translittérables est refusée à l'emballage (vérification sur les clés marquées `afficheur.`).

**EF-TXT-05** — Le test `test_usb_messages` (aucun littéral en majuscules dans les sources USB) est **étendu** à toutes les sources de la 3D, du tuner, de l'USB et du contrôleur du CD (ENF-HARD-01).

**EF-TXT-06** — Le réglage de la langue s'ajoute aux réglages d'installation : page NSIS (Windows), question debconf (Linux), fichier `langue` à côté de `finition` (H4). Changer de langue prend effet au **prochain lancement**. Le rechargement à chaud (EF-LOAD-07) suffit en développement.

**EF-TXT-08** (Q1) — **Noms de pays** : une clé `pays.<code ISO 3166-1 alpha-2 en minuscules>` par pays dans chaque fichier de langue ; `radio/countries_fr.cpp` ne garde que la liste des codes et leurs règles (tri, regroupement). Le tri des noms suit la langue choisie.

**EF-TXT-09** (Q2) — **Interface `MessageSource`** : tout contrôleur partagé avec le web 2D (`UiController` du CD ; ceux du tuner et de l'USB s'ils le sont) reçoit ses textes par une interface injectée `MessageSource` (`std::string message(key, params)`), et non par un accès direct au service de ressources. L'hôte 3D la branche sur le pack (`UiResources`). L'hôte web la branche sur une **copie de `fr.json` et des autres langues produite par le build dans `web/assets/messages/`** (EF-PCK-09), lue par du code C++ de l'hôte web : **le JavaScript du web ne change pas**. Le web ne lit toujours pas le pack.

**EF-TXT-07** (D9) — **Journal traduit.** Les messages du journal émis par le code du périmètre (§3.1) passent par des clés `journal.<zone>.<sens>` des mêmes fichiers de langue, dans la langue choisie (EF-TXT-03). Règles :
- les **valeurs techniques** insérées (chemins, codes d'erreur, noms de fonctions, adresses Bluetooth, valeurs numériques) restent telles quelles, en paramètres `{…}` ;
- les messages émis **avant** l'ouverture du pack ou **sur son échec** restent dans le code, en français et en anglais (EF-FRT-02, EF-LOAD-04) ;
- le code hors périmètre (moteur audio, Bluetooth, réseau, base USB : §3.2) n'est pas concerné ; si l'un de ses messages est remonté et affiché par l'interface 3D, c'est un texte visible et il suit l'EF-TXT-01 ;
- une clé de journal absente de la langue choisie est prise dans le français, sans avertissement supplémentaire (pour ne pas boucler).

### 9.8 Caméra, séquences, pile, clavier, qualité

**EF-DIV-01** — `CameraConfig`, `SequenceConfig` et les réglages de pile (pas entre appareils, pieds, cadrage) sont lus de `commun/camera.json`, `commun/sequences.json` et `commun/pile.json`, sans valeur par défaut dans le code (EF-JSON-06).

**EF-DIV-02** (Q8) — `commun/clavier.json` associe une touche du clavier à une commande, **par appareil puis par contexte** (navigation, saisie, choix de source, fenêtre surgissante, écran d'erreur…), pour toutes les associations qui existent aujourd'hui dans le code des contrôleurs (CD : `ui_controller.cpp`, tuner : `radio_ui_controller.cpp`, USB : `usb_controller.cpp`). Les noms de touches sont ceux de `KeyboardEvent.key` (`Escape`, `MediaPlayPause`, `ArrowLeft`…). Le J4 commence par relever les contextes existants dans le code ; le fichier les reprend à l'identique. `keymap.cpp` (nom SDL → nom de touche) reste du code : c'est une conversion technique.

**EF-DIV-03** — `commun/qualite.json` décrit, par niveau (`basse`, `moyenne`, `haute`), les **effets visuels** activés : halo, ombres, liseré du curseur, libellés secondaires, taille maximale des textures. Les **seuils** qui déclenchent un changement de niveau restent dans le code (EF-FRT-02). Le budget de 40 appels de dessin en qualité basse, vérifié par `test_gles_render`, reste une exigence du code. Un JSON qui le dépasse fait échouer ce test, ce qui est le comportement voulu.

### 9.9 Liaison entre éléments et fonctions

**EF-LIA-01** — Un élément est lié à une fonction **uniquement par son champ `commande`**. Le programme garde, par appareil, la table des commandes qu'il sait exécuter (`kCommands` du tuner, équivalents du CD et de l'USB, à rendre explicites s'ils ne le sont pas).

**EF-LIA-02** — Sans recompiler, on peut :
- ajouter, déplacer, redimensionner ou retirer une instance d'un type connu (ex. une deuxième touche `mute`) ;
- changer sa commande pour une autre commande connue ;
- changer son icône, son texte, ses couleurs.

**EF-LIA-03** — Il faut recompiler pour : une **nouvelle commande**, un **nouveau type d'élément** ou un **nouveau comportement**. Le cahier ou la demande correspondante dit alors quels éléments JSON s'y rattachent.

**EF-LIA-04** — Le pointage (picking), les zones de clic et l'ordre de dessin se déduisent **uniquement** du JSON. Aucune zone cliquable n'est définie dans le code.

## 10. Le pack

### 10.1 Outil d'emballage `cdpack`

**EF-PCK-01** — Un outil en ligne de commande, `cdpack`, est compilé avec le projet (cible CMake). Il **partage le code** du chargeur et du validateur avec le programme : une seule implémentation des règles.

```
cdpack build  <dossier ui> -o <fichier .cdpack>   valide puis emballe
cdpack check  <dossier ui | fichier .cdpack>      valide sans produire
cdpack list   <fichier .cdpack>                   liste ressources, tailles, SHA-256
cdpack extract <fichier .cdpack> -o <dossier>     déballe (contrôle, comparaison)
cdpack schema --export <dossier>                  écrit les énumérations venues du code (EF-JSON-10)
```

Code de retour : 0 si tout va bien, 1 en cas d'erreur de validation, 2 en cas d'erreur d'entrée-sortie.

**EF-PCK-02** — `ui/schemas/` et `ui/LISEZMOI.md` ne sont **pas** emballés. Tout autre fichier présent dans `ui/` mais **référencé par aucun JSON** produit un **avertissement** (ressource orpheline), pas une erreur.

### 10.2 Format

**EF-PCK-03** (D3) — Le pack est une **archive ZIP** standard nommée `interface.cdpack`. Elle s'ouvre avec n'importe quel outil ZIP pour contrôle.

**EF-PCK-04** — Contenu : `manifest.json`, `index.json` (produit par l'outil), puis les ressources, à leur chemin logique. Les PNG, WebP et TTF sont **stockés sans recompression** (méthode `store`). Les JSON sont compressés (`deflate`).

**EF-PCK-05** — `index.json` donne, pour chaque ressource : chemin, taille, SHA-256. Le SHA-256 de `index.json` est écrit dans le commentaire de l'archive ZIP et dans un fichier `interface.cdpack.sha256` livré à côté. Au chargement, le programme vérifie **la signature de l'index** (§10.5), puis, **à la lecture de chaque ressource**, son empreinte (ENF-PERF-01). L'index signé couvre ainsi tout le contenu.

**EF-PCK-06** — **Pack reproductible** : à contenu identique, le fichier produit est identique octet pour octet (entrées triées par chemin, horodatages fixes à 1980-01-01, attributs fixes, pas de champ variable). Un test le vérifie (§13.2).

**EF-PCK-07** — Bibliothèque : **miniz** (vcpkg `miniz`, licence MIT), ajoutée à `vcpkg.json` et `THIRD_PARTY.md`. Une autre bibliothèque est possible si l'agent justifie le choix ; ne pas écrire de lecteur ZIP à la main.

### 10.3 Intégration au build

**EF-PCK-08** — Une cible CMake `ui_pack` produit `${CMAKE_BINARY_DIR}/interface.cdpack` à chaque build où un fichier de `ui/` a changé (dépendances `CONFIGURE_DEPENDS` sur `ui/**`). Elle dépend de la cible `cdpack`. Un pack invalide **fait échouer le build**.

**EF-PCK-09** — (voir aussi EF-TXT-09 : les fichiers de messages des langues sont copiés dans `web/assets/messages/`.) La cible `web_assets` (`CMakeLists.txt:479`) copie vers `web/assets/` les fichiers dont le web 2D a besoin, **à partir de `ui/`** : mises en page, `messages_decodeurs` (extrait ou copié selon la fusion de l'EF-TXT-01, le web devant retrouver un fichier au même format qu'aujourd'hui), textures. Le web ne voit aucune différence (§3.2).

**EF-PCK-10** — `install()` installe `interface.cdpack` et `interface.cdpack.sha256` **à côté de l'exécutable** (Windows) et dans `/usr/share/cdplat-in3d/` (Linux).

### 10.4 Setup et publication

**EF-PCK-11** — `publish_windows.ps1` :
- ajoute `interface.cdpack` et `interface.cdpack.sha256` à la liste des fichiers obligatoires ;
- vérifie le pack avec `cdpack check` avant de faire le setup ;
- retire de la liste les fichiers qui ne sont plus livrés à part pour la 3D, en gardant ceux du web 2D.

**EF-PCK-12** — Le setup NSIS reprend le pack sans traitement particulier (listes de fichiers produites par le script). La désinstallation le retire.

**EF-PCK-13** — Paquet Debian (`tools/build_debian_*.sh`, `installer/debian/`) : même règle, chemin `/usr/share/cdplat-in3d/interface.cdpack`.

### 10.5 Signature (D10)

**EF-SIG-01** — Algorithme : **Ed25519**, avec **libsodium** (vcpkg `libsodium`, licence ISC), ajoutée à `vcpkg.json` et `THIRD_PARTY.md`. La signature porte sur les octets exacts de `index.json`. Elle est rangée dans l'archive sous `signature.ed25519` (64 octets), hors de l'index.

**EF-SIG-02** — Deux paires de clés :

| Paire | Clé privée | Clé publique | Usage |
|---|---|---|---|
| **Officielle** | chez l'auteur, **jamais dans le dépôt** ; chemin donné par `CDPLAT_IN3D_PACK_KEY` | `keys/interface_pack_officielle.pub`, commitée | setup et paquets publiés |
| **Développement** | produite au premier build dans le dossier de build (`ui_pack_dev.key`), jamais commitée | idem, dans le dossier de build | builds locaux, tests |

**EF-SIG-03** — La clé publique est **compilée** dans le programme (ce n'est pas une donnée d'interface : EF-FRT-02). Une option CMake `CDP_UI_PACK_KEY=officielle|developpement` choisit laquelle ; par défaut `developpement`. Un programme officiel refuse un pack signé avec une clé de développement, et inversement.

**EF-SIG-04** — `cdpack build` signe le pack quand il reçoit une clé privée (`--key <fichier>`). La cible `ui_pack` signe avec la clé de développement, ou avec la clé officielle si `CDP_UI_PACK_KEY=officielle` et `CDPLAT_IN3D_PACK_KEY` sont fournis. Sans clé privée en mode officiel, **le build échoue** avec un message qui explique quoi faire.

**EF-SIG-05** — `cdpack keygen -o <prefixe>` produit une paire de clés (fichier privé lisible par son seul propriétaire). `cdpack check` vérifie aussi la signature si on lui donne la clé publique (`--pub`).

**EF-SIG-06** — Au chargement d'un **pack**, une signature absente, invalide ou d'une autre clé est une erreur bloquante (EF-LOAD-04), avec un message précis : « pack non signé », « signature invalide : le pack a été modifié après sa signature », « pack signé par une autre clé ». Le **dossier source** (`--ui-source`, développement) n'est pas signé et n'est pas vérifié.

**EF-SIG-07** — Conséquence voulue : pour modifier l'interface d'un programme **installé** sans recompiler, il faut refaire le pack **et le signer avec la clé officielle**. Seul l'auteur peut donc produire un pack accepté par le programme publié. `ui/LISEZMOI.md` l'explique (ENF-DOC-01).

**EF-SIG-08** — `publish_windows.ps1` : compile avec `CDP_UI_PACK_KEY=officielle`, exige `CDPLAT_IN3D_PACK_KEY` (arrêt avant compilation sinon), vérifie la signature du pack produit avec `keys/interface_pack_officielle.pub`, et **n'écrit jamais** la clé privée ni son chemin dans un fichier livré ou un journal. Même règle pour `tools/build_debian_*.sh`.

## 11. Chargement à l'exécution

### 11.1 Service de ressources

**EF-LOAD-01** — Une bibliothèque commune `plugins/common/ui_pack/` (espace de noms `cdpui::pack`, ou autre nom cohérent avec le projet) fournit :

```cpp
class UiResources {
public:
    // Ouvre un pack (.cdpack) ou un dossier source ; false + erreurs détaillées sinon
    static std::unique_ptr<UiResources> open(const std::filesystem::path& source,
                                             std::vector<std::string>& errors);
    const nlohmann::json& manifest() const;
    const nlohmann::json& json(std::string_view logicalPath) const;   // validé, mis en cache
    std::vector<uint8_t> bytes(std::string_view logicalPath) const;    // empreinte vérifiée
    ImageData image(std::string_view logicalPath) const;               // PNG/WebP décodé
    std::string message(std::string_view key,
                        const std::map<std::string, std::string>& params = {}) const;
    std::string language() const;
    uint64_t generation() const;   // augmente à chaque rechargement
};
```

L'interface est indicative ; l'agent l'adapte aux habitudes du code (types `ImageData`, `Rgb` de `gles_core`, gestion d'erreur sans exception comme `loadFinishTextures`).

**EF-LOAD-02** — Le service est ouvert **une fois** par l'hôte (`gles_host.cpp`) et passé aux trois appareils et à la pile. Aucun appareil ne cherche lui-même un fichier sur le disque.

### 11.2 Ordre de recherche

**EF-LOAD-03** (D4) — Source de l'interface, par priorité :
1. `--ui-source <dossier>` ou `CDPLAT_IN3D_UI_SOURCE` : **dossier source**, mode développement ;
2. `--ui-pack <fichier>` ou `CDPLAT_IN3D_UI_PACK` : pack désigné explicitement (tests, essais) ;
3. `interface.cdpack` à côté de l'exécutable (Windows, Linux portable), puis `/usr/share/cdplat-in3d/interface.cdpack` (Linux installé) ;
4. dans un arbre de build : `${CMAKE_BINARY_DIR}/interface.cdpack`.

Les noms d'options suivent ceux qui existent (`--ui`, `--finish`, `CDPLAT_IN3D_*`). Si `--ui` désigne déjà autre chose [Constat : `--ui` choisit l'interface], prendre des noms qui ne prêtent pas à confusion et les documenter dans `--help`.

### 11.3 Erreurs

**EF-LOAD-04** (D4) — Pack introuvable, illisible, signature absente ou invalide (EF-SIG-06), empreinte fausse ou contenu invalide : l'interface 3D **ne démarre pas**. Le programme affiche **la liste des erreurs** (EF-JSON-13) :
- dans le journal ;
- sur la sortie d'erreur ;
- dans une **boîte de dialogue** SDL (`SDL_ShowSimpleMessageBox`), qui ne dépend pas du pack.
Le programme s'arrête ensuite avec un code de retour non nul, distinct des autres causes d'échec de la 3D. Le texte de cette boîte est la **seule** chaîne d'interface autorisée dans le code, puisque le pack est justement indisponible. Elle est en français et en anglais.

**EF-LOAD-05** — `format` du manifeste différent de celui que connaît le programme, ou `version` du pack différente de celle du programme (D8) : même traitement, avec un message qui donne les deux valeurs.

**EF-LOAD-06** — Ce cas est différent du **repli actuel** vers l'interface web 2D quand la 3D est impossible (pilote, performance) [Constat : `Interface 2D : plugin web distinct, repli quand la 3D est absente`]. Pack invalide : **arrêt**, pas de repli (D4, voir H7).

### 11.4 Rechargement à chaud (développement)

**EF-LOAD-07** — Avec `--ui-source`, deux déclencheurs relisent le dossier source :
- la combinaison **Ctrl+R** ;
- l'option `--ui-watch`, qui scrute les dates de modification une fois par seconde.

Le rechargement revalide tout. **S'il échoue**, l'interface garde l'état précédent et affiche les erreurs dans le journal et dans un bandeau superposé à l'image (seul usage de texte en dur toléré, en mode développement uniquement). **S'il réussit**, les appareils reconstruisent mises en page, maillages et textures sans redémarrer l'audio ni perdre l'état de lecture.

**EF-LOAD-08** — Le rechargement à chaud **n'est pas disponible** avec un pack (production).

## 12. Exigences non fonctionnelles

**ENF-HARD-01** — **Aucune donnée d'interface en dur.** Un test `test_no_hardcoded_ui` analyse les sources du périmètre (§3.1) et échoue s'il trouve :
- un littéral de chaîne contenant une lettre majuscule visible (règle de `test_usb_messages` étendue), hors liste blanche commentée (noms de clés JSON, messages d'échec d'ouverture du pack de l'EF-LOAD-04) ; **les messages du journal ne sont pas dans la liste blanche** (D9) ;
- une couleur littérale (`#RRGGBB`, `glm::vec3(0.x, …)` sur une couleur nommée) dans les fichiers `render/`, hors liste blanche ;
- un `constexpr` flottant dans les fichiers `render/` et `surface/`, hors liste blanche (constantes mathématiques, budgets techniques de l'EF-FRT-02).

La liste blanche est un fichier du test, chaque entrée avec sa justification. Elle doit rester courte : au-delà de 30 entrées, le signaler à l'auteur.

**ENF-HARD-02** — Plus aucun `*_embedded.h` d'interface. Les shaders (`embedded.h` des shaders) restent incorporés (D2) ; la police en sort (EF-POL-01).

**ENF-PERF-01** — Démarrage : l'ouverture du pack, la vérification et le chargement des JSON et des textures n'ajoutent **pas plus de 150 ms** au démarrage actuel de la 3D, mesuré sur le PC de développement en qualité haute (H8). La vérification SHA-256 se fait à la lecture de chaque ressource, pas en relisant tout le pack au démarrage.

**ENF-PERF-02** — Mémoire : le pack n'est pas chargé en entier en mémoire. Les ressources sont lues à la demande, et les JSON validés sont gardés en cache.

**ENF-PERF-03** — Taille : le pack livré ne dépasse pas la somme de ses ressources + 5 %. Le setup ne grossit pas de plus de 2 Mo par rapport à la 3.3.1, la police et les textures quittant l'exécutable et `web/assets/textures` restant pour le web (H9).

**ENF-SEC-01** — La signature est vérifiée **avant** toute analyse du contenu (JSON, images). Le chargeur refuse les chemins dangereux dans l'archive : absolus, avec `..`, avec `\`, liens. Il refuse aussi une ressource de plus de 64 Mo et un taux de compression supérieur à 100 (bombe ZIP). Les images sont décodées avec les limites de taille actuelles.

**ENF-PORT-01** — Windows (MSVC) et Linux (GCC, ARM compris, `tools/build_debian_arm64.sh`). Chemins logiques en `/` partout, conversion UTF-8 → chemin natif par `cdp::pathFromUtf8`.

**ENF-TEST-01** — Tests **hors ligne**, comme aujourd'hui : `CDPLAT_IN3D_STATE_DIR` isolé, `CDPLAT_IN3D_RADIO_SERVER=http://127.0.0.1:9`. Aucun appel réseau réel.

**ENF-DOC-01** — `ui/LISEZMOI.md` explique au programmeur comment modifier l'interface : arborescence, conventions (EF-JSON-02), `cdpack check`, `--ui-source`, Ctrl+R, ajout d'une icône, d'une langue, d'une finition, d'une touche. `docs/README_BUILD.md` est mis à jour.

## 13. Tests

### 13.1 Non-régression (à faire en premier)

**T-NR-01** — Avant toute modification : relancer **tous** les tests (77 aujourd'hui) et noter le résultat. Les références de rendu actuelles (`tests/references/{3d,chaine,chaine3,compact,radio,usb}`) sont la **vérité**. Aucune ne doit changer pendant la migration (objectif 1).

**T-NR-02** — Les tests de rendu chargent le pack produit par le build (`--ui-pack`) et non plus `CDP_TEST_LAYOUT` ; les variables `CDP_TEST_LAYOUT*` de `cmake/*.cmake` sont remplacées par le chemin du pack ou du dossier `ui/`.

**T-NR-03** — Le web 2D : `test_usb_web`, `test_radio_web` et les tests du lecteur de CD web restent verts **sans modification de leurs attentes**.

### 13.2 Nouveaux tests

| Test | Vérifie |
|---|---|
| `test_ui_pack_format` | emballage d'un petit dossier de test ; lecture ; index ; empreintes |
| `test_ui_pack_reproductible` | deux emballages du même dossier donnent le même fichier (SHA-256 égal) |
| `test_ui_pack_errors` | un cas par erreur : pack absent, ZIP corrompu, empreinte fausse, manifeste absent, `format` inconnu, version du pack différente de celle du programme, pack non signé, signature invalide (un octet de l'index modifié), ressource modifiée après signature (empreinte fausse), pack signé par une autre clé, JSON invalide, champ obligatoire absent, valeur hors plage, ressource absente, chemin avec `..`, commande inconnue, clé de message absente, élément hors de son bloc ; message attendu pour chacun |
| `test_ui_source_equals_pack` | rendu identique au pixel avec `--ui-source ui/` et avec le pack |
| `test_ui_reload` | rechargement d'un dossier modifié (une couleur) : nouvelle génération, nouveau rendu ; rechargement d'un dossier invalide : état précédent conservé |
| `test_ui_messages` | toutes les clés utilisées par les JSON et par le code existent en français ; mêmes paramètres `{…}` dans toutes les langues ; clés inutilisées signalées ; repli sur le français |
| `test_ui_textures` | chaque texture et icône du pack est chargée ; les images exportées (EF-TEX-02, EF-ICO-03) sont identiques au pixel au calcul d'origine (test conservé tant que l'outil d'export existe) |
| `test_ui_no_recompile` | scénarios de l'annexe C appliqués à une copie de `ui/` dans un dossier temporaire : rendu modifié comme prévu, **sans** recompiler (même exécutable) |
| `test_no_hardcoded_ui` | ENF-HARD-01, y compris les messages du journal |
| `test_ui_pack_signature` | `cdpack keygen`, signature, vérification ; pack de développement refusé par un programme compilé avec une autre clé publique (clé de test) ; la clé privée n'apparaît dans aucun fichier produit |
| `test_ui_journal` | un message du journal sort dans la langue choisie ; repli sur le français ; paramètres techniques inchangés |
| `test_ui_pack_install` | `cmake --install` contient `interface.cdpack` et `.sha256` ; `cdpack check` réussit sur le fichier installé |

### 13.3 Vérifications à l'œil (soumises à l'auteur)

- Lancement du setup produit, sur une machine propre : l'interface s'affiche comme en 3.3.1 dans les trois finitions, en standard, en compact et en pile.
- Pack volontairement abîmé (un octet modifié) : boîte de dialogue lisible, arrêt propre.
- Mode développement : modification d'une couleur dans `ui/`, Ctrl+R, changement visible en moins de 2 s.
- Langue anglaise : textes de l'afficheur et des fenêtres traduits, aucun texte français restant dans la 3D.

## 14. Plan de modification (indicatif)

| Zone | Travail |
|---|---|
| `vcpkg.json`, `THIRD_PARTY.md` | miniz, validateur JSON Schema, libsodium |
| `keys/` (nouveau) | clé publique officielle (la clé privée reste chez l'auteur) |
| `plugins/common/ui_pack/` (nouveau) | service de ressources, validateur, messages, langue |
| `tools/cdpack/` (nouveau) | outil d'emballage |
| `tools/export_textures`, `tools/export_icons` (nouveaux, temporaires) | export unique des textures et icônes calculées |
| `ui/` (nouveau) | arborescence §7, `git mv` des JSON et images |
| `cmake/radio.cmake`, `cmake/usb.cmake`, `cmake/gles_ui.cmake`, `CMakeLists.txt` | suppression des incorporations, cible `ui_pack`, `web_assets` depuis `ui/`, installation, variables de test |
| `plugins/host_gles/gles_host.cpp`, `main.cpp` | ouverture du service, options, erreurs, Ctrl+R |
| `plugins/common/gles_core/{finish,painter,texgen,camera_config,sequence_config,quality}.*` | lecture depuis le service ; retrait des valeurs et du dessin d'icônes |
| `plugins/player_champagne_gles/core/scene_config.*`, `render/scene.cpp` | idem pour le CD |
| `plugins/radio_gles/render/radio_scene.cpp`, `radio/surface/radio_layout.*`, `radio/ui/*` | idem pour le tuner, textes en clés |
| `plugins/usb_gles/render/usb_scene.cpp`, `usb/surface/*`, `usb/ui/*`, `usb/messages/*` | idem pour l'USB, messages fusionnés |
| `plugins/player_champagne_web/ui_controller.*` | textes en clés (contrôleur partagé avec la 3D) |
| `publish_windows.ps1`, `installer/`, `tools/build_debian_*.sh` | livraison du pack |
| `tests/` | §13 |

## 15. Jalons

Chaque jalon se termine par : build complet vert, **tous** les tests verts, références de rendu **inchangées**, et un compte rendu à l'auteur (fait, reste, écarts, questions). Un commit par jalon au moins, message en français, identifiants d'exigences cités.

| Jalon | Contenu | Validation |
|---|---|---|
| J0 | Relevé de l'état (T-NR-01) ; inventaire complet des valeurs et textes en dur (EF-SCN-02), livré sous forme de tableau dans `docs/` ; réponses aux hypothèses §16.1 | auteur |
| J1 | `ui_pack` (service), `cdpack`, format, manifeste, index, empreintes, **signature et clés de développement**, erreurs ; tests `test_ui_pack_*` | tests |
| J2 | Migration des six mises en page dans `ui/`, fin des incorporations, chargement par le service, `web_assets` depuis `ui/` | rendu identique, web identique |
| J3 | Textures (métal depuis les images, concentrique, matcap, ombre, halo), icônes, polices | rendu identique, `test_ui_textures` |
| J4 | Constantes de scène, finitions, caméra, séquences, pile, qualité, clavier ; retrait des valeurs par défaut | rendu identique |
| J5 | Textes : clés, `fr.json` complet, deuxième langue, choix de la langue, installeur, **journal traduit** | `test_ui_messages`, `test_ui_journal`, vérification à l'œil |
| J6 | Développement : `--ui-source`, Ctrl+R, `--ui-watch`, bandeau d'erreur | `test_ui_reload`, vérification à l'œil |
| J7 | Livraison : installation, setup, Debian, `publish_windows.ps1` (sans `-Publish`), **signature officielle** : l'auteur produit sa paire avec `cdpack keygen` et commite la clé publique | `test_ui_pack_install`, setup signé essayé par l'auteur |
| J8 | `test_no_hardcoded_ui`, nettoyage (outils d'export retirés ou isolés), `ui/LISEZMOI.md`, `README_BUILD.md`, traçabilité (`docs/traceability.md`, `tools/gen_traceability.py`) | auteur |

## 16. Questions, hypothèses et risques

### 16.1 Hypothèses (confirmées le 4 décembre 2026)

| # | Hypothèse confirmée | Variante écartée |
|---|---|---|
| H1 | Langues livrées : **français** (référence) et **anglais** | autre liste ; le mécanisme ne change pas |
| H2 | Le brossage concentrique des boutons et les effets (matcap, ombre, halo) deviennent des **images exportées une fois** du calcul actuel, pour un rendu identique | les garder calculés avec réglages JSON (moins conforme à D2) |
| H3 | Icônes en PNG 256 × 256, niveaux de gris + alpha, comme le rendu actuel des atlas | SVG (exige une bibliothèque de rendu SVG) |
| H4 | La langue se choisit à l'installation (NSIS, debconf) et par option ; changement au lancement suivant | changement à chaud dans l'interface (nouvelle commande, donc du code) |
| H5 | Les commandes de la télécommande Bluetooth de `ressources.json` ne sont pas de l'interface et restent lues par le moteur dans `web/assets` | les déplacer dans un fichier de configuration du moteur, hors pack |
| H6 | Le setup garde sa propre liste de finitions proposées à l'installation | lire la liste dans le pack au moment du setup (plus complexe en NSIS) |
| H7 | Pack invalide : arrêt, **sans** repli vers l'interface web 2D | repli web 2D, qui ne dépend pas du pack |
| H8 | Budget de démarrage : +150 ms | autre budget |
| H9 | Les textures de métal restent aussi copiées dans `web/assets/textures` pour le web 2D (doublon accepté) | le web lit les textures ailleurs (modification du web, hors périmètre) |

### 16.2 Questions tranchées (4 décembre 2026)

1. Version du pack : **celle du programme** → D8, §7.2, EF-LOAD-05.
2. Messages du journal : **traduits** → D9, EF-TXT-07.
3. Signature du pack : **oui** → D10, §10.5.

### 16.3 Risques

| Risque | Parade |
|---|---|
| Écarts de rendu dus à la conversion texture calculée → PNG (arrondis, sRGB) | export en PNG 8 bits sans perte, même espace couleur ; `test_ui_textures` compare au calcul d'origine ; références de rendu comme juge |
| Oubli de valeurs en dur dispersées dans le dessin | inventaire J0, ENF-HARD-01, revue par appareil |
| Schéma et code divergent (commandes, types) | énumérations exportées du code (EF-JSON-10) |
| Dossier `ui/` et `web/assets/` divergent | `web/assets` produit **uniquement** depuis `ui/` (EF-PCK-09) |
| Rechargement à chaud qui fuit de la mémoire graphique | génération du service (EF-LOAD-01) ; libération des textures et maillages de l'ancienne génération, vérifiée par `test_ui_reload` (compteur de mémoire GPU déjà affiché par `test_gles_render`) |
| Budget d'appels de dessin dépassé par un JSON | `test_gles_render` garde la limite ; `qualite.json` sert à désactiver les effets en qualité basse |
| Taille du setup | PNG stockés sans recompression, mais pas en double dans le pack ; ENF-PERF-03 |
| Clé privée officielle perdue ou divulguée | sauvegarde par l'auteur hors du dépôt ; en cas de perte ou de fuite : nouvelle paire, nouvelle clé publique, nouvelle version du programme (les anciens programmes n'acceptent plus de nouveau pack, ce qui est voulu) |
| Journal illisible pour le développeur dans une autre langue | `--lang fr` ou `CDPLAT_IN3D_LANG=fr` pour relire un journal ; les valeurs techniques restent brutes (EF-TXT-07) |

### 16.4 Décisions du jalon J0 (4 décembre 2026)

Le rapport J0 (`docs/Rapport J0 — Inventaire de l'interface en dur.md`) a posé huit questions ; les recommandations ont été **acceptées**.

| # | Sujet | Décision | Exigence |
|---|---|---|---|
| Q1 | Noms de pays | dans le périmètre, clés `pays.<code>` | §3.1, EF-TXT-08 |
| Q2 | Contrôleur partagé avec le web | interface `MessageSource` ; copie des messages dans `web/assets/messages/` | EF-TXT-09, EF-PCK-09 |
| Q3 | Durées d'affichage des contrôleurs | dans le pack ; durées de comportement dans le code | EF-FRT-02, EF-FRT-04 |
| Q4 | Molette du tuner | départ et balayage dans le pack ; zone morte et encoche dans le code | EF-FRT-02, EF-FRT-04 |
| Q5 | Fond d'afficheur, rainure du curseur, formes des touches | une valeur par appareil, reprise telle quelle | EF-SCN-05 |
| Q6 | Noms d'états de séquence | restent dans le code | EF-FRT-02 |
| Q7 | Images exportées | taille maximale, réduction au chargement, trois niveaux de qualité vérifiés | EF-TEX-07 |
| Q8 | Raccourcis clavier | par appareil puis par contexte | EF-DIV-02 |

## 17. Consignes de travail pour l'agent

- **Lire avant d'écrire** : pour chaque fichier modifié, lire le code existant et suivre ses habitudes (nommage, commentaires en français, gestion d'erreur sans exception, `cdp::pathFromUtf8`).
- **Non-régression d'abord** : une étape qui change une image de référence est **arrêtée** et expliquée à l'auteur, pas corrigée par `--update`.
- **Pas d'abstraction gratuite** : le service de ressources sert les trois appareils ; ne pas construire de moteur de thèmes générique (D7).
- **Build** : préréglage `windows-msvc-release` ; en cas de doute sur un en-tête produit qui ne déclenche pas de recompilation, toucher le `.cpp` concerné.
- **Tests** hors ligne (ENF-TEST-01), `ctest -j4` complet à chaque jalon.
- **Clé privée officielle** : ne jamais la demander, la lire, la copier ni l'écrire ; tout le travail se fait avec la clé de développement, l'auteur fait la signature officielle (J7).
- **Commits** : seulement à la fin d'un jalon validé, message en français citant les identifiants ; ne pas publier de release sans demande de l'auteur.
- **Questions** : toute contradiction avec ce document, toute hypothèse §16.1 qui bloque, toute valeur dont la place est douteuse (EF-FRT-03) est posée à l'auteur avant d'avancer.

## Annexe A. Exemple : touche muet du lecteur USB, avant et après

Avant (`usb/ressources/usb.json`, incorporé au programme) :

```json
{ "id": "muet", "type": "touche", "rect": [586, 470, 104, 80], "commande": "mute", "icone": "speaker" }
```

et, dans `usb_scene.cpp` : hauteur `kKeyHeight = 12`, course `kTravel = 6`, pictogramme `0.62f`, icône `speaker_off` codée en dur quand le son est coupé.

Après (`ui/appareils/usb/standard.json`, lu depuis le pack) :

```json
{ "id": "muet", "type": "touche", "rect": [586, 470, 104, 80], "commande": "mute",
  "icone": "speaker", "icone_active": "speaker_off" }
```

et, dans `ui/appareils/usb/scene.json` :

```json
"touche": { "hauteur": 12, "course": 6, "rayon_angle": 9, "biseau": 2.5,
            "pictogramme": { "facteur": 0.62 } }
```

## Annexe B. Exemple de messages

`ui/messages/fr.json` :

```json
{
  "_commentaire": "Textes de l'interface 3D. Clés : <appareil|commun>.<zone>.<sens>. {nom} : valeur insérée par le programme.",
  "commun.volume": "VOLUME",
  "cd.fenetre.bluetooth.chargement": "Veuillez patienter - Recherche des peripheriques Bluetooth",
  "tuner.afficheur.echec_bluetooth": "ÉCHEC CONNEXION BLUETOOTH",
  "usb.afficheur.pistes.plusieurs": "{n} PISTES"
}
```

`ui/messages/en.json` :

```json
{
  "commun.volume": "VOLUME",
  "cd.fenetre.bluetooth.chargement": "Please wait - Searching for Bluetooth devices",
  "tuner.afficheur.echec_bluetooth": "BLUETOOTH CONNECTION FAILED",
  "usb.afficheur.pistes.plusieurs": "{n} TRACKS"
}
```

## Annexe C. Scénarios « sans recompiler » (test `test_ui_no_recompile`)

Chaque scénario part d'une copie de `ui/`. On applique la modification, on emballe avec `cdpack build` et on lance le rendu de test **avec le même exécutable**. Le rendu doit changer comme prévu et seulement ainsi.

1. Déplacer la touche Power du tuner de 20 unités vers la droite.
2. Changer la couleur du voyant de la touche Power du CD en `#FF0000`.
3. Remplacer `metal_brosse_champagne_2048.png` par une image unie.
4. Changer le texte de `commun.volume` en « VOL. ».
5. Multiplier par 4 la durée d'appui des touches de l'USB (rendu à mi-appui différent).
6. Ajouter au lecteur USB une seconde touche `mute` à un emplacement libre : elle s'affiche et coupe le son quand on clique dessus.
7. Ajouter une icône `etoile.png` et l'affecter à une touche existante.
8. Ajouter une finition `bronze` (couleurs + texture) et la choisir par `--finish bronze`.
9. Passer la langue en anglais par `--lang en`.
