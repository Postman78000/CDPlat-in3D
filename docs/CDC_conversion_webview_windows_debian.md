# Cahier des charges technico-fonctionnel
## Conversion d'Interface_LCD (Raspbian) vers une UI WebView, compilable sous Windows et Debian

| | |
|---|---|
| Destinataire | Agent de développement (Claude Sonnet 5.5) travaillant dans ce dépôt |
| Version | 1.0 (29/11/2026) |
| Projet source | `Interface_LCD` = racine de ce dépôt (`CDPlat-in/`) |
| Cibles | Debian 13 « trixie » x86_64 et arm64 (Raspberry Pi OS 64 bits), Windows 10/11 x64 |
| Toolchains vérifiées | VM WSL2 Debian 13 (gcc 14.2, cmake 3.31.6, ninja 1.12, cross `aarch64-linux-gnu-g++` 14.2) ; Windows : VS Build Tools 2022 17.14 (MSVC 14.44), CMake + Ninja + vcpkg intégrés à VS, Windows SDK 10.0.26100, runtime WebView2 158 installé |

---

## 0. Règles impératives pour l'agent

1. **Un seul code source, deux plateformes.** Quand Windows et Linux partagent une fonction, une classe ou une logique, **le code reste dans le même fichier** et seules les parties qui diffèrent sont encadrées par des variables de compilation (`#if CDP_OS_WINDOWS … #elif CDP_OS_LINUX … #endif`, `#if CDP_HAS_BLUEZ`, etc.). Un fichier propre à une plateforme n'est autorisé que si la totalité de son contenu est spécifique à cette plateforme et ne partage aucune logique (ex. : un backend legacy framebuffer Linux). Ne jamais dupliquer `foo_win.cpp` / `foo_linux.cpp` pour du code majoritairement commun.
2. **Variables de compilation uniquement via `core/platform.h` + CMake** (§4). Pas de `#ifdef _WIN32` dispersé : tester les macros `CDP_*`.
3. **Le build ARM64 existant doit continuer de passer** à chaque étape (référence actuelle : 0 erreur, 0 warning, §2.3).
4. **Ne pas casser le contrat plugin** (`createPlugin`/`destroyPlugin`, `PlayerEvent`, protocole de commandes par caractère). Les extensions d'interface se font **en ajoutant des méthodes virtuelles en fin de classe**, avec une implémentation par défaut.
5. **Fidélité visuelle et comportementale** : la nouvelle UI doit reproduire l'interface actuelle (géométrie 1024×600 de `ressources.json`, couleurs, matrice de points 5×7, égaliseur 14×12, temporisations). Les références de code sont données dans chaque section ; s'y reporter pour les détails au pixel près.
6. **Dépôt git** : `https://github.com/Postman78000/CDPlat-in` (privé, branche `main` = état Raspbian d'origine). Travailler sur une branche par phase (`feature/p0-platform`, `feature/p1-services`, … cf. §10), un commit par étape cohérente, une pull request par phase vers `main` avec le résultat des builds Linux/arm64/Windows et des tests dans la description. Ne jamais pousser directement sur `main`, ne jamais réécrire l'historique publié. Ne pas supprimer de fichiers : les fichiers obsolètes sont déplacés dans `legacy/` avec `git mv` (§11). Les artefacts (`build*/`, `*.deb`, `*.so`, `*.dll`, `ressources.bin`, logs) sont exclus par `.gitignore` ; les fins de ligne sont fixées par `.gitattributes` (LF pour sources et scripts).
7. Valider chaque phase dans la VM Debian (§9) **et** sous Windows MSVC (§9.4), puis cocher les critères d'acceptation (§10).

---

## 1. Objectifs

### 1.1 Fonctionnels
- Remplacer tout l'affichage (framebuffer `/dev/fb0`, SDL2/GLES, rendu logiciel BGRA, curseur dessiné, lecture `/dev/input` pour tactile/souris) par une **interface HTML/CSS/JS affichée dans une WebView native** via la bibliothèque **webview/webview** (« WebView Kit ») :
  - Linux : WebKitGTK 4.1 + GTK 3 ;
  - Windows : Microsoft Edge WebView2.
- Conserver toutes les fonctions du lecteur : lecture CD audio, pistes suivante/précédente, pause, stop, éjection, détection automatique du disque, métadonnées MusicBrainz, pochette (Cover Art Archive), analyseur de spectre, bouton Power avec mise en veille, popups Bluetooth (liste de sortie, code PIN d'entrée), popup d'apprentissage IR, commandes à distance (SPP, HID, IR).
- Sous Windows, les fonctions matérielles propres au Raspberry Pi (GPIO IR, BlueZ, `bluetoothctl`, `/dev/input`) sont **désactivées proprement à la compilation** et l'UI le signale (capacités, §6.4).

### 1.2 Techniques
- Un seul `CMakeLists.txt` qui produit, selon la plateforme : `cdplayer` (exécutable) + plugin `player_champagne_web` (`.so` / `.dll`) + `plugin_harness` + tests.
- Compilation Windows avec MSVC + vcpkg (mode manifeste) ; compilation Debian native (x86_64) et croisée (arm64) avec les toolchains existantes.
- Suppression de la dépendance du cœur (`core/`) envers le plugin (§3.3, défaut D8).

### 1.3 Hors périmètre
- Réglage du volume et mute (`+`, `-`, `m`) : ces commandes ne font rien aujourd'hui dans le moteur (D4). Les conserver comme no-op documentés ; ne pas les implémenter dans cette mission.
- Bluetooth et IR natifs Windows : stubs en phase 1. Le serveur SPP Windows (Winsock `AF_BTH`) est une option de phase 6, à ne traiter que si tout le reste est validé.
- Tuner (`tuner` est `disabled: true` dans le JSON) : il reste désactivé.

---

## 2. Analyse de l'existant

### 2.1 Architecture actuelle

```
main.cpp ──▶ PlayerEngine (core/, thread pthread) ──▶ CDDrive (libcdio+paranoia)
   │              │  file de commandes (char)        AudioPlayer (thread pthread) ─▶ AudioOutput (ALSA)
   │              │                                  SpectrumLCDAdapter ─▶ AudioSpectrumAnalyzer (FFTW3, thread)
   │              │                                  MusicBrainzClient (libdiscid, libmusicbrainz5, OpenSSL SHA1)
   │              │                                  BluetoothManager (popen bluetoothctl/expect/btmgmt)
   │              │                                  BluetoothSppServer (socket RFCOMM BlueZ)
   │              │                                  BluetoothHidHostListener (/dev/input/event*)
   │              │                                  IRRemoteHandler (libgpiod v2, décodage NEC GPIO18)
   │              └─ PlayerEvent (callback, thread moteur)
   └─ dlopen(player_champagne.so) ──▶ LCDInterfacePlugin (plugins/player_champagne/)
             update() à ~60 Hz depuis main()   DisplayBackend (fb0 | SDL2 GLES), TouchscreenUSB, MouseInputV2,
                                               widgets rendus en logiciel (widget.h, display_widget.cpp),
                                               ressources.bin (tar.gz) + ressources.json, libcurl (pochette), libjpeg/libpng
```

Boucle principale (`main.cpp:285-300`) : `engine.update(dt)` puis `plugin->update(dt)`, puis `sleep(16 ms)`. Le plugin met les `PlayerEvent` en file (`enqueuePlayerEvent`) et les traite sur le thread principal (`processPendingPlayerEvents`).

### 2.2 Inventaire des modules et portabilité

| Fichier(s) | Rôle | Dépendances non portables | Décision |
|---|---|---|---|
| `main.cpp` | Hôte : args, cache, chargement plugin, boucle | `dlfcn`, `unistd`, `dirent`, `sys/stat`, `linux/fb.h`, `mmap`, `setenv`, `HOME` | Porter (même fichier) : plugin loader portable, `std::filesystem`, nettoyage fb0 sous `CDP_UI_LEGACY_FB` uniquement |
| `core/plugin_interface.h` | Contrat moteur ↔ plugin | export symboles | Étendre (§5.1) + `CDP_PLUGIN_EXPORT` (`__declspec(dllexport)`) |
| `core/player_engine.{h,cpp}` | Machine d'état, commandes, BT, IR, cache périphériques | `pthread`, `unistd access`, `sys/stat mkdir`, `HOME` | Porter : `std::thread`, `platform_paths`, blocs BT/IR sous `CDP_HAS_BLUEZ`/`CDP_HAS_GPIOD` |
| `core/audio_spectrum_analyzer.*` | FFT 2 voies, bandes, lissage | `M_PI` (MSVC) | Garder FFTW3 (vcpkg `fftw3` sous Windows), `#define _USE_MATH_DEFINES` ou `std::numbers::pi` |
| `core/spectrum_lcd_adapter.*` | dB → niveaux 0..12 | **inclut `plugins/player_champagne/widget.h`** (D8) | Extraire `AudioStream` dans `core/audio_stream.h` |
| `core/player_engine_spectrum.h` | Exemple non compilé | — | `legacy/` |
| `src/CDDrive.*` | Ouverture disque, TOC, lecture CDDA, éjection | libcdio, `lsn_t`, `cdrom_drive_t` dans l'en-tête public | Même fichier, deux backends : libcdio (Linux) / IOCTL Win32 (Windows) ; en-tête sans type libcdio (§5.3) |
| `src/AudioOutput.*` | Sortie PCM 44,1 kHz S16 stéréo, détection DAC USB, routage bluealsa | ALSA, `usleep`, `snd_pcm_sframes_t` dans l'API | Même fichier : ALSA (Linux) / miniaudio-WASAPI (Windows) ; API neutre (§5.4) |
| `src/AudioPlayer.*` | Thread de lecture secteur par secteur, pause/reprise, fin de piste | `pthread`, `usleep`, `snd_strerror`, écriture `STDOUT_FILENO` | `std::thread`, `std::this_thread::sleep_for`, suppression du fallback stdout |
| `src/MusicBrainzClient.*` | Disc ID, requête MB, cache JSON | libmusicbrainz5 (non maintenue, absente de vcpkg), libdiscid, OpenSSL, `dirent`, regex sur JSON | Réécrire la requête en **HTTP JSON ws/2 via libcurl + nlohmann** (même fichier), Disc ID interne (SHA-1 OpenSSL Linux / BCrypt Windows), libdiscid optionnelle (§5.5) |
| `src/BluetoothManager.*` | `bluetoothctl` via `popen`, scripts expect | shell Linux | Linux : inchangé sous `CDP_HAS_BLUEZ` ; Windows : stubs dans le même fichier |
| `src/BluetoothSppServer.*` | Serveur RFCOMM canal 1, protocole texte | BlueZ sockets, `btmgmt`, `hciconfig`, `sdptool` | Déjà conditionné par `INTERFACE_LCD_HAS_BLUEZ` → renommer en `CDP_HAS_BLUEZ`, stub Windows |
| `src/BluetoothHidHostListener.*` | Touches multimédia via `/dev/input` | `linux/input.h`, `ioctl`, `poll` | `CDP_OS_LINUX` ; Windows : stub, les touches multimédia arrivent par la WebView (§6.5) |
| `src/ir_remote_handler.*` | Décodage NEC, apprentissage, cache | libgpiod v2 | Compiler **uniquement** si `CDP_HAS_GPIOD` (D1) |
| `src/runtime_log.h` | Journal `~/.cache/interface-lcd/runtime.log` | `mkdir`, `HOME` | `platform_paths` |
| `src/Debug.hpp`, `src/debug.h` | Macros | — | Garder |
| `src/widget.h`, `src/display_widget.cpp`, `src/display_facade.cpp`, `src/matrix_display.h`, `src/framebuffer_linux.h`, `src/touchscreen_usb.h`, `src/png_loader.h`, `src/simple_text_renderer.h`, `src/stb_image.h`, `src/cdplayer_thread.*`, `src/plugin_config.*` | Doublons anciens, **non compilés** | — | `legacy/src/` |
| `plugins/player_champagne/lcd_interface_plugin.cpp` (3015 l.) | UI : état, logique, rendu, entrées | fb, `/dev/input`, `select(stdin)`, libjpeg, `/tmp/*.log` | **Remplacé** par le plugin `player_champagne_web` (§5.7, §6). Conservé Linux-only sous `CDP_BUILD_LEGACY_FB_PLUGIN` (OFF par défaut) |
| `plugins/player_champagne/widget.h`, `display_widget.cpp`, `matrix_display.h`, `display_backend.*`, `framebuffer_linux.h`, `touchscreen_usb.h`, `mouse_input*.h`, `cursor_*.h`, `png_loader.h`, `simple_text_renderer.h`, `ressource_loader.h`, `bluetooth_pairing.h` | Rendu logiciel et entrées Linux | `linux/uinput.h`, `linux/input.h`, SDL2 | Restent avec le plugin legacy ; **référence fonctionnelle** pour porter le rendu en JS |
| `plugins/player_champagne/ressources/` | 22 PNG + `ressources.json` | — | Source unique de la mise en page, copiée telle quelle dans `web/assets/` au build |
| `tests/plugin_harness.cpp` | Moteur factice + chargement plugin | `dlfcn` | Porter (plugin loader commun) |
| `tools/*.cpp`, scripts `*.sh` | Outils BT/IR, déploiement Pi | Linux | Linux only (`if(CDP_OS_LINUX)`) |

### 2.3 Build de référence (mesuré dans la VM)

- Build natif x86_64 dans la VM : **échoue à la configuration** (`Could NOT find PNG`) car seuls les paquets `-dev` `:arm64` sont installés (multiarch arm64/armhf). Ce n'est pas un défaut du code ; il faut installer les `-dev` amd64 (§9.1).
- Build croisé arm64 (`-DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/debian-arm64.cmake -G Ninja`) : **OK, 0 erreur, 0 warning** ; produit `cdplayer`, `plugins/player_champagne.so`, `plugin_harness` (ELF aarch64). libgpiod et BlueZ détectés.
- Paquets disponibles dans la VM (candidats apt) : `libwebkit2gtk-4.1-dev 2.52.3`, `libgtk-3-dev 3.24.49` (non installés), `mingw-w64` (non installé, inutile ici), WSLg actif (`DISPLAY=:0`, `WAYLAND_DISPLAY=wayland-0`), ce qui permet d'afficher la WebView depuis la VM.
- `sudo` demande un mot de passe dans la VM : l'installation des paquets est une étape manuelle de l'utilisateur (§9.1).

### 2.4 Protocole de commandes (à préserver)

| Car. | Effet moteur (`PlayerEngine::processCommand`) | Émetteurs |
|---|---|---|
| `d` | Ouvre le disque, `CD_INSERTED` puis `CD_METADATA` si MB trouvé | Power ON (+500 ms), détection auto, SPP `POWER_ON`, HID 172 |
| `e` | Stop + éjection + `CD_EJECTED` | bouton eject, IR, SPP, HID 207 |
| `p` | Play piste 1 / pause / reprise → `PLAY_STATE_CHANGED` | bouton play, IR, SPP, HID 164 |
| `s` | Stop → `PLAY_STATE_CHANGED(false)` | bouton stop, fin du dernier titre |
| `n` / `b` | Piste suivante / précédente (boucle) → `TRACK_CHANGED` | boutons, fin de piste (`n`) |
| `T`/`t` | Bascule BT (connexion au périphérique de sortie préféré / déconnexion + retour analogique) | bouton bluetooth (`key_event: "t"`) |
| `I`/`i` | Fenêtre d'écoute passive d'entrée 30 s | appui long 3 s sur bluetooth |
| `O`/`o` | Scan des sorties 10 s → `BLUETOOTH_DEVICE_LIST` | relâchement du bouton bluetooth après bascule ON |
| `X` | Annulation de la sélection → retour analogique, `BLUETOOTH_DISCONNECTED("cancelled")` | « Annuler » dans la popup |
| `A`..`Z` | Sélection du périphérique d'index 0..25 | popup BT |
| `P` | Recharge le PIN d'entrée depuis le cache | popup PIN (OK) **et** bouton POWER IR (D2) |
| `l`/`L`, `v`/`V`, `c`/`C` | Apprentissage IR : démarrer / valider / annuler | popup IR, touche debug `r` |
| `+ - m` | Aucun effet (D4) | IR, SPP, HID |

Événements : `TRACK_CHANGED` est émis toutes les 100 ms pendant la lecture par `PlayerEngine::update()` ; l'UI en dépend pour la progression. `CD_INSERTED` porte déjà les métadonnées si disponibles, `CD_METADATA` suit : **garder ce double envoi**.

### 2.5 Comportements UI à reproduire (référence : `lcd_interface_plugin.cpp`, `widget.h`, `display_widget.cpp`, `matrix_display.h`)

| Élément | Comportement |
|---|---|
| Scène | 1024×600 (`fond_ecran`, `boitier.png`). Centrée si l'écran est plus grand (`offset_x_/offset_y_`, l. 551-559) |
| Couches | tri croissant de `layer` ; `lcd_fond` couche 0, boutons/LCD couche 1, pochette/reflet couche 2, popups 10-12 |
| Boutons | `bouton.png` en fond pleine taille + icône on/off centrée, mise à l'échelle uniforme `icon_scale` (widget.h l. 459-483). Tous désactivés sauf `power` tant que Power est OFF |
| Bouton momentané (`previous`, `next`, `stop`, `eject`) | Appui : la commande part **au TOUCH_DOWN** ; icône ON au relâchement puis retour OFF après 1000 ms (`updateAutoOff`) |
| Bouton bascule (`play`) | Commande au TOUCH_DOWN ; état réconcilié par `PLAY_STATE_CHANGED` |
| `power` | Bascule ; OFF : désactive boutons + LCD + masque la pochette, compte à rebours 5000 ms pendant lequel toucher n'importe quel widget rallume ; ON : réactive puis envoie `d` après 500 ms (l. 1561-1617, 1755-1786) |
| `bluetooth` | Pas de commande au TOUCH_DOWN. Relâchement < 3 s : si l'état bascule à ON → popup de chargement + commande `O` ; l'état revient OFF jusqu'à connexion. Appui ≥ 3 s : commande `I`, popup PIN, clignotement 0,45 s pendant 30 s ; 2ᵉ clic pendant l'écoute : arrêt (l. 2369-2456) |
| LCD haut (`lcd_top`) | Matrice 5×7, couleur RGB(60,120,255), point 3 px (2×1,5 arrondi), espace 2 px (1×1,5 arrondi), interlettre 2 px + 1 colonne ; zone texte 80 % de 90 % de la largeur ; ligne 1 centrée fixe, ligne 2 défilante 2 px par tick de mise à jour (~16 ms) ; décalage vertical +8 px (matrix_display.h l. 138-239, display_widget.cpp l. 59-88). Positions `msg1_top_left`/`msg2_top_left`. Textes au repos « CD PLAYER » / « READY », sans disque « NO DISC » |
| Textes LCD | Disque chargé : « `N pistes - H:MM:SS` » / « `ARTISTE - ALBUM` » ; lecture : « `n/N - m:ss/m:ss` » / « `ARTISTE - TITRE` » ; valeurs par défaut « UNKNOWN ARTIST », « UNKNOWN ALBUM », « Track n » (l. 2091-2121). Caractères hors 0x20-0x7E non affichés : translittérer les accents (é→e) avant affichage |
| Égaliseur (`lcd_bottom`) | 14 colonnes × 12 rectangles dans `eq_top_left` 567×138 ; écart colonnes 6 px, rangées 2 px, largeur colonne 95 % ; couleurs rangées 0-5 RGB(60,120,255), 6-9 RGB(255,165,0), 10-11 RGB(255,0,0), éteint RGB(20,10,8) ; rafraîchi toutes les 50 ms quand Power ON (display_widget.cpp l. 94-139) |
| Pochette | `cover.png` en fond ; image centrée, ratio conservé, 85 % du cadre 283×283 ; masquée si Power OFF ; recherche cache `cover_<releaseId>.{png,jpg,webp,img}` puis Cover Art Archive (`front.png`, `front.jpg`, `front`) |
| Reflet | `reflet_complet.png` (650×256) au-dessus des LCD ; masqué avec les LCD pendant une popup |
| Popup BT | Rect `bluetooth_popup` 624×284 sur `lcd_fond.png`, 5 lignes matrice (zoom 0,9), ligne active en blanc, icône lien verte si connecté, entrée « Annuler » ajoutée en fin de liste, défilement au glisser et à la molette, présélection du périphérique préféré, garde de 250 ms contre les relâchements parasites, message d'attente défilant « Veuillez patienter - Recherche des peripheriques Bluetooth », timeout 30 s (widget.h l. 556-1158) |
| Popup PIN | Fond assombri de 50 % hors popup, panneau gris RGB(36,36,36), bordure 2 px, titre « Code Bluetooth (6 chiffres) », afficheur `______`, pavé 3×4 « 1-9, EFF, 0, OK », OK actif seulement à 6 chiffres → cache `input_pairing_pin.txt` + commande `P` (widget.h l. 1159-1420) |
| Popup IR | Rect par défaut 640×420 en (192,90), texte matrice jaune RGB(255,240,40), défilement 8 px ; textes « APPUYEZ SUR : x », « ETAPE i / n », « COMMANDE : x », choix Valider/Annuler ; séquence de 9 commandes (widget.h l. 1421-1880) |
| Touches debug (stdin) | Ctrl+Q quitte, `l` masque/affiche LCD, `m` popup BT de test, `r` lance l'apprentissage IR (l. 739-772) |

### 2.6 Défauts relevés (à corriger ou documenter pendant le portage)

| ID | Défaut | Emplacement | Action |
|---|---|---|---|
| D1 | `ir_remote_handler.cpp` compilé sans condition alors qu'il inclut `<gpiod.h>` : build cassé sans libgpiod malgré le message « IR remote control will be disabled » | `CMakeLists.txt:83`, `src/ir_remote_handler.cpp:3` | N'ajouter le fichier que si `CDP_HAS_GPIOD` |
| D2 | Le bouton POWER IR envoie `P`, qui est aussi la commande « PIN soumis » du moteur ; le plugin interprète `REMOTE_COMMAND 'P'` comme Power. Fonctionne par accident ; la télécommande SPP/HID mappe POWER sur `d` | `ir_remote_handler.cpp:158`, `player_engine.cpp:1415`, `lcd_interface_plugin.cpp:2025` | Commande dédiée `w` (minuscule : `W` serait pris pour la sélection de l'appareil 23) ; le moteur l'ignore après l'avoir relayée en `REMOTE_COMMAND` ; `P` reste le PIN |
| D3 | L'entrée « Nouvelle telecommande (IR) » (`__ir_learning__`) ajoutée à la liste BT envoie un index de sélection inconnu du moteur → `PLAYER_ERROR` « Bluetooth index invalide », l'apprentissage IR ne démarre jamais | `lcd_interface_plugin.cpp:870-877`, `2974-3011` | Dans le contrôleur UI, intercepter cette adresse et appeler `engine->startIrLearning()` |
| D4 | `+`, `-`, `m` mappés partout mais non traités par le moteur | `player_engine.cpp` | Hors périmètre, journaliser en verbose |
| D5 | Tout `PLAYER_ERROR` est traité comme un échec de connexion BT | `lcd_interface_plugin.cpp:2005` | Ajouter un sous-type à l'événement (`errorDomain`) ou tester le message ; en tout cas afficher l'erreur 3 s sur la ligne 2 du LCD |
| D6 | Deux répertoires de cache (`~/.cache/interface-lcd` et `~/.cache/cdplayer`) | multiple | Unifier via `platform_paths` + migration (§5.2) |
| D7 | Journaux de debug écrits dans `/tmp` à l'init (`plugin_initialize_called.log`, `plugin_init.log`, `mouse_*.log`) | plugin legacy | Ne pas reproduire dans le plugin web ; utiliser `runtime_log` |
| D8 | `core/spectrum_lcd_adapter.h` inclut `plugins/player_champagne/widget.h`, ce qui fait entrer `linux/uinput.h` dans le cœur | `core/spectrum_lcd_adapter.h:5` | Créer `core/audio_stream.h` (struct `AudioStream`) ; `widget.h` legacy l'inclut à son tour |
| D9 | `KeyboardEventSender` (uinput) est du code mort dans `widget.h` | `plugins/player_champagne/widget.h:22-127` | Laisser dans le legacy, ne pas porter |
| D10 | `nlohmann/json` utilisé sans `find_package` (dépend de `/usr/include`) | `CMakeLists.txt` | `find_package(nlohmann_json 3.11 CONFIG REQUIRED)` + `nlohmann_json::nlohmann_json` |
| D11 | Requête MusicBrainz synchrone dans le thread moteur pendant `d` (bloque toutes les commandes) ; téléchargement de pochette synchrone dans le thread UI (jusqu'à 3×10 s de gel) | `player_engine.cpp:1225`, `lcd_interface_plugin.cpp:1886` | Asynchrone (§5.5, §5.7) |
| D12 | `M_PI` indisponible sous MSVC sans `_USE_MATH_DEFINES` | `audio_spectrum_analyzer.cpp:282` | Corriger |
| D13 | `g_running` non atomique modifié par un gestionnaire de signal | `main.cpp:22` | `std::atomic<bool>` |
| D14 | Le plugin lie la lib statique `player_engine` : sous Windows (DLL) l'état statique (logs, etc.) serait dupliqué | `CMakeLists.txt:121` | Le plugin web ne doit plus lier `player_engine` (§5.1) |
| D15 | `AudioPlayer` écrit les échantillons sur stdout si la sortie audio n'est pas initialisée | `AudioPlayer.cpp:326` | Supprimer ; journaliser et arrêter la lecture |
| D16 | Fuite de fichier : `static FILE* logfile = fopen("/tmp/mouse_events.log","a")` jamais fermé | plugin legacy l. 1076 | Sans objet dans le plugin web |
| D17 | La sélection Bluetooth envoie `'A' + index`, mais `processCommand` intercepte avant la sélection les lettres `C`, `L`, `V`, `I`, `O`, `P`, `T`, `X` : par exemple le 3ᵉ appareil (`C`) annule l'apprentissage IR au lieu d'être connecté | `player_engine.cpp` (`processCommand`), `lcd_interface_plugin.cpp` (`sendBluetoothSelectionCommand`) | Ajouter `IPlayerEngine::selectBluetoothDevice(int index)` (P3), sans passer par un caractère |
| D18 | Segfault à l'arrêt : le plugin était détruit et déchargé alors que le moteur gardait son callback (et son analyseur de spectre) | `main.cpp` | Corrigé en P2 : arrêter le moteur et effacer le callback avant de détruire le plugin |

---

## 3. Architecture cible

### 3.1 Vue d'ensemble

```
                       ┌──────────────────────── cdplayer (exe) ─────────────────────────┐
 thread principal ───▶ │ main.cpp : options, PluginLoader, si plugin->wantsMainThread()   │
                       │   → plugin->runMainThread()  (boucle webview, bloquante)         │
 thread « tick » ────▶ │   boucle 60 Hz : engine.update(dt) ; plugin->update(dt)          │
                       │ PlayerEngine (lib statique player_engine)                        │
                       └──────────────┬───────────────────────────────▲───────────────────┘
                     IPlayerEngine*   │ executeCommand / getSpectrumLevels │ PlayerEvent
                       ┌──────────────▼───────────────────────────────┴───────────────────┐
                       │ player_champagne_web (.so/.dll)                                  │
                       │  UiController (C++ pur, portable, testable) : état UI, power,    │
                       │   popups BT/PIN/IR, timers, appui long, textes LCD               │
                       │  WebBridge : webview::webview, bind() JS→C++, dispatch()+eval()  │
                       │   C++→JS, push du modèle de vue (JSON) et du spectre             │
                       │  CoverArtService : cache + téléchargement asynchrone (libcurl)   │
                       └──────────────┬───────────────────────────────────────────────────┘
                                      │ file:///…/web/index.html
                       ┌──────────────▼───────────────────────────────────────────────────┐
                       │ web/ : index.html, app.css, app.js, lcd-matrix.js, font5x7.js,   │
                       │        assets/*.png + ressources.json (copiés depuis ressources/) │
                       │  rendu DOM + <canvas> (LCD, égaliseur, popups), Pointer Events    │
                       └──────────────────────────────────────────────────────────────────┘
```

### 3.2 Choix structurants (et justification)

| Sujet | Choix | Raison |
|---|---|---|
| WebView | `webview/webview` **0.12.0** via `FetchContent`, cible `webview::core` | Même API C++ sur WebKitGTK et WebView2 ; MSVC et MinGW supportés |
| Linux WebKit | `WEBVIEW_WEBKITGTK_API=4.1` (GTK 3, `libwebkit2gtk-4.1-dev`) | Recommandé par le projet webview, disponible sur Debian 13 et Raspberry Pi OS Bookworm/Trixie |
| Logique UI | En C++ (`UiController`), JS = rendu « bête » | Réutilise la logique éprouvée, testable sans WebView dans `plugin_harness`, une seule implémentation de la machine d'état |
| Chargement des pages | `navigate("file:///<webroot>/index.html")` | webview n'offre pas de schéma personnalisé ; `set_html` est limité en taille sous WebView2 ; les images sont servies en relatif depuis `web/assets/` |
| Pochette | Envoyée au JS en **data URI** base64 | Évite les accès `file://` hors du dossier web (cache utilisateur) |
| Fil d'exécution | La WebView est créée et tourne sur le **thread principal** ; moteur et `update()` tournent sur un thread « tick » ; tout appel C++→JS passe par `dispatch()` | Règle de webview : non thread-safe sauf `dispatch`, `resolve`, `terminate` |
| Audio Windows | **miniaudio** (vcpkg `miniaudio`, en-tête unique) backend WASAPI | Pas de dépendance lourde ; sous Linux, ALSA est conservé pour le routage `bluealsa:` |
| CD Windows | **IOCTL Win32** natifs (`IOCTL_CDROM_READ_TOC_EX`, `IOCTL_CDROM_RAW_READ`, `IOCTL_STORAGE_*`) | libcdio n'est pas dans vcpkg ; l'API Windows suffit pour le CD-DA |
| MusicBrainz | HTTP JSON `ws/2` via libcurl + nlohmann (les deux OS) | libmusicbrainz5/libcoverart sont abandonnées et absentes de vcpkg ; la fixture `src/sample.json` est déjà une réponse ws/2 |
| FFT | FFTW3 conservée (apt / vcpkg `fftw3`) | Aucun changement d'algorithme |
| Plugin legacy | `player_champagne` (framebuffer/SDL2) conservé Linux-only, option OFF | Permet un retour arrière sur Pi sans session graphique |

### 3.3 Découplage cœur / plugin
- `core/audio_stream.h` : `struct AudioStream { virtual ~AudioStream() = default; virtual std::vector<int> getLevels() = 0; };`
- `core/spectrum_lcd_adapter.h` n'inclut plus rien de `plugins/`.
- Le plugin web ne manipule plus de `SpectrumLCDAdapter` : il appelle `engine->configureSpectrum(columns, stereo, maxLevel)` et lit `engine->getSpectrumLevels()` (§5.1). Le plugin legacy garde `setSpectrumAdapter`.

---

## 4. Variables de compilation

### 4.1 Options CMake

| Option | Valeurs | Défaut Linux | Défaut Windows | Effet |
|---|---|---|---|---|
| `CDP_UI` | `WEBVIEW` | `WEBVIEW` | `WEBVIEW` | Construit `player_champagne_web` |
| `CDP_BUILD_LEGACY_FB_PLUGIN` | ON/OFF | OFF | interdit (erreur si ON) | Construit l'ancien `player_champagne` (fb/SDL2) |
| `CDP_WITH_BLUETOOTH` | ON/OFF | ON si `libbluetooth` trouvée | OFF (forcé) | `CDP_HAS_BLUEZ=1` |
| `CDP_WITH_IR_GPIO` | ON/OFF | ON si `libgpiod` ≥ 2 trouvée | OFF (forcé) | `CDP_HAS_GPIOD=1` + compile `ir_remote_handler.cpp` |
| `CDP_CD_BACKEND` | `LIBCDIO` / `WIN32` | `LIBCDIO` | `WIN32` | `CDP_CD_LIBCDIO` / `CDP_CD_WIN32` |
| `CDP_AUDIO_BACKEND` | `ALSA` / `MINIAUDIO` | `ALSA` | `MINIAUDIO` | `CDP_AUDIO_ALSA` / `CDP_AUDIO_MINIAUDIO` (MINIAUDIO autorisé sous Linux pour tests) |
| `CDP_WITH_LIBDISCID` | ON/OFF | ON si trouvée | OFF | `CDP_HAS_LIBDISCID` ; sinon calcul interne |
| `CDP_WEBVIEW_DEVTOOLS` | ON/OFF | ON en Debug | ON en Debug | `webview(debug=true)` |
| `ENABLE_DEBUG` | ON/OFF | inchangé | inchangé | `DEBUG_ENABLED` |
| `CDP_BUILD_TESTS` | ON/OFF | ON | ON | Cibles CTest (§9.3) |
| `CDP_BUILD_TOOLS` | ON/OFF | ON | OFF (forcé) | `tools/*`, `auto_pairing_test` |

Combinaisons invalides → `message(FATAL_ERROR …)` explicite (ex. `CDP_CD_BACKEND=WIN32` sous Linux).

### 4.2 `core/platform.h` (nouveau, inclus partout où il y a une différence)

```cpp
#pragma once
#if defined(_WIN32)
  #define CDP_OS_WINDOWS 1
  #define CDP_OS_LINUX   0
  #ifndef NOMINMAX
  #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
#elif defined(__linux__)
  #define CDP_OS_WINDOWS 0
  #define CDP_OS_LINUX   1
#else
  #error "Plateforme non supportee"
#endif
// Valeurs par défaut des capacités (CMake les définit à 1 si actives)
#ifndef CDP_HAS_BLUEZ
#define CDP_HAS_BLUEZ 0
#endif
#ifndef CDP_HAS_GPIOD
#define CDP_HAS_GPIOD 0
#endif
#ifndef CDP_HAS_LIBDISCID
#define CDP_HAS_LIBDISCID 0
#endif
// Compatibilité ascendante
#if CDP_HAS_GPIOD && !defined(HAVE_GPIOD)
#define HAVE_GPIOD 1
#endif
```
Les macros sont **toujours définies (0/1)** : utiliser `#if`, jamais `#ifdef`, sauf `HAVE_GPIOD` conservé pour l'existant. `INTERFACE_LCD_HAS_BLUEZ` (BluetoothSppServer.cpp) est remplacé par `CDP_HAS_BLUEZ`.

### 4.3 Exemple de motif attendu (même fichier)

```cpp
// src/CDDrive.cpp
#include "CDDrive.hpp"
#include "../core/platform.h"
#if CDP_CD_LIBCDIO
  #include <cdio/cdio.h>
  #include <cdio/paranoia/cdda.h>
#elif CDP_CD_WIN32
  #include <windows.h>
  #include <ntddcdrm.h>
  #include <ntddstor.h>
#endif

std::vector<int> CDDrive::getTrackDurations() const {   // commun : utilise toc_
    std::vector<int> out;
    for (const auto& t : toc_.tracks) out.push_back((t.lastLsn - t.firstLsn + 1) / 75);
    return out;
}

bool CDDrive::open(const std::string& device) {
#if CDP_CD_LIBCDIO
    /* code libcdio existant, remplit toc_ */
#elif CDP_CD_WIN32
    /* CreateFileW(\\.\D:) + IOCTL_CDROM_READ_TOC_EX, remplit toc_ */
#endif
}
```

---

## 5. Spécifications par module

### 5.1 Contrat plugin (`core/plugin_interface.h`)
Ajouts **en fin de classe**, avec implémentation par défaut :

```cpp
class IPlayerEngine {
    // … existant inchangé …
    // Spectre indépendant de SpectrumLCDAdapter (utilisé par le plugin web)
    virtual void configureSpectrum(int bands, bool stereo, int maxLevel) {}
    virtual std::vector<int> getSpectrumLevels() { return {}; }
    // Capacités compilées dans le moteur
    virtual unsigned capabilities() const { return 0; } // bits: 1=BT, 2=IR, 4=CD, 8=Audio
};

class IInterfacePlugin {
    // … existant inchangé …
    virtual bool wantsMainThread() const { return false; } // true pour le plugin web
    virtual int  runMainThread() { return 0; }             // bloquant jusqu'à fermeture
    virtual void requestStop() {}                           // thread-safe (webview terminate)
};
```
- `PlayerEvent` : ajouter `int errorDomain{0};` (0 = générique, 1 = Bluetooth) (D5).
- Export : `#if CDP_OS_WINDOWS #define CDP_PLUGIN_EXPORT extern "C" __declspec(dllexport) #else #define CDP_PLUGIN_EXPORT extern "C" __attribute__((visibility("default"))) #endif` ; `DECLARE_PLUGIN` l'utilise.
- Les objets `std::string`/`std::vector` traversent la frontière DLL : exe et plugin doivent être compilés avec le même compilateur et le même CRT dynamique (`/MD` ou `/MDd`). Le documenter dans le README et l'imposer dans CMake (`CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"`).

### 5.2 Services plateforme (nouveaux fichiers communs)
- `core/platform_paths.{h,cpp}` :
  - `cacheDir()` → Linux `$XDG_CACHE_HOME/interface-lcd` ou `$HOME/.cache/interface-lcd` (repli `/tmp/interface-lcd`) ; Windows `%LOCALAPPDATA%\InterfaceLCD\cache` (`SHGetKnownFolderPath(FOLDERID_LocalAppData)`).
  - `executableDir()` → `/proc/self/exe` / `GetModuleFileNameW`.
  - `webRootCandidates()` → `<exeDir>/web`, `<exeDir>/../share/interface_lcd/web`, puis Linux `/usr/local/share/interface_lcd/web`.
  - `pluginCandidates(name)` → `<exeDir>/plugins/<name><ext>`, `./build/plugins/…`, puis Linux `/usr/local/lib/interface_lcd/plugins/…` (ordre actuel de `main.cpp:157-164` conservé côté Linux).
  - `migrateLegacyCaches()` (Linux) : déplace `~/.cache/cdplayer/*` et `./.cache/musicbrainz_*` vers `cacheDir()` (reprend `moveLegacyCacheContents`). Fichiers : `preferred_devices.json`, `input_pairing_pin.txt`, `ir_learned_remote.json`, `musicbrainz_<discid>.json`, `cover_<releaseId>.<ext>`, `runtime.log`.
  - Tous les chemins via `std::filesystem::path` ; conversion UTF-8 ↔ UTF-16 sous Windows (`path::u8string()` / `std::filesystem::u8path`).
- `core/plugin_loader.{h,cpp}` : `class PluginLibrary { bool open(path); void* symbol(name); std::string error(); ~PluginLibrary(); }` → `dlopen/dlsym/dlerror` ou `LoadLibraryW/GetProcAddress/FormatMessageW`. Utilisé par `main.cpp` **et** `tests/plugin_harness.cpp` (supprime la duplication signalée dans `.github/copilot-instructions.md`).
- `core/platform_env.h` : `setEnv(name, value)` → `setenv` / `_putenv_s`.
- `src/runtime_log.h` : utiliser `platform_paths::cacheDir()`.

### 5.3 CD (`src/CDDrive.{hpp,cpp}`)
- En-tête public sans type libcdio : `using cdp_lsn_t = int32_t;`, `struct TocTrack { int number; cdp_lsn_t firstLsn, lastLsn; bool audio; };`, `struct Toc { int first, last; cdp_lsn_t leadout; std::vector<TocTrack> tracks; };`. Les membres `CdIo_t*`/`cdrom_drive_t*` passent dans un `struct Impl` opaque (pimpl).
- API conservée : `open`, `close`, `eject`, `getTrackCount`, `isOpen`, `hasMedia(device)`, `getTrackFirstSector`, `getTrackLastSector`, `readSector(buffer, lsn, n)` (2352 octets/secteur, S16LE stéréo entrelacé), `getDiscId` (CDDB), `getTrackDurations`, `getMusicBrainzToc()` (nouveau : offsets LBA+150, leadout+150) ; `getMusicBrainzInfo()` est retiré de CDDrive (le moteur appelle MusicBrainzClient en asynchrone, §5.5).
- **Linux (`CDP_CD_LIBCDIO`)** : code actuel, `getCdio()` supprimé de l'API publique.
- **Windows (`CDP_CD_WIN32`)** :
  - Périphérique : `"D:"` ou `"\\\\.\\D:"` ; défaut = première lettre avec `GetDriveTypeW == DRIVE_CDROM` (`GetLogicalDriveStringsW`). `resolveCdDevicePath` dans le moteur devient multiplateforme (Linux : `/dev/sr0`, `/dev/sr1`).
  - `CreateFileW(L"\\\\.\\D:", GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)`.
  - TOC : `IOCTL_CDROM_READ_TOC_EX` (`Format = CDROM_READ_TOC_EX_FORMAT_TOC`, `Msf = FALSE`) ; pistes audio = `(Control & 0x4) == 0` ; dernière LSN d'une piste = LSN de la suivante − 1 (leadout pour la dernière).
  - Lecture : `IOCTL_CDROM_RAW_READ` avec `RAW_READ_INFO{ DiskOffset.QuadPart = lsn * 2048, SectorCount = n, TrackMode = CDDA }`, par blocs ≤ 20 secteurs, 3 tentatives sur erreur.
  - Présence : `IOCTL_STORAGE_CHECK_VERIFY2` ; éjection : `IOCTL_STORAGE_MEDIA_REMOVAL(FALSE)` puis `IOCTL_STORAGE_EJECT_MEDIA`.
  - Pas de correction paranoia sous Windows (accepté) ; à vérifier à l'écoute : ordre des octets (S16LE attendu ; si inversé, appliquer un swap documenté).

### 5.4 Audio (`src/AudioOutput.*`, `src/AudioPlayer.*`)
- API neutre : `long write(const int16_t* frames, size_t frameCount)` (bloquante, retourne les frames écrites ou < 0), `bool recover(long err)`, `std::string lastError()`, `setDevice(name)`, `getDevice()`, `isInitialized()`, `prepare()`, `stop()`, `close()`. Plus de `snd_pcm_*` dans l'en-tête.
- **ALSA** : code actuel (détection DAC USB, `plughw`, buffer 200 ms / période 50 ms, `recover` EPIPE/ESTRPIPE).
- **miniaudio** : `ma_device` playback 44 100 Hz, `ma_format_s16`, 2 canaux ; anneau `ma_pcm_rb` de 200 ms ; `write()` attend de l'espace (`std::condition_variable`, réveillée par le callback) ; `stop()` vide l'anneau ; `setDevice("default")` uniquement en phase 1. Définir `MINIAUDIO_IMPLEMENTATION` dans **un seul** .cpp (AudioOutput.cpp).
- `AudioPlayer` : `pthread` → `std::thread` + `join()` ; `usleep` → `sleep_for` ; `audio_tid_` → `std::thread audioThread_` ; suppression du fallback stdout (D15) ; `snd_strerror` → `output_.lastError()`.
- `PlayerEngine` : `routeAudioToBluetooth`/`bluealsa` sous `CDP_HAS_BLUEZ && CDP_AUDIO_ALSA`.

### 5.5 MusicBrainz (`src/MusicBrainzClient.*`)
- **Disc ID** : `calculateDiscId(first, last, offsets, leadout)` :
  - `CDP_HAS_LIBDISCID` → libdiscid (actuel) ;
  - sinon chaîne TOC actuelle → SHA-1 : OpenSSL `SHA1()` sous Linux, **CNG** `BCryptOpenAlgorithmProvider(BCRYPT_SHA1_ALGORITHM)` / `BCryptHash` sous Windows (même fonction, `#if`) → Base64 MusicBrainz (code actuel, `._-`).
  - **Test obligatoire** : la fixture `src/sample.json` contient `"id":"JfiJMdwq9Wb0gtPvOzCo5CtmV7U-"` ainsi que `offsets`, `offset-count` = 9 et `sectors` pour le disque de premier niveau ; le calcul interne doit retrouver cet identifiant (attention : plusieurs objets `offsets` existent dans le fichier, prendre ceux de l'objet racine).
- **Requête** : `GET https://musicbrainz.org/ws/2/discid/<id>?inc=artist-credits+recordings&fmt=json` via libcurl ; en-tête `User-Agent: CDPlayer-InterfaceLCD/2.0`, sans donnée personnelle (surcharge par `INTERFACE_LCD_USER_AGENT`, par exemple pour ajouter un contact) ; timeout 10 s ; au plus 1 requête/s. Parsing nlohmann : `releases[0].id` → releaseId, `releases[0].title` → album, `artist-credit[0].name` (ou `artist.name`) → artiste, `media[]` dont `discs[].id == discId` sinon `media[0]` → `tracks[].title` (repli `recording.title`). Les accents restent en UTF-8 (translittération côté affichage seulement).
- **Cache** : `cacheDir()/musicbrainz_<discId>.json` lu/écrit avec nlohmann (remplace les regex) ; lecture compatible avec l'ancien format (`discid`, `musicbrainzid`, `releaseid`, `artist`, `album`, `tracks`).
- **Asynchrone (D11)** : dans `processCommand('d')`, émettre `CD_INSERTED` tout de suite avec ce que le cache fournit (métadonnées si présentes), puis lancer la requête dans un `std::thread` worker (un seul à la fois, annulé/ignoré si le disque change, vérifié par discId) ; à la réponse, émettre `CD_METADATA`. Le moteur reste réactif pendant la requête.
- libmusicbrainz5, libcoverart et OpenSSL (Windows) ne sont plus requis. Sous Linux, OpenSSL reste requise seulement si `CDP_HAS_LIBDISCID=0`.

### 5.6 Bluetooth et IR
- `BluetoothManager.cpp` : corps actuel sous `#if CDP_HAS_BLUEZ` ; `#else` : chaque méthode retourne `false` ou une liste vide, `isBluetoothEnabled()` → `false`, sans journal à chaque appel (une seule ligne verbose au démarrage).
- `BluetoothSppServer.cpp` : `INTERFACE_LCD_HAS_BLUEZ` → `CDP_HAS_BLUEZ` ; inclure `<sys/socket.h>`/`<unistd.h>` seulement sous Linux.
- `BluetoothHidHostListener.cpp` : implémentation sous `CDP_OS_LINUX`, stub `start()` → `false` sinon.
- `ir_remote_handler.*` : compilé seulement si `CDP_HAS_GPIOD` (D1) ; les appels du moteur sont déjà sous `#ifdef HAVE_GPIOD`, gardés.
- Commande `w` (D2) : `IRButton::POWER` → `w` ; `PlayerEngine::processCommand('w')` ne fait rien (le `REMOTE_COMMAND` est déjà émis par `notifyRemoteCommand`) ; le contrôleur UI bascule Power sur `REMOTE_COMMAND 'w'`. `REMOTE_COMMAND 'P'` provenant de l'IR n'existe plus.
- `PlayerEngine::capabilities()` renvoie les bits selon `CDP_HAS_BLUEZ`, `CDP_HAS_GPIOD`, CD et audio initialisés.

### 5.7 Plugin web `plugins/player_champagne_web/`

Fichiers :
```
plugins/player_champagne_web/
  web_plugin.cpp          // IInterfacePlugin, threads, DECLARE_PLUGIN
  ui_controller.{h,cpp}   // machine d'état UI, sans webview (testable)
  web_bridge.{h,cpp}      // webview::webview, bind, dispatch, plein écran natif
  cover_art_service.{h,cpp} // cache + téléchargement asynchrone + data URI
  layout_model.{h,cpp}    // lecture de ressources.json (portage de parseWidgets/parseImageWidgets/getPopup*)
  text_utils.{h,cpp}      // formatDuration, translittération UTF-8 → ASCII 0x20-0x7E
  web/  index.html app.css app.js lcd-matrix.js font5x7.js
```

**Cycle de vie et threads**
1. `initialize(engine)` (thread principal) : charge `ressources.json` (depuis `<webroot>/assets/ressources.json`), construit `UiController`, `engine->configureSpectrum(columns, stereo, rectangles)`, `engine->setEventCallback(→ controller.enqueue)`, crée la `webview::webview` (debug selon `CDP_WEBVIEW_DEVTOOLS`), titre « Interface LCD », `set_size(1024, 600, WEBVIEW_HINT_NONE)`, `bind(...)` (§6.2), `navigate(file URL)`. Retourne `false` (avec journal) si le webroot est introuvable.
2. `wantsMainThread()` → `true` ; `runMainThread()` → `w.run()` ; au retour, `running_ = false`.
3. `update(dt)` (thread tick) : `controller.tick(dt, now)` traite les événements moteur et les entrées UI en file, les minuteries (auto-off 1000 ms, appui long 3000 ms, compte à rebours Power 5000 ms, clignotement BT 450 ms, timeout popup 30 000 ms, délai Power-ON 500 ms). Si le modèle de vue a changé → `bridge.pushState(json)` ; toutes les 50 ms quand Power ON → `bridge.pushSpectrum(engine->getSpectrumLevels())`. `pushState`/`pushSpectrum` font `w.dispatch([=]{ w.eval("cdp.onState(" + json + ")"); })`, avec coalescence (si un push est déjà en attente, remplacer le contenu au lieu d'en empiler un autre).
4. `requestStop()` / Ctrl+Q / fermeture de la fenêtre → `w.terminate()` (thread-safe).
5. `shutdown()` : arrête le service pochette (join), détruit la webview sur le thread principal.

**UiController** : port fidèle de la logique de `LCDInterfacePlugin` (l. 738-979, 1561-1824, 1826-2121, 2369-2516, 2965-3011), en supprimant tout ce qui concerne pixels, framebuffer, souris et sauvegarde de zones d'arrière-plan. Il expose `ViewModel snapshot()` et `bool consumeDirty()`. Corrige D2, D3, D5. Tout l'état est muté **uniquement** sur le thread tick ; les callbacks `bind` (thread GUI) déposent des messages dans une file protégée par mutex.

**CoverArtService** : thread worker ; `request(releaseId)` → cache `cover_<id>.<ext>` sinon téléchargement des 3 URL (timeout 10 s, `FOLLOWLOCATION`) ; résultat → data URI (`data:image/jpeg;base64,…` selon les octets magiques) poussé au JS par `cdp.onCover(uri)`. Aucun appel réseau sur le thread GUI ou tick. Si `releaseId` est vide : repli local `ressources/covers/<Artiste>_<Album>.png` (comportement actuel l. 1926-1941).

**Plein écran** : option `--fullscreen` (et touche F). webview n'a pas d'API plein écran : récupérer `w.window()` et faire, dans `web_bridge.cpp`, `#if CDP_OS_LINUX gtk_window_fullscreen(GTK_WINDOW(handle)) #elif CDP_OS_WINDOWS` style `WS_POPUP` + `SetWindowPos` sur le moniteur (`MonitorFromWindow`/`GetMonitorInfoW`) `#endif`. Sur Pi en mode kiosque, `--fullscreen` est passé par le lanceur.

---

## 6. Spécification de l'interface web

### 6.1 Rendu
- `index.html` : un conteneur `#stage` de 1024×600 px en position absolue, mis à l'échelle par `transform: scale(min(innerWidth/1024, innerHeight/600))` et centré (bandes noires), recalculé sur `resize`. Fond de page noir, `user-select:none`, `touch-action:none`, curseur système (plus de curseur dessiné).
- Widgets générés depuis `ressources.json` (reçu par `cdp_getLayout`) : `fond_ecran`, `images[]`, `buttons[]`, `displays[]`, `reflet[]`, `popups[]`, avec `top_left`, `display_width/height`, `layer` → `z-index`, `disabled` → non créé/caché. Images : `assets/<nom>.png` en `<img>` ou `background-image`, `image-rendering: auto`.
- Bouton : calque `bouton.png` 100 % + icône `image_on`/`image_off` centrée, taille = `min(w*icon_scale/iw, h*icon_scale/ih)` × dimensions naturelles (arrondi), état piloté par `vm.buttons[name].on/enabled`.
- `lcd-matrix.js` : moteur matrice de points sur `<canvas>` (dimension interne = taille CSS × `devicePixelRatio`) reprenant **exactement** `scaledDotSize`, `scaledDotGap`, `glyphWidthPx`, `glyphHeightPx`, `drawGlyph`, `renderMatrixScroll` (zone 80 %, +8 px, période = largeur texte + largeur zone). `font5x7.js` = table `kFont5x7` (95 × 7 octets) **générée au build** à partir de `plugins/player_champagne/matrix_display.h` par un script CMake (`cmake -P tools/gen_font_js.cmake`), afin qu'il n'y ait qu'une source.
- Défilement : animé en JS par `requestAnimationFrame` à 2 px par 16,67 ms (lcd_top) et 8 px (popup IR), indépendamment des pushes C++ ; le compteur repart de 0 quand le texte change.
- Égaliseur : `<canvas>` dessiné à chaque `cdp.onSpectrum(levels)` avec la géométrie et les couleurs de §2.5.
- Popups : DOM + canvas matrice, couches 10/11/12, fond assombri 50 % pour PIN ; LCD et reflet masqués tant qu'une popup est visible (`vm.lcdHiddenForPopup`).
- Aucune ressource externe (pas de CDN, pas de police web) : l'application doit fonctionner hors ligne. Pas d'`alert/confirm/prompt` (non supportés par webview).

### 6.2 Pont JS ↔ C++

JS → C++ (fonctions liées par `w.bind`, arguments = tableau JSON, retour = JSON) :

| Fonction | Arguments | Effet |
|---|---|---|
| `cdp_ready()` | — | Le JS est prêt : le C++ renvoie un état complet + la pochette courante |
| `cdp_getLayout()` | — | Retourne `{layout: <ressources.json>, assetsBase: "assets/", caps: {...}, version}` |
| `cdp_pointer(ev)` | `{"phase":"down"/"up"/"cancel","target":"play","x":..,"y":..}` | Entrée bouton (coordonnées scène 1024×600) |
| `cdp_popup(ev)` | `{"popup":"bt","action":"select","index":2}` / `{"popup":"bt","action":"scroll","delta":1}` / `{"popup":"pin","action":"key","key":"7"}` (`"EFF"`, `"OK"`) / `{"popup":"ir","action":"validate"/"cancel"}` | Actions popups |
| `cdp_key(ev)` | `{"key":"q","ctrl":true}` / `"MediaPlayPause"` … | Raccourcis et touches multimédia |
| `cdp_log(msg)` | texte | Redirige vers `runtime_log` (remplace `console.log` non affiché) |

C++ → JS (via `dispatch` + `eval`) : `cdp.onState(vm)`, `cdp.onSpectrum([..14 entiers..])`, `cdp.onCover(dataUriOuNull)`.

Modèle de vue (JSON, toutes les clés toujours présentes) :
```json
{
  "power": true, "powerOffCountdownMs": 0,
  "buttons": {"play": {"on": false, "enabled": true}, "bluetooth": {"on": false, "enabled": true, "blinking": false}, "...": {}},
  "lcd": {"top": "12 pistes - 0:52:10", "bottom": "PETER GABRIEL - SO", "visible": true, "enabled": true, "hiddenForPopup": false},
  "eq": {"enabled": true, "columns": 14, "rows": 12},
  "cover": {"visible": true, "hasImage": true},
  "popups": {
    "bt":  {"visible": false, "mode": "loading|list", "items": [{"label": "JBL", "connected": false}], "selected": 0, "scroll": 0},
    "pin": {"visible": false, "digits": "12"},
    "ir":  {"visible": false, "decision": false, "question": "...", "progress": "ETAPE 1 / 9", "command": "...", "status": "..."}
  },
  "caps": {"bluetooth": true, "ir": true},
  "message": null
}
```
Le texte LCD est envoyé déjà translittéré en ASCII.

### 6.3 Entrées
- Pointer Events (`pointerdown/up/cancel`, `setPointerCapture`) : souris et écran tactile sont gérés par la WebView sur les deux OS. Le drag de la popup BT et la molette (`wheel`) sont gérés en JS (une ligne = hauteur de ligne de la popup) puis transmis en `scroll`.
- Les règles temporelles (appui long, momentané, garde de 250 ms, compte à rebours Power) restent dans `UiController`, qui horodate à la réception.

### 6.4 Capacités
Si `caps.bluetooth == false` : le bouton bluetooth est affiché OFF, ses appuis affichent « BLUETOOTH INDISPONIBLE » 3 s sur la ligne 2 du LCD et n'envoient aucune commande. Si `caps.ir == false` : la touche `r` et l'entrée IR de la liste BT affichent « IR INDISPONIBLE » (comportement actuel du moteur : `IR_LEARNING FAILED`).

### 6.5 Clavier
| Touche | Action |
|---|---|
| Ctrl+Q | Quitter |
| F | Plein écran on/off |
| L / M / R | Équivalents des touches debug actuelles (`l` LCD, `m` popup BT test, `r` apprentissage IR), actives seulement si `--verbose` |
| Espace, `MediaPlayPause` | `p` |
| `MediaTrackNext` / `MediaTrackPrevious` / `MediaStop` | `n` / `b` / `s` |
| E | `e` |

La lecture de stdin (`pollDebugKey`) n'est plus utilisée par le plugin web ; elle peut rester dans le plugin legacy.

---

## 7. Hôte `main.cpp`
- Options conservées : `--device`, `--plugin`, `--verbose/-v`, `--fullscreen`, `--debug-fps` (sans effet dans le plugin web, journalisé), `--help`. `--touchscreen`, `--mouse`, `--interface` : acceptées, transmises seulement au plugin legacy, ignorées avec un avertissement par le plugin web. Nouveau : `--webroot <dir>`.
- Défaut `--plugin` : `player_champagne_web` (`.so`/`.dll`) via `platform_paths::pluginCandidates`.
- Signaux : `std::atomic<bool> g_running` ; `SIGINT/SIGTERM` (POSIX) et `SetConsoleCtrlHandler` (Windows) → `g_running=false` + `plugin->requestStop()`.
- Si `plugin->wantsMainThread()` : lancer le thread tick (boucle `engine.update` + `plugin->update`, 16 ms) puis `plugin->runMainThread()` ; à la sortie : `g_running=false`, join du thread tick, `shutdown`, `destroyPlugin`, déchargement, `engine.stop()`. Sinon : boucle actuelle inchangée (plugin legacy).
- `clearFramebufferOnExit` : uniquement `#if CDP_OS_LINUX` et seulement quand le plugin legacy framebuffer est utilisé.
- Windows : exécutable console en Debug (journaux visibles), `WIN32` (sans console) en Release avec `main` conservé (`/ENTRY:mainCRTStartup`).

---

## 8. Build, dépendances, paquets

### 8.1 Dépendances

| Bibliothèque | Debian (amd64 et arm64) | Windows (vcpkg, triplet `x64-windows`) |
|---|---|---|
| webview 0.12.0 | FetchContent + `libgtk-3-dev libwebkit2gtk-4.1-dev` | FetchContent (SDK WebView2 récupéré par webview via NuGet ; runtime WebView2 préinstallé sur Windows 11) |
| libcurl | `libcurl4-openssl-dev` | `curl[ssl]` (Schannel sous Windows) |
| nlohmann/json ≥ 3.11 | `nlohmann-json3-dev` | `nlohmann-json` |
| FFTW3 | `libfftw3-dev` | `fftw3` |
| libcdio + paranoia | `libcdio-dev libcdio-paranoia-dev` | — (IOCTL Win32) |
| ALSA | `libasound2-dev` | — |
| miniaudio | (option) | `miniaudio` |
| libdiscid | `libdiscid-dev` (optionnel) | — |
| OpenSSL | `libssl-dev` (si pas de libdiscid) | — (CNG/BCrypt du SDK) |
| BlueZ | `libbluetooth-dev` (optionnel) | — |
| libgpiod ≥ 2 | `libgpiod-dev` (optionnel) | — |
| zlib | `zlib1g-dev` (plugin legacy seulement) | — |
| libpng, libjpeg, SDL2 | plugin legacy seulement | — |
| libmusicbrainz5, libcoverart | **supprimées** | — |

`vcpkg.json` (racine) : `{"name":"interface-lcd","version":"2.0.0","dependencies":[{"name":"curl","default-features":false,"features":["ssl"]},"nlohmann-json","fftw3","miniaudio"]}` (à ajuster selon les ports réels ; vérifier les noms avec `vcpkg search`). Utiliser le vcpkg fourni avec VS (`VC\vcpkg\vcpkg.exe`, variable `VCPKG_ROOT`).

### 8.2 CMake
- `cmake_minimum_required(VERSION 3.21)`, C++17, `project(interface_lcd VERSION 2.0.0 LANGUAGES C CXX)`.
- Tout `find_package`/`pkg_check_modules` Linux sous `if(CDP_OS_LINUX)` ; libs Windows : `advapi32 ole32 shell32 shlwapi user32 version bcrypt`.
- Cibles : `player_engine` (STATIC, PIC), `cdplayer`, `player_champagne_web` (MODULE/SHARED, `PREFIX ""`, sortie `${CMAKE_BINARY_DIR}/plugins`), `player_champagne` (si `CDP_BUILD_LEGACY_FB_PLUGIN`), `plugin_harness`, tests, outils Linux.
- **`player_champagne_web` ne lie pas `player_engine`** (D14). Il lie `webview::core`, `CURL::libcurl`, `nlohmann_json::nlohmann_json`, et compile ses propres sources + `core/platform_paths.cpp`.
- Cible `web_assets` (POST_BUILD) : copie `plugins/player_champagne_web/web/` + `plugins/player_champagne/ressources/*.png` + `ressources.json` vers `${CMAKE_BINARY_DIR}/web/` (`assets/`), et génère `font5x7.js`. `cdplayer` en dépend.
- `regen_ressources` : `${CMAKE_COMMAND} -E tar czf` au lieu de `/bin/bash regenerate_ressources.sh` (portable ; legacy uniquement).
- Avertissements : `-Wall -Wextra` (GCC), `/W4 /permissive- /utf-8 /EHsc` (MSVC) ; objectif 0 warning sur les fichiers modifiés.
- `CMakePresets.json` : `linux-debug`, `linux-release` (Ninja, gcc), `linux-arm64-release` (toolchain `cmake/toolchains/debian-arm64.cmake`), `windows-msvc-debug`, `windows-msvc-release` (Ninja, `cl`, `CMAKE_TOOLCHAIN_FILE=$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake`, `VCPKG_TARGET_TRIPLET=x64-windows`).
- `install()` : Linux `bin/cdplayer`, `lib/interface_lcd/plugins/player_champagne_web.so`, `share/interface_lcd/web/` ; Windows : arborescence plate `cdplayer.exe`, `plugins\player_champagne_web.dll`, `web\`, DLL vcpkg (`$<TARGET_RUNTIME_DLLS>` / `install(RUNTIME_DEPENDENCY_SET)`).
- Toolchain arm64 : ajouter `libwebkit2gtk-4.1-dev:arm64 libgtk-3-dev:arm64` à la liste du script `tools/setup_wsl_cross_compile.sh`.

### 8.3 Paquets
- `build_deb.sh` / `build_deb_arm64.sh` : `Depends:` remplacer `libmusicbrainz5-2, libmusicbrainz5cc2v5` par `libwebkit2gtk-4.1-0, libgtk-3-0` ; ajouter `libfftw3-double3, libcurl4, libcdio19, libcdio-cdda2, libcdio-paranoia2, libasound2` (+ `libgpiod3`, `libbluetooth3` si activés). Paramétrer `Architecture` (`amd64`/`arm64`).
- Windows : `cmake --install` puis `cpack -G ZIP` (option NSIS ultérieure).
- Lanceurs (`lanceur.sh`, `cdplayer.sh`) : pointer vers `player_champagne_web.so` ; sur Pi, exiger une session graphique (Wayland/X) et passer `--fullscreen`. Ajouter `lanceur.ps1` minimal pour Windows.

---

## 9. Procédure de validation dans la VM Debian locale (WSL2 « Debian »)

### 9.1 Préparation (une fois, mot de passe sudo requis : à faire exécuter par l'utilisateur)
```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build pkg-config git \
  libgtk-3-dev libwebkit2gtk-4.1-dev libcurl4-openssl-dev nlohmann-json3-dev \
  libfftw3-dev libasound2-dev libcdio-dev libcdio-paranoia-dev libdiscid-dev libssl-dev \
  libbluetooth-dev libgpiod-dev xvfb xauth
# pour le cross arm64 de l'UI web :
sudo apt install -y libwebkit2gtk-4.1-dev:arm64 libgtk-3-dev:arm64
```
Les `-dev` amd64 sont nécessaires car la VM n'a aujourd'hui que des `-dev` arm64 (§2.3).

### 9.2 Build et exécution
Construire dans le système de fichiers Linux (plus rapide et sans effet sur les dossiers `build*` Windows). Copier l'arbre de travail Windows (branche courante, y compris les modifications non commitées) ; alternative : `git clone https://github.com/Postman78000/CDPlat-in` dans la VM après `gh auth login` (dépôt privé) :
```bash
rsync -a --delete --exclude '/build/' --exclude '/build-*/' --exclude '.deb_stage' --exclude '*.deb' \
  /mnt/c/Users/Frederic/Developpements/CDPlat-in/ ~/cdplat/
cd ~/cdplat
cmake --preset linux-debug && cmake --build --preset linux-debug
ctest --preset linux-debug --output-on-failure
cmake --preset linux-arm64-release && cmake --build --preset linux-arm64-release   # non-régression arm64
./build/linux-debug/cdplayer --verbose            # fenêtre via WSLg
xvfb-run -a ./build/linux-debug/plugin_harness --smoke 10   # test sans écran
```
Pas de lecteur CD dans WSL : `cdplayer` doit démarrer, afficher l'interface « CD PLAYER / READY », rester réactif, et journaliser l'absence de lecteur sans planter. Les flux CD réels se testent sur le Pi et sous Windows avec un lecteur USB.

### 9.3 Tests automatisés (CTest, sans framework externe obligatoire)
| Test | Contenu |
|---|---|
| `test_discid` | Calcul interne du Disc ID sur la TOC de `src/sample.json` = `JfiJMdwq9Wb0gtPvOzCo5CtmV7U-` ; sous Linux avec libdiscid, résultat identique entre les deux méthodes |
| `test_mb_parse` | Parsing de `src/sample.json` : artiste, album « So », releaseId `96b57c58-…`, nombre de titres |
| `test_spectrum` | `db_to_display_level` : −70 dB → 0, −25 dB → 12, monotonie |
| `test_ui_controller` | Avec moteur factice : Power OFF/ON (+`d` après 500 ms), momentané auto-off 1000 ms, appui long BT 3000 ms → `I` + popup PIN, PIN 6 chiffres → cache + `P`, sélection BT → `A+index`, « Annuler » → `X`, entrée IR de la liste → `startIrLearning` (D3), `REMOTE_COMMAND 'w'` → bascule Power (D2), textes LCD de `CD_INSERTED`/`TRACK_CHANGED` |
| `test_text_utils` | `formatDuration` (59 s, 3600 s), translittération (« Éléphant » → « Elephant ») |
| `plugin_harness --smoke N` | Charge le plugin réel, émet une séquence d'événements factices (CD_INSERTED, CD_METADATA, TRACK_CHANGED × N, BLUETOOTH_DEVICE_LIST), vérifie l'absence de crash, quitte via `requestStop()` |

### 9.4 Validation Windows (hôte, VS Build Tools 2022)
Depuis un « Developer PowerShell for VS 2022 » :
```powershell
$env:VCPKG_ROOT = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\vcpkg"
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug --output-on-failure
.\build\windows-msvc-debug\cdplayer.exe --verbose
```
Avec un lecteur CD (interne ou USB) : insertion → texte LCD, lecture/pause/suivant/précédent/stop/éjection, spectre animé, pochette et métadonnées en ligne, puis identiques hors ligne depuis le cache.

---

## 10. Phasage et critères d'acceptation

| Phase | Contenu | Critère de sortie |
|---|---|---|
| P0 | Sauvegarde, `legacy/`, `core/platform.h`, options CMake, presets, D1, D8, D10, D12, D13 | arm64 OK 0 warning ; Linux x86_64 configure et compile (plugin legacy OFF) |
| P1 | `platform_paths`, `plugin_loader`, `std::thread` partout, `runtime_log`, migration cache (D6) | Build Linux + arm64 OK ; `plugin_harness` charge le plugin legacy (sous `CDP_BUILD_LEGACY_FB_PLUGIN=ON`) |
| P2 | CDDrive pimpl + backend Win32, AudioOutput neutre + miniaudio, AudioPlayer (D15), MusicBrainz HTTP + Disc ID interne + asynchrone (D11), BT/IR stubs, commande `w` (D2) | `player_engine` + `cdplayer` (sans plugin) compilent sous MSVC ; `test_discid`, `test_mb_parse`, `test_spectrum` passent sur les 2 OS |
| P3 | Extensions `IPlayerEngine`/`IInterfacePlugin`, `UiController`, `test_ui_controller` | Tests verts sur les 2 OS, sans WebView |
| P4 | `web_bridge`, `web_plugin`, `cover_art_service`, `web/` (rendu complet, popups), main thread / thread tick | Interface visible et pilotable dans la VM (WSLg) et sous Windows ; comparaison visuelle avec captures du plugin legacy (positions ±1 px, couleurs identiques) |
| P5 | Install, paquets `.deb` amd64/arm64, zip Windows, lanceurs, README | Paquet arm64 installé sur Pi : lecture d'un CD de bout en bout en mode kiosque ; zip Windows lancé sur une machine propre Windows 11 |
| P6 (option) | SPP Windows via Winsock `AF_BTH` | À ne commencer qu'après accord |

Critères globaux :
1. Les mêmes fichiers sources compilent sous Debian (gcc 14, amd64 et arm64) et Windows (MSVC 19.44) ; les différences sont exclusivement sous `#if CDP_*`.
2. 0 erreur ; 0 nouveau warning dans les fichiers touchés.
3. Toutes les fonctions de §1.1 et comportements de §2.5 sont présents (Linux) ; sous Windows, BT et IR sont signalés indisponibles sans plantage.
4. Aucun appel réseau ou disque bloquant sur le thread GUI ; UI fluide (60 fps du défilement) pendant une requête MusicBrainz.
5. Aucun fichier écrit hors de `cacheDir()` (plus de `/tmp/*.log`).
6. Fermer la fenêtre, Ctrl+Q ou SIGINT ferment proprement (threads joints, lecteur arrêté, pas de fuite signalée par ASan en Debug Linux : preset `linux-asan` recommandé).
7. Défauts D1–D18 corrigés ou documentés comme hors périmètre dans `docs/CHANGES_v2.md`.

---

## 11. Organisation des fichiers après conversion

```
CMakeLists.txt  CMakePresets.json  vcpkg.json  main.cpp
core/        platform.h  platform_paths.*  plugin_loader.*  platform_env.h  audio_stream.h
             plugin_interface.h  player_engine.*  audio_spectrum_analyzer.*  spectrum_lcd_adapter.*
src/         CDDrive.*  AudioOutput.*  AudioPlayer.*  MusicBrainzClient.*  Bluetooth*.*  ir_remote_handler.*
             runtime_log.h  Debug.hpp  debug.h  sample.json (fixture de test)
plugins/player_champagne_web/   (nouveau, §5.7)
plugins/player_champagne/       (legacy Linux, ressources/ = source des assets web)
tests/       plugin_harness.cpp  test_*.cpp
tools/       outils Linux + gen_font_js.cmake
legacy/      src/ (doublons non compilés), core/player_engine_spectrum.h, *.backup
docs/        ce cahier des charges, CHANGES_v2.md, README_BUILD.md (Linux, arm64, Windows)
```

Mettre à jour `.github/copilot-instructions.md` (architecture, commandes de build, nouvelles conventions `CDP_*`).

---

## 12. Points d'attention pour l'agent

- **API webview** : vérifier les signatures exactes dans les en-têtes récupérés par FetchContent (`_deps/webview-src/core/include/webview/`) avant d'écrire `web_bridge.cpp`. Repères confirmés : `webview::webview(bool debug, void* window)`, `set_title`, `set_size(w, h, hint)`, `navigate`, `set_html`, `init`, `eval`, `bind(name, fn)` (variante synchrone retournant une chaîne JSON) et variante avec `resolve(id, status, result)`, `dispatch`, `run`, `terminate`, `window()`. Exceptions : `webview::exception`.
- Sous WebKitGTK, la WebView doit être créée et `run()` appelé sur le même thread, celui qui a initialisé GTK : c'est le thread principal du processus. Ne jamais toucher la webview depuis le thread tick autrement que par `dispatch`/`terminate`.
- URL `file://` : construire via `std::filesystem::absolute` + encodage des espaces (`%20`) ; sous Windows, `file:///C:/…` avec des `/`.
- MusicBrainz impose un User-Agent identifiable et au plus 1 requête/s : respecter les deux. Ne mettre aucune donnée personnelle de l'utilisateur dans le User-Agent (texte générique + URL du projet configurable).
- Encodage : sources en UTF-8 (`/utf-8` sous MSVC), chemins Windows en UTF-16 aux appels Win32.
- Ne pas modifier les PNG ni la géométrie de `ressources.json` ; ajouter seulement des clés si nécessaire (ex. `ir_learning_popup`), avec des valeurs par défaut égales au code actuel.
- En cas de doute sur un comportement, la référence est le code legacy cité (numéros de ligne de ce document, valides au 29/11/2026).
