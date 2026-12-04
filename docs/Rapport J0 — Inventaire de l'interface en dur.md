# Rapport J0 — Relevé de l'état et inventaire de l'interface en dur

4 décembre 2026 · jalon J0 du cahier des charges « Interface définie en JSON et pack binaire » (v1.1) · code relevé : commit `349e457`, branche `feature/format-compact`, version 3.3.1

Destinataire : l'auteur, pour validation du jalon J0 avant J1. Annexe générée : [Annexe J0-B — littéraux du code de dessin](Annexe%20J0-B%20—%20littéraux%20du%20code%20de%20dessin.md).

**Aucun code du programme n'a été modifié pour ce jalon.** Seuls deux documents sont ajoutés dans `docs/`.

## 1. Relevé de l'état (T-NR-01)

| Élément | Résultat |
|---|---|
| Arbre de travail | propre au départ (`git status` vide) |
| Build | `build/windows-msvc-release` (préréglage `windows-msvc-release`), à jour |
| Tests | `ctest -j4` : **77 sur 77 réussis**, 40 s |
| Variables d'isolation | `CDPLAT_IN3D_STATE_DIR` (dossier temporaire), `CDPLAT_IN3D_RADIO_SERVER=http://127.0.0.1:9` : aucun appel réseau réel |
| Références de rendu (la « vérité » de la migration) | **118 PNG** dans `tests/references/` : `3d` 18, `chaine` 8, `chaine3` 14, `compact` 38, `radio` 21, `usb` 19 |
| Tests de rendu qui les consomment | `test_gles_render`, `test_compact_render`, `test_radio_render`, `test_radio_compact_render`, `test_usb_render`, `test_usb_compact_render`, `test_stack_render`, `test_stack3_render`, `test_stack_compact` |
| Tests de mise en page concernés | `test_compact_layout`, `test_radio_layout`, `test_radio_compact_layout`, `test_usb_compact_layout`, `test_usb_messages`, `test_gles_plugin`, `test_player_sequence`, `test_stack_sequence` |
| Tests du web 2D à garder inchangés (T-NR-03) | `test_usb_web`, `test_radio_web` |

La liste ci-dessus est la base de comparaison des jalons suivants.

## 2. Méthode et limites du relevé

Le périmètre relevé est celui du §3.1 du cahier : 109 fichiers C++ (20 565 lignes) dans `plugins/player_champagne_gles`, `plugins/radio_gles`, `plugins/usb_gles`, `plugins/common/gles_core`, `plugins/host_gles`, `plugins/common/host`, `radio/surface`, `radio/ui`, `usb/surface`, `usb/ui`, `usb/messages`, et les fichiers partagés `plugins/player_champagne_web/ui_controller.*` et `layout_model.*`.

Le relevé est fait par script (littéraux de chaîne, `constexpr`, initialiseurs de structures, constructions de couleurs, littéraux décimaux des fichiers de dessin) puis **lu à la main** pour les textes, les constantes et les structures de configuration. Limites connues :

- **Entiers de dessin non détectés par script** : tailles de police (`12`, `15`), décalages en pixels (`r.x + 12`), nombres de segments. Ils sont relevés à la main **au jalon qui traite le fichier** (J3 pour les textures et polices, J4 pour les scènes). Le total ci-dessous est donc un **minimum**.
- **Catégories de l'annexe J0-B déduites de mots du code** : indicatives, à confirmer pendant le jalon qui traite le fichier.
- **Chaînes de caractères** : le script ignore les chaînes qui ressemblent à des identifiants (noms d'uniformes de shader, clés JSON).

## 3. Synthèse chiffrée

| Catégorie | Quantité relevée | Où | Destination dans `ui/` | Jalon |
|---|---:|---|---|---|
| Mises en page déjà en JSON | 6 fichiers | `ressources*.json`, `webradio*.json`, `usb*.json` | `appareils/*/standard.json`, `compact.json` | J2 |
| Mises en page **incorporées** à la compilation | 4 fichiers + 1 de messages | `radio_embedded.h`, `radio_compact_embedded.h`, `usb_embedded.h`, `usb_compact_embedded.h`, `usb_messages_embedded.h` | idem | J2 |
| Valeurs par défaut de structures de configuration (membres initialisés) | **478** dont ~150 d'apparence | 46 fichiers `.h` (§5) | `appareils/*/scene.json`, `commun/*.json` | J4 |
| `constexpr` d'apparence ou de durée visible | **64** sur 144 | scènes, géométrie, popups, contrôleurs (§6) | `scene.json` | J4 |
| `constexpr` à garder dans le code | **80** | seuils techniques, π, formats, budgets (§6) | reste dans le code | — |
| Littéraux décimaux non triviaux dans le dessin | **891** sur **555 lignes** | 17 fichiers (annexe J0-B) | `scene.json` | J4 |
| Couleurs construites en valeurs littérales | **53 constructions** | 6 fichiers (§7) | `scene.json`, `finitions.json` | J4 |
| Textes visibles en dur | **≈ 80 chaînes distinctes** (hors noms de touches du clavier et noms d'uniformes de shader) | contrôleurs, scènes, popups (§8) | `messages/fr.json`, `en.json` | J5 |
| Messages de journal et d'erreur en dur | **≈ 55** | hôte, appareils, mises en page, finitions (§9) | `messages/*.json` (`journal.*`) | J5 |
| Textures calculées | 5 familles (§10) | `texgen.cpp`, `painter.cpp`, `scene.cpp` | `images/` | J3 |
| Atlas d'icônes dessinés par le code | 3 atlas (11 icônes du CD relevées ; USB et tuner à relever au J3) | `texgen.cpp` | `images/icones/` | J3 |
| Polices | 2 (DejaVu Sans Mono, matrice 5×7) | `embedded.h`, `core/font5x7.h` | `polices/` | J3 |

## 4. Mises en page déjà en JSON : état et écarts

| Fichier | Lu par | Constat |
|---|---|---|
| `plugins/player_champagne/ressources/ressources.json` (standard) | `scene_config.cpp`, à l'exécution, via `web/assets/` | **Aucune section `scene3d`** : pour le lecteur de CD standard, la forme des touches, les animations, la façade et le tiroir viennent **uniquement des valeurs par défaut de `scene_config.h`**. Ces valeurs sont donc aujourd'hui la seule source de vérité du standard. |
| `ressources_compact.json` | idem | Section `scene3d` partielle : `format`, `facade.drawer`, `ir_popup`, `tray` (4 champs), `button_defaults` (6 champs). Tout le reste vient du code. |
| `webradio.json`, `webradio_compact.json` | `radio_layout.cpp`, **incorporés** | Trois façades par fichier. Contient positions, couleurs d'accent, légendes, textes gravés (« VOLUME », « STATION », « USB », « CD »…). |
| `usb.json`, `usb_compact.json` | `usb_layout.cpp`, **incorporés** | Contient positions, `curseur_volume`, éléments, textes gravés (« USB · DIGITAL AUDIO »). |
| `usb_messages_fr.json` | `messages.cpp`, **incorporé** | 58 clés ; seul appareil déjà à clés de messages. |
| `messages_decodeurs.json` | tuner (3D) et web | **Partagé avec le web 2D** (lu par `web_host.cpp:84` et `gles_host.cpp:246`). |
| `ressources.json` (bloc `remote_control`, `bluetooth`) | `core/player_engine.cpp:736` | Commandes de télécommande : **moteur**, pas interface (H5 confirmée). |

Constat structurant : **le lecteur de CD standard n'a aucune configuration de scène en JSON**. Le J2 devra créer `appareils/cd/scene.json` à partir des défauts du code, pas seulement déplacer un fichier.

## 5. Valeurs par défaut des structures de configuration

Total : **478 membres initialisés** (`float x{…}`, `int n{…}`, `bool b{…}`) dans 46 fichiers `.h`, dont une partie de **logique** (états, compteurs, indicateurs) qui reste dans le code. Les fichiers qui portent de l'**apparence** :

| Fichier | Membres d'apparence | Contenu (exemples) | Destination |
|---|---:|---|---|
| `plugins/player_champagne_gles/core/scene_config.h` | ~35 | `MaterialConfig` (`brushStrength 0.6`, `roughness 0.35`), `FacadeConfig` (`thickness 18`, `cornerRadius 14`, `bevel 3`, `drawer {142,49,758,104}`, `screws`), `ButtonShape` (`height 14`, `travel 8`, `cornerRadius 10`, `bevel 2`, `wellDepth 6`, `margin 3`), `AnimationConfig` (16 durées : `pressMs 70`… `lcdFadeMs 120`), `finishTile 1024`, curseur (`knobWidth 40`, `knobHeight 16`), `equalizerColumns 14`, `equalizerRows 12`, `btZoom` | `appareils/cd/scene.json` |
| `plugins/player_champagne_gles/core/cd_tray_config.h` | 22 | `discMm 120`, `holeMm 15`, `smallDiscMm 80`, `spindleMm 15`, `laserSlotMm 5`, jeu, hauteurs, durées du chariot | `appareils/cd/scene.json` (section `tiroir`) |
| `plugins/common/gles_core/camera_config.h` | 7 | `fovDeg 20`, `pitchDeg 4`, parallaxe 3° / 2°, repos 20 s / 1,5° | `commun/camera.json` |
| `plugins/common/gles_core/sequence_config.h` | 13 | durées et angles des séquences | `commun/sequences.json` |
| `plugins/common/gles_core/player_sequence.h` | 12 | état et pose de séquence (en partie logique) | `commun/sequences.json` (durées) |
| `plugins/common/gles_core/stack.h`, `types.h` | 9 | pas de pile, pause, marges, pieds (`kFootHeight 40`, `kPileMargin 30`), `kStackPauseMs 600` | `commun/pile.json` |
| `plugins/common/gles_core/painter.h` | ~4 | réglages de matière par défaut (`roughness 0.30`, `sheen 0.45`, `concentric`, `finishTile 1024`) | `commun/finitions.json`, `scene.json` |
| `plugins/common/gles_core/blocks.h`, `gfx.h` | 0 | décalages de blocs calculés, compteurs de dessin : **logique** | reste dans le code |
| `usb/surface/key_sequence.h` | ~30 sur 34 | séquence d'insertion de la clé : dimensions en mm, durées, angles (`kUnitsPerMm`) | `appareils/usb/scene.json` (section `sequence_cle`) |
| `radio/surface/radio_layout.h`, `usb/surface/usb_layout.h` | ~15 | valeurs de repli de mise en page (`size 12`, `height 14`, `margin 24/26`, `columns`, `rows`, `knobWidth 40`) | JSON (mises en page) |
| `radio/surface/radio_interaction.h` | 5 | zone morte, angles du bouton rotatif (`kStartDeg 4`, `kNotchDeg 15`, `kVolumeSweepDeg 270`) | **à classer** : géométrie de la molette = apparence **et** comportement (§12, Q4) |
| `radio/ui/vu_ballistics.h` | 6 | balistique de l'aiguille (amortissement `0.8127`, pulsation `13.51`, -20 à +3 dB) | `appareils/tuner/scene.json` (section `vu_metre`) |
| `radio/surface/vu_scale.h` | 1 | amplitude de l'aiguille 96° | idem |

Les autres fichiers (`*_view.h`, `view_state.h`, `*_controller.h`, `animator.h`, `interaction.h`) portent de la **logique** : états, indicateurs, compteurs. Ils restent dans le code.

## 6. `constexpr` : ce qui part, ce qui reste

### 6.1 Part dans le pack (64)

| Fichier | Constantes |
|---|---|
| `radio_scene.cpp:49-61` | `kThickness 18`, `kCorner 14`, `kLcdDepth 8`, `kLogoDepth 10`, `kVuDepth 6`, `kKeyHeight 12`, `kMemoryHeight 7`, `kPlaqueHeight 6`, `kTravel 6`, `kLogoFadeMs 300`, `kScrollPauseMs 1500`, `kScrollSpeed 40`, `kEqualizerFall 40` |
| `usb_scene.cpp:35-47` | `kThickness 18`, `kCorner 14`, `kLcdDepth 8`, `kCoverDepth 6`, `kKeyHeight 12`, `kModeHeight 5`, `kTravel 6`, `kPlateHeight 6`, `kScrollPauseMs 1500`, `kScrollSpeed 40`, `kSpectrumFall 40`, `kBlinkLedMs 250`, `kCoverFadeMs 300` |
| `scene.cpp:20-21` | `kTickMs 1000/60`, `kBrushTile 512` (aussi dans `painter.cpp:17`) |
| `facade.h:20-22` | `kLcdDepth 8`, `kCoverDepth 10`, `kDrawerDepth 7` |
| `popup_layout.h:14-16`, `radio_popup.h:15,17` | `kPopupZ 60`, `kPopupDepth 12`, `kPopupKeyHeight 8`, `kCountryLines 9` |
| `geometry.cpp:219-222` | `kFootWidth 100`, `kFootInset 80`, `kFootLength 70`, `kFootSetback 24` |
| `cd_tray.cpp:164` | `kLift 0.4` |
| `animator.cpp:11` | `kRingDelayMs 250` |
| `usb_interaction.h:20-23` | hauteurs de zones de pointage `kKey 12`, `kModeKey 5`, `kSlider 9`, `kMute 5` (doivent suivre les hauteurs de touches : **une seule source** après migration) |
| `radio_interaction.cpp:15` | `kLineHeight 41.5` (ligne du popup) |
| `types.h:52-53`, `stack.h:19,23` | `kPileMargin 30`, `kFootHeight 40`, `kStackStep`, `kStackPauseMs 600` |
| Durées d'**affichage** des contrôleurs (à confirmer, Q3) | `kMessageDuration 3000`, `kBtBlinkInterval 450` (CD) ; `kMessage 2000`, `kRecordLed 1000`, `kSplash 1500` (tuner) ; `kVolumeShown 2000`, `kErrorShown 4000`, `kTypedKeep 1500` (USB) |
| Nombres de bandes du spectre | `kSpectrumBands 14`, `kSpectrumRows 12` (USB) ; `equalizerColumns/Rows` (CD) |

### 6.2 Reste dans le code (80)

| Famille | Constantes |
|---|---|
| Mathématiques et limites d'architecture | `kPi` (×8 fichiers), `kTurn`, `kMaxSceneWidth 1920`, `kMaxStackHeight 1080`, `kPileCount 3` |
| Seuils techniques et budgets | `kMaxStartupMedianMs 33`, `kSlowFrameMs 20`, `kWindowMs 1000`, `kSlowWindowsBeforeDowngrade 5`, `kMinFrameMs`, `kDriftFrameMs`, `kStartupFrames 60`, `kScreenshotDelayMs`, `kLogIntervalMs`, `kExitFallback`, `kSourceSide 2048`, `kSide 512`, `kCoverSide`, `kMaxCoverSide` |
| Format d'atlas (disparaît avec les atlas, J3) | `kIconColumns/Rows`, `kUsbIcon*`, `kRadioIcon*` |
| Comportement des contrôleurs | `kLongPress` (3 contrôleurs), `kPowerOffCountdown`, `kPowerOnDetectDelay`, `kBt*Window/Timeout/Guard`, `kTuneDelay`, `kSaveDelay`, `kResume*`, `kIndexRefresh`, `kIdleReturn`, `kNavWindow`, `kVolumeStep`, `kFastNotches`, `kFastStep`, `kNotchDegrees`, `kIr*` (états de l'apprentissage), `kSpectrumInterval` |
| Pointage | `kGrooveStep`, `kWheelStep`, `kSliderZ`, `kDragStart`, `kDeadZone` |
| Rendu technique | `kEdge`, `kSeed` |

## 7. Couleurs en dur

**53 constructions de couleur** à valeurs littérales (liste ligne par ligne en fin d'annexe J0-B) :

| Fichier | Nb | Nature |
|---|---:|---|
| `player_champagne_gles/render/scene.cpp` | 19 | tiroir (`rgba(6,6,6)`), cadre de pochette (`rgba(7,7,9)`), liseré du curseur et rainure (`0.047/0.118…`), bord de la fente (`0.86,0.84,0.78`), fenêtres PIN et apprentissage IR (`rgba(36,36,36)`, `rgba(220,90,25,0.86)`), ombre haute du bandeau (`rgba(0,0,0)`) |
| `radio_gles/render/radio_scene.cpp` | 16 | fond d'afficheur (`0.028 + 0.012/0.013/0.016`), voyant d'enregistrement (`1.0,0.22,0.16` / `0.42,0.10,0.08`), VU-mètre (rouge `0.95,0.20,0.14`, ambre `0.98,0.68,0.05`, vert `0.16,0.74,0.30`, éteint `0.48,0.49,0.52`), cadran (`26,22,18`), aiguille |
| `usb_gles/render/usb_scene.cpp` | 11 | fond d'afficheur (mêmes valeurs que le tuner), connecteur USB (`196,196,202`, `120,120,128`, `214,178,84`…), rainure du curseur (`12,12,15`, `30,30,35`), afficheur (`14,14,17` / `8,8,8`) |
| `radio_gles/core/radio_gauge.cpp` | 4 | encres du cadran à aiguille (`34,28,20`, `192,48,32`, `206,188,146`, `255,250,232`) |
| `gles_core/surface.cpp` | 2 | pictogramme de liaison (`60,255,60`) |
| `gles_core/feet.cpp` | 1 | couleur des pieds (`0.11,0.11,0.12`) |
| `FinishStyle` (`finish.cpp`) | par finition | base, reflets, encre, voyant éteint : **dans le code** (EF-FIN-01) |

Constat : le **fond d'afficheur** et la **rainure du curseur** sont dupliqués dans trois scènes avec des valeurs légèrement différentes (rainure CD `0.047/0.118`, USB `12/30` sur 255). Le J4 les factorisera dans `commun/` ou les gardera par appareil selon le rendu : **décision à prendre**, voir Q5.

## 8. Textes visibles en dur

Clés proposées au format de l'EF-TXT-02. « Clavier » = noms de touches `KeyboardEvent.key` : conversion technique, pas un texte visible (§11).

### 8.1 Lecteur de CD (`ui_controller.cpp`, `scene.cpp`, `popup_layout.cpp`, `cd_appliance.cpp`)

| Texte actuel | Clé proposée | Où |
|---|---|---|
| `CD PLAYER`, `READY` | `cd.afficheur.titre`, `cd.afficheur.pret` | `ui_controller.cpp:359`, `ui_controller.h:185`, `scene.cpp:1000`, `cd_appliance.cpp:216` (4 doublons) |
| `MUET`, `VOLUME ` + valeur | `commun.afficheur.muet`, `commun.afficheur.volume` | `ui_controller.cpp:48` |
| `NO DISC`, `ACCES CD REFUSE`, `SESSION A DISTANCE`, `REFUSE PAR LE SYSTEME`, `CD ILLISIBLE`, `VERIFIEZ LE DISQUE` | `cd.erreur.*` | `ui_controller.cpp:705-726` |
| `RECHERCHE EN COURS...`, `SERVEUR LENT, PATIENTEZ...`, `DISQUE INCONNU`, `RECHERCHE REFUSEE`, `UNKNOWN ARTIST`, `UNKNOWN ALBUM`, `Track `, ` pistes - ` | `cd.afficheur.recherche.*`, `cd.piste.*` | `ui_controller.cpp:825-847` |
| `BLUETOOTH INDISPONIBLE`, `ECHEC CONNEXION BLUETOOTH`, `IR INDISPONIBLE` | `cd.bluetooth.indisponible`, `cd.bluetooth.echec`, `cd.ir.indisponible` | `ui_controller.cpp:256, 766, 807` |
| Apprentissage IR : `APPUYEZ SUR UNE TOUCHE`, `COMMANDE : INCONNUE`, `CONFIRMER L APPRENTISSAGE ?`, `APPRENTISSAGE TERMINE`, `APPUYEZ SUR : `, `COMMANDE : `, `ETAPE `, `CHOISISSEZ VALIDER OU ANNULER`, `APPUYEZ SUR LA COMMANDE DEMANDEE` | `cd.ir.*` | `ui_controller.cpp:880-934` |
| 9 noms de commandes IR : `Lecture / Pause`, `Stop`, `Suivant`, `Precedent`, `Ejecter`, `Volume +`, `Volume -`, `Muet`, `Marche / Arret` | `cd.ir.commande.*` | `ui_controller.cpp:20-22` |
| `EFF`, `OK`, `VALIDER` (touches du clavier de code PIN) | `cd.fenetre.pin.effacer`, `.ok`, `.valider` | `popup_layout.cpp:36,55`, `ui_controller.cpp:611,615` |
| `Veuillez patienter - Recherche des peripheriques Bluetooth` | `cd.fenetre.bluetooth.chargement` | `scene.cpp:23` |
| `Code Bluetooth (6 chiffres)`, `LEARN RC` | `cd.fenetre.pin.titre`, `cd.fenetre.ir.titre` | `scene.cpp:916, 944` |
| Gravure du tiroir `COMPACT` / `disc` | **non traduisible** (marque) : `"traduire": false` dans le JSON | `scene.cpp:511` |
| Légendes `USB`, `TUNER` des touches de bascule | `commun.appareil.usb`, `.tuner` | `scene.cpp:528` |
| `VOLUME` (nouvelle inscription) | `commun.volume` | `scene.cpp:644` |

### 8.2 Tuner (`radio_ui_controller.cpp`, `radio_view.cpp`, `lcd_content.cpp`, `radio_scene.cpp`, `radio_gauge.cpp`)

| Texte actuel | Clé proposée | Où |
|---|---|---|
| `INTERNET RADIO` (×2), `CHARGEMENT...`, `HORS LIGNE`, `AUCUNE STATION`, ` VIDE`, `VOLUME `, ` kbps`, ` kHz` | `tuner.afficheur.*`, `commun.unite.kbps`, `.khz` | `radio_ui_controller.cpp:76-78, 609-866` |
| `BLUETOOTH`, `BLUETOOTH INDISPONIBLE`, `ÉCHEC CONNEXION BLUETOOTH` | `tuner.bluetooth.*` | `radio_ui_controller.cpp:193, 689, 707` |
| `WI-FI`, ` BARRES`, `CLASS`/`CLASS.` | `tuner.reseau.wifi`, `.barres`, `tuner.vu.classe` | `lcd_content.cpp:63-73` |
| `PAYS` (titre de la fenêtre), `CHARGEMENT...`, `OK`, `TAMPON` | `tuner.fenetre.pays.titre`, `.chargement`, `commun.ok`, `tuner.afficheur.tampon` | `radio_scene.cpp:459, 978, 1038` |
| `VU` (échelle de l'aiguille) | `tuner.vu.legende` | `radio_gauge.cpp:107` |
| Code pays par défaut `FR` | donnée de réglage, pas un texte : reste | `radio_ui_controller.h:45` |
| Noms de pays, de formats et de liaisons | **à relever** : `radio/countries_fr.cpp` (hors périmètre de ce relevé, **à ajouter** : voir Q1) | |

### 8.3 Lecteur USB

Le lecteur USB est le plus avancé : ses textes passent déjà par 58 clés (`usb_messages_fr.json`). Reste à migrer :

| Texte actuel | Clé proposée | Où |
|---|---|---|
| `OFF` | `usb.afficheur.arret` | `usb_lcd.cpp:129` |
| Textes gravés des JSON (`USB · DIGITAL AUDIO`, `ALEA`, `REP.`, `NAVIG.`…) | `usb.gravure.*` | `usb.json`, `usb_compact.json` |
| Libellés de touches (`TUNER`, `CD`, `SOURCE`) | `commun.appareil.*` | `usb.json` |

### 8.4 Plus largement

- **Textes gravés dans les JSON de mise en page** (tuner, USB, CD) : `texte` littéral à remplacer par `@clé` (EF-JSON-04), sauf marques.
- **Textes de tests** : `view.lcdTop = "CD PLAYER"` (`scene.cpp:1000`) : texte de rendu de démonstration, à rendre par une clé.
- **Noms d'états de séquence** (`Idle`, `Recul`, `Ouverture`, `DeposeCD`, `Fermeture`, `Retour`) : `player_sequence.cpp:14-19`, servent de noms de **journal et de test**, pas d'affichage : restent dans le code, hors liste blanche au cas par cas (Q6).

## 9. Messages de journal et d'erreur en dur (D9)

**≈ 55 appels** de journal ou d'erreur dans le périmètre :

| Fichier | Nb | Nature |
|---|---:|---|
| `plugins/host_gles/gles_host.cpp` | 25 | `report(…)` (préfixe `[GLES]`), `runtime_log::warningf` : pieds, tuner, USB indisponibles, rendu logiciel, rendu trop lent, contexte perdu, capture impossible, statistiques de performance |
| `plugins/player_champagne_gles/cd_appliance.cpp` | 9 | affichage, statistiques (`%d appels  %d sommets  %.1f Mo`) |
| `usb/surface/usb_layout.cpp`, `radio/surface/radio_layout.cpp` | 5 + 5 | erreurs de lecture des mises en page (`… + key + …`) |
| `plugins/radio_gles/radio_appliance.cpp` | 3 | statistiques |
| `usb/messages/messages.cpp` | 2 | clé inconnue |
| `plugins/common/gles_core/finish.cpp` | 2 | `texture illisible : …` |
| `usb_appliance.cpp`, `gl_window.cpp`, `scene_config.cpp`, `scene.cpp` | 1 chacun | `SDL : …`, erreurs d'analyse |
| `gles_core/gfx.cpp` | 2 | `vertex shader : `, `édition de liens : ` (erreurs de compilation GLSL) |

Particularité : une partie de ces messages est **construite par concaténation** (`"texture illisible : " + chemin`). Ils devront passer en `journal.finition.texture_illisible` avec paramètre `{chemin}` (EF-TXT-07). Les messages de **démarrage et d'échec d'ouverture du pack** restent dans le code, comme prévu.

## 10. Textures, icônes, polices

### 10.1 Textures calculées (`texgen.cpp`, `painter.cpp`, `scene.cpp`)

| Texture | Calcul actuel | Utilisée par | Décision du cahier | Jalon |
|---|---|---|---|---|
| Métal brossé de la façade (3 finitions) | **Déjà des images** `resources/images/metal_brosse_*_2048.png` + `_rugosite` + `_normales` | `finish.cpp` | rester images, passer dans le pack | J3 |
| Brossage des **touches** (`brush`, horizontal) | `brushedMetal(size, false, kSeed)` | `painter.cpp:104`, `scene.cpp:292` | image exportée (H2) | J3 |
| Brossage **concentrique** (`brushRound`) | `brushedMetal(min(size,512), true, kSeed+11)` | `painter.cpp:105`, `scene.cpp:293` | image exportée (H2) | J3 |
| `matcap(256)` | calcul | `painter.cpp:107`, `scene.cpp:294` | image exportée (H2) | J3 |
| Ombre et halo (`blurred(false/true)`) | calcul | `painter.cpp:112-113` | images exportées (H2) | J3 |
| Occlusion de façade (`facadeOcclusion`) | calcul **à partir des ouvertures** | `scene.cpp:298` | **reste calculée** (EF-TEX-03), réglages en JSON | J3/J4 |

Constat : `brushedMetal` est appelé par **deux endroits** (`Painter` et `scene.cpp`) avec des tailles dépendant de la qualité (`brushSize`, `min(brushSize,512)`). L'image exportée devra être fournie **à la taille maximale** et réduite au chargement, comme `loadFinishTextures` le fait pour les finitions ; sinon le rendu des niveaux de qualité basse et moyenne changerait. Le rendu au pixel près des **trois niveaux** de qualité est donc à vérifier (Q7).

### 10.2 Icônes

Trois atlas dessinés par le code, de 4 colonnes × 3 lignes :

| Atlas | Fonction | Icônes (noms actuels) |
|---|---|---|
| `iconAtlas` / `iconIndex` | CD | `play`, `stop`, `previous`, `next`, `eject`, `power`, `bluetooth`, `tuner`, `usb`, `speaker`, `speaker_off` |
| `usbIconAtlas` / `usbIconIndex` | USB | à relever exhaustivement au J3 (noms fournis par `usbIconIndex`) |
| `radioIconAtlas` / `radioIconIndex` | tuner | à relever exhaustivement au J3 (`radioIconIndex`) |

`texgen.cpp` fait 458 lignes, dont environ 300 littéraux décimaux : **c'est l'ensemble du dessin des icônes**. Le cahier demande de l'exporter en PNG (EF-ICO-03), pas de le migrer en JSON.

### 10.3 Polices

| Police | Source actuelle | Cible |
|---|---|---|
| DejaVu Sans Mono (texte des gravures, fenêtres) | `third_party/dejavu/DejaVuSansMono.ttf`, incorporée par `cmake/gles_ui.cmake:69-74` (`embedded::kPopupFont`) | `polices/DejaVuSansMono.ttf` |
| Matrice 5×7 des afficheurs | `core/font5x7.h` (tableau C++), converti en `web/font5x7.js` | `polices/matrice_5x7.json`, le web en est dérivé |

## 11. Clavier, commandes et liaisons

- **Raccourcis clavier en dur** : `ui_controller.cpp:395-438` (CD, 5 lignes), `radio_ui_controller.cpp:441-475` (tuner, 12 lignes), `usb_controller.cpp:493-603` (USB, 30 lignes de comparaison avec `Escape`, `MediaPlayPause`, `MediaTrackNext`, `ArrowLeft`…). Ils sont **différents selon l'état** (écran de navigation, saisie, source…). L'EF-DIV-02 les fait passer dans `commun/clavier.json`, **par appareil et par contexte** : ce découpage par contexte n'est pas encore dans le cahier (Q8).
- **Commandes** : `kCommands` du tuner (`radio_ui_controller.cpp:19`) est explicite ; le CD et l'USB reconnaissent leurs commandes par des `if` / `switch` dispersés. L'EF-LIA-01 demande une **table explicite par appareil** : à créer pour le CD et l'USB au J2.
- **`keymap.cpp`** : table SDL → nom de touche, **technique**, reste dans le code.

## 12. Écarts avec le cahier et questions

**Écarts constatés** (le code réel diffère de ce que le cahier suppose) :

1. **Contrôleur du CD partagé avec le web** : `plugins/player_champagne_web/ui_controller.*` (textes visibles, commandes) est compilé pour la 3D **et** pour le web 2D. Externaliser ses textes en clés oblige le web à fournir le service de messages au contrôleur. Le cahier met le web hors périmètre et dit qu'il ne lit pas le pack.
2. **CD standard sans section `scene3d`** (§4) : tout vient du code.
3. **Constantes de scène dupliquées** entre tuner et USB (`kThickness`, `kCorner`, `kLcdDepth`, `kKeyHeight`, `kTravel`, `kPlateHeight`, `kScrollSpeed`…) et **un troisième jeu** dans `scene_config.h` pour le CD avec des valeurs **différentes** (CD : `ButtonShape.height 14`, `travel 8`, `wellDepth 6` ; tuner et USB : `kKeyHeight 12`, `kTravel 6`).
4. **Hauteurs de pointage dupliquées** : `usb_interaction.h` (`kKey 12`, `kModeKey 5`) doit rester égal aux hauteurs de dessin de `usb_scene.cpp`.

**Questions à trancher avant J1** (une recommandation par question) :

| # | Question | Recommandation |
|---|---|---|
| Q1 | Le fichier `radio/countries_fr.cpp` (noms de pays) est hors des dossiers relevés mais produit des **textes visibles** (liste des pays). L'inclure ? | **Oui** : ajout dans le périmètre §3.1, clés `pays.<code>`, une table par langue |
| Q2 | Contrôleur du CD partagé avec le web (écart 1) : comment fournir les textes ? | Le contrôleur reçoit une **interface `MessageSource`** injectée par l'hôte. L'hôte 3D la branche sur le pack. L'hôte web la branche sur une **copie de `fr.json` livrée dans `web/assets`** (produite par le build, EF-PCK-09). Le JavaScript du web ne change pas |
| Q3 | Durées d'**affichage** des contrôleurs (`kMessageDuration`, `kVolumeShown`, `kErrorShown`, `kSplash`…) : pack ou code ? | **Pack** (EF-FRT-03 : en cas de doute). Les durées de **comportement** (appui long, délai de syntonisation, sauvegarde) restent dans le code |
| Q4 | Géométrie de la molette du tuner (`kStartDeg 4`, `kNotchDeg 15`, `kVolumeSweepDeg 270`) : apparence ou comportement ? | **Pack** pour l'angle de balayage et le départ (ils dessinent le repère), **code** pour la zone morte et le pas d'encoche (ils décident du comportement) |
| Q5 | Fond d'afficheur et rainure du curseur : un jeu commun ou un par appareil ? | **Un par appareil** dans `scene.json`, valeurs reprises telles quelles (rendu identique) ; uniformisation = autre cahier |
| Q6 | Noms d'états de séquence (`Recul`, `Ouverture`…) : texte visible ? | **Non** : identifiants de journal et de test, restent dans le code |
| Q7 | Images exportées (brossage des touches, matcap, ombre, halo) : à quelle taille, pour tenir les trois niveaux de qualité ? | Taille **maximale** actuelle, réduite au chargement comme `loadFinishTextures`. À valider par rendu des trois niveaux au J3 |
| Q8 | Raccourcis clavier : par **appareil et contexte** (navigation, saisie, source, popup) ? | **Oui** : `commun/clavier.json` par appareil, puis par contexte ; précisé dans le cahier avant J4 |

## 13. Suites

Après réponse aux questions Q1 à Q8, mise à jour du cahier (v1.2) puis jalon J1 : service de ressources, `cdpack` (emballage, validation, signature de développement) et tests du pack. Aucun fichier de rendu ni référence n'a été touché pendant J0.
