# Changements de la version 2 (conversion Windows / Debian)

## État des défauts (cahier des charges §2.6)

| ID | État |
|---|---|
| D1 | Corrigé (P0) |
| D2 | Corrigé (P2) : commande `w` |
| D3 | Corrigé (P3) |
| D4 | Hors périmètre (volume et mute sans effet) |
| D5 | Corrigé (P3) : `PlayerEvent::errorDomain` |
| D6 | Corrigé (P1) |
| D7 | Corrigé (P4) : le plugin web journalise via `runtime_log` |
| D8 | Corrigé (P0) |
| D9 | Hors périmètre (code mort du plugin legacy) |
| D10 | Corrigé (P0) |
| D11 | Corrigé (P2 moteur, P4 pochette) |
| D12 | Corrigé (P0) |
| D13 | Corrigé (P0) |
| D14 | Corrigé (P4) : le plugin web ne lie pas `player_engine` |
| D15 | Corrigé (P1) |
| D16 | Sans objet pour le plugin web ; inchangé dans le plugin legacy |
| D17 | Découvert en P2, corrigé (P3) : `selectBluetoothDevice()` |
| D18 | Découvert et corrigé (P2) |
| D19 | Découvert et corrigé (P4) : l'icône Play s'éteignait au relâchement quand la réponse du moteur le précédait (même enchaînement dans l'ancien plugin, d'après le code) |

Défaut corrigé sans identifiant (P1) : `plugin_harness` déchargeait la
bibliothèque avant de détruire le plugin.

## Écarts par rapport au cahier des charges
- `w` remplace `W` pour la commande Power de la télécommande (collision avec la
  sélection Bluetooth).
- Le User-Agent MusicBrainz ne contient aucune URL de projet.
- vcpkg : fonctionnalité `curl[ssl]` (la fonctionnalité `schannel` n'existe plus).
- `CDToc.hpp` regroupe les calculs sur la TOC, communs aux deux backends CD.
- Outil ajouté : `cd_probe`, diagnostic du lecteur en lecture seule.
- Popup PIN : elle se ferme à la fin des 30 s d'écoute et au second clic sur le
  bouton Bluetooth (l'ancien plugin la laissait affichée sans moyen de la fermer).
- Les messages temporaires du LCD (« BLUETOOTH INDISPONIBLE », erreurs) sont
  fixes et centrés au lieu de défiler.
- `webview` 0.12.0 : `terminate()` passe par `dispatch()`. Sous Windows il ne
  vise que le thread appelant, contrairement à ce qu'indiquait le §5.7.
- WebView2 crée son profil sous `%APPDATA%`, en dehors du répertoire de cache.
- Windows : la boucle de mise à jour tourne à environ 30 Hz (granularité de
  `sleep_for`) ; le défilement reste animé à 60 images par seconde par le JavaScript.

## Changements de comportement
- `CD_INSERTED` ne porte les métadonnées que si elles sont en cache ; sinon
  `CD_METADATA` arrive après la réponse du réseau.
- Un seul répertoire de cache ; les anciens fichiers sont déplacés au démarrage
  sans écraser ceux déjà présents.
- Les résultats de l'analyseur de spectre sont protégés par un verrou (ils
  étaient lus et écrits par deux threads sans synchronisation).
- Sans sortie audio, la lecture s'arrête au lieu d'écrire sur la sortie standard.
- Windows : pas de correction d'erreurs « paranoia » à la lecture ; seule la
  sortie audio par défaut est gérée.

## Livraison (P5)
- Règles `install()` et CPack ; zip Windows autonome. Les DLL sont relevées dans
  les binaires (`TARGET_RUNTIME_DLLS` oubliait zlib et le paquet ne démarrait pas).
- Le moteur cherche `ressources.json` (correspondances des télécommandes HID et
  SPP) dans le dossier web installé.
- `build_deb.sh` part de `cmake --install` et déduit l'architecture et les
  dépendances du build.
- CDC §9.2 : l'exclusion `rsync 'build*'` écartait aussi `build_deb*.sh`.
- Non mis à jour : `deploy_*.sh`, `simple_deploy.sh`, `lanceur-deploy.sh` et les
  guides de déploiement de la version 1.

## Validation Linux x86_64 (VM WSL2, Debian 13)
- Build natif avec l'interface WebKitGTK sans warning, CTest 8/8.
- Interface pilotée sur un écran Xvfb (X11) par des événements XTest : lecture,
  liste Bluetooth, pavé PIN avec le moteur factice ; `cdplayer` réel ; Ctrl+Q.
- Paquet `interface-lcd_2.0.0_amd64.deb` construit ; dépendances résolues par
  `apt-get -s` (paquet non installé).
- Corrigé à cette occasion : avec WebKitGTK, `webview` 0.12.0 retourne toujours
  une erreur depuis `set_size` ; le plugin refusait donc de démarrer.

## Non vérifié
- **Linux** : affichage Wayland (WSLg ou Pi), plein écran, fermeture par la croix.
- **Paquet `.deb` arm64** avec interface : `libwebkit2gtk-4.1-dev:arm64` absent
  de la VM.
- **Lecture de CD sous Windows** : l'accès au lecteur brut a été refusé
  (erreur 5) sur la machine de développement, avec un compte non élevé. À tester
  avec `cd_probe.exe` depuis un terminal ordinaire, puis administrateur.
- **Lecture de CD sous Linux** : pas de lecteur dans la VM.
- **Sortie audio** (ALSA et miniaudio) : aucun son n'a été joué.
- **Bluetooth, IR** : compilés, jamais exécutés sur du matériel.
- **Raspberry Pi** : aucun essai (kiosque, tactile).
- **Poste Windows vierge** : le zip a été testé sur la machine de développement,
  dans un dossier neuf et avec un `PATH` réduit à Windows.
- **Pochette** : téléchargement réel non exercé.
- Critères « fluidité à 60 images/s » et « aucune fuite sous ASan » : non mesurés
  sur l'application complète.
