# Instructions pour les assistants de code (CDPlat-in3D)

## Architecture
- **Hôte + moteur + plugin d'interface** : `main.cpp` démarre `PlayerEngine`
  puis charge un plugin (`createPlugin` / `destroyPlugin`, `core/plugin_loader`).
- Moteur : `core/` et `src/` (CD, audio, spectre, MusicBrainz, Bluetooth, IR).
- Interface : `plugins/host_style/` (hôte), `style/` (contrat, moteur, surface,
  sorties, adaptateurs), `styles/<id>/` (paquets de style). La logique du lecteur
  de CD est dans `plugins/common/cd/UiController` (testée sans fenêtre).

## Règles
- Linux et Windows partagent les mêmes fichiers. Les différences passent par
  `#if CDP_*` (`core/platform.h`, macros toujours à 0 ou 1) et les options CMake.
- Étendre `IPlayerEngine` / `IInterfacePlugin` en ajoutant des méthodes en fin
  de classe avec une implémentation par défaut.
- Arrêt : `engine.stop()` et effacement du callback **avant** de détruire le
  plugin et de décharger sa bibliothèque.

## Protocole de commandes
`d e p s n b` (disque et lecture), `T I O X P` (Bluetooth), `l v c`
(apprentissage IR), `w` (Power de la télécommande, relayé à l'interface).
`+ - m` sont sans effet. Sélection Bluetooth : `selectBluetoothDevice()`, pas
de lettre. `CD_INSERTED` puis `CD_METADATA` (après le réseau si absent du cache).

## Construire et tester
Voir `docs/README_BUILD.md`. Tests : `ctest --preset <preset>`.
