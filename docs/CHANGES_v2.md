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
| D7 | À faire (P4, plugin web) |
| D8 | Corrigé (P0) |
| D9 | Hors périmètre (code mort du plugin legacy) |
| D10 | Corrigé (P0) |
| D11 | Côté moteur : corrigé (P2). Pochette : à faire (P4) |
| D12 | Corrigé (P0) |
| D13 | Corrigé (P0) |
| D14 | À faire (P4) |
| D15 | Corrigé (P1) |
| D16 | Sans objet pour le plugin web ; inchangé dans le plugin legacy |
| D17 | Découvert en P2, corrigé (P3) : `selectBluetoothDevice()` |
| D18 | Découvert et corrigé (P2) |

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

## Non vérifié
- **Lecture de CD sous Windows** : l'accès au lecteur brut a été refusé
  (erreur 5) sur la machine de développement, avec un compte non élevé. À tester
  avec `cd_probe.exe` depuis un terminal ordinaire, puis administrateur.
- **Lecture de CD sous Linux** : pas de lecteur dans la VM.
- **Sortie audio** (ALSA et miniaudio) : aucun son n'a été joué.
- **Bluetooth, IR** : compilés, jamais exécutés sur du matériel.
- **Linux x86_64 via CMake** : paquets `-dev` absents de la VM.
