# Interface unifiée — maquettes

Un seul appareil, trois sources : CD audio, tuner webradio et musique numérisée (clé USB).
L'écran met en valeur l'artiste et l'album (CD, USB) ou la station (radio), affiche les
informations sur ce qu'on entend et anime les niveaux sonores.

Dix styles, chacun en **paysage** (1440 × 700) et en **portrait Android** (412 × 915) :

| | Style | Idée principale |
|---|---|---|
| A | Champagne | Suite des écrans actuels : grand afficheur bleu, spectre pleine largeur, liste des plages / mémoires / à suivre. |
| B | Anthracite | Afficheur ambre, deux VU-mètres à aiguille, rotacteur de source à trois positions, 8 présélections. |
| C | Galerie | La pochette en vedette, fond teinté par ses couleurs, crêtes-mètres et forme d’onde. |
| D | Scandinave audiophile | Façade blanc cassé et chêne clair, vu-mètres fins gradués en dB, gros bouton de volume en aluminium. |
| E | Japonais | Papier washi, bandeau indigo, touches kanji, ronds dans l’eau autour de la pochette, spectre en traits d’encre. |
| F | Rustique | Noyer et laiton, cadran crème avec aiguille, œil magique, grille en tissu, touches piano. |
| G | Art déco | Laque noire et or, soleil de rayons autour de la pochette, vu-mètre en gradins, boutons octogonaux. |
| H | Futuriste | Affichage tête haute cyan et magenta, spectre circulaire, anneaux tournants, cases de données. |
| I | American fifties | Juke-box et diner : ampoules en chenillard, étiquette manuscrite, panneau « Sélection », damier. |
| J | Zen | Eau et bambou : ronds dans l’eau autour de la pochette, bandeau vert, spectre en tiges de bambou, touches rondes. |

## Principes communs

- **Le grand titre change de rôle selon la source** : l'artiste en CD et en USB, la station en radio
  (avec le titre diffusé en dessous).
- **La pochette ou le logo est toujours au même endroit** : CD-Text ou base en ligne pour le CD,
  `cover.jpg` du dossier pour l'USB, logo de la station pour la radio.
- **Les commandes de lecture restent fixes** ; seules les touches de fonction changent d'étiquette
  (ex. « Intro » en CD, « Pays » en radio, « Dossier » en USB).
- En radio, la barre de progression est remplacée par une indication « en direct » et le tampon.

## Contenu du dossier

- `index.html` — galerie des 20 écrans ; ouvrir dans un navigateur.
- `ecrans/` — chaque écran en page HTML autonome. Le sélecteur de source est cliquable et les
  animations tournent. On peut forcer la source au chargement : `?mode=cd`, `?mode=radio` ou `?mode=usb`.
- `apercus/` — capture PNG de chaque écran.
- `polices/` — polices utilisées (libres, Google Fonts / Fontsource), pour un affichage hors ligne.
- `sources/` — fichiers d'origine de l'éditeur de maquettes (`*.dc.html`).

Les pochettes sont des emplacements colorés et les morceaux sont des exemples de démonstration.

Maquettes éditables en ligne : https://claude.ai/artifact/TCoNoiaHEJtwfUB4RLqpfv
