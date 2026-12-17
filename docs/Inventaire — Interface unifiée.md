# Inventaire des maquettes face au programme (lot 1, #42)

Relevé sur les 10 styles et les vues du programme. « Présent » : la donnée ou la commande existe déjà.
« Partiel » : elle existe pour une partie des sources. « Absent » : à développer ou à masquer.

## 1. Données affichées

| Élément | CD | Radio | USB | Styles | Remarque |
|---------|----|-------|-----|--------|----------|
| Artiste / station en grand, titre | présent | présent | présent | tous | |
| Album | présent | partiel | présent | tous | radio : seulement ce que la station envoie |
| Année | **absent** | **absent** | partiel | A, B, C, D, E, G, H, I, J | CD : à demander à MusicBrainz ; USB : lue dans les tags, pas encore transmise à l'écran |
| Genre | absent | présent | partiel | C, I | USB : dans les tags, pas transmis |
| Label (« RSO Records ») | absent | — | absent | C | |
| Mention « CD-TEXT » | **absent** | — | — | tous | le programme ne lit pas le CD-Text ; libellé à revoir |
| Pochette / logo | présent | présent | présent | tous | |
| Plage n/total, temps écoulé, durée, restant | présent | présent (direct) | présent | tous | |
| Format (16/44,1, AAC+ 128k, FLAC 24/96) | présent | présent | présent | tous | |
| « bit-perfect », « lecture sans pause » | non mesuré | — | non mesuré | C, D | |
| ReplayGain | — | — | présent | C, D | |
| Morceau suivant | présent | — | présent | C, D, E, J | |
| Titre précédent (« avant : … ») | — | **absent** | — | C, D, E, J | la radio ne garde pas d'historique |
| Tampon (« 12 s ») | — | partiel | — | A, C, D, E, G, H, J | connu en %, pas en secondes |
| Signal (« −48 dBm ») | — | partiel | — | H | qualité Wi-Fi en %, pas en dBm |
| Liste : plages / mémoires / à suivre | présent | présent | présent | A | |
| Cadran avec noms de stations | — | présent | — | F | |
| Forme d'onde du morceau | **absent** | — | **absent** | C | demande d'analyser le fichier ou le disque à l'avance |
| Spectre | présent | présent | présent | A, D, E, H, I, J | |
| Niveaux gauche/droite (vu-mètres, crêtes) | **absent** | présent | **absent** | B, C, D, G | mesure existante (`LevelMeter`) à brancher sur CD et USB |

## 2. Commandes

| Commande | CD | Radio | USB | Styles | Remarque |
|----------|----|-------|-----|--------|----------|
| Précédent, lecture/pause, suivant, arrêt | présent | présent | présent | tous | |
| Éjecter | présent | — | — | A, B, C, F | manque dans les autres styles |
| Volume, muet | présent | présent | présent | partout sauf muet (A seul) | |
| Marche/arrêt, Bluetooth | présent | présent | présent | A (les deux), B (marche) | à ajouter discrètement ailleurs |
| Égaliseur | présent | présent | présent | A | à ajouter discrètement ailleurs |
| **Aléatoire, répétition** | **absent** | — | présent | A, B, C, F | le lecteur CD ne les a pas (les touches de télécommande existent) |
| **INTRO** (10 s de chaque plage) | **absent** | — | — | A | |
| Choisir une plage dans la liste | **absent** | présent | partiel | A, B | CD : précédent/suivant seulement |
| Avancer dans le morceau (barre) | absent | — | absent | — | les barres des maquettes sont en lecture seule |
| Rechercher, pays, genre | — | présent | — | A | à ajouter ailleurs |
| Mémoires (présélections) | — | présent (8) | — | A (4), B (8) | |
| « FAVORI » / ♥ | — | = mémoire | — | B, C, F | pas de liste de favoris distincte |
| « ENREG. » | — | = mémoriser | — | B, F | le voyant « record » actuel signale une station mémorisée |
| Dossiers | — | — | présent | A, B, F | |
| USB : « Favoris », « Récents » | — | — | **absent** | B | |

## 3. Écrans que les maquettes ne dessinent pas

Liste Bluetooth, code PIN, apprentissage de la télécommande, égaliseur, pays et recherche de stations,
décodeur AAC, choix de la clé ou du dossier, navigation artistes/albums, renommage, reprise de lecture,
erreurs, mise en veille, choix du style. **Proposition** : un jeu de fenêtres commun, habillé par les
couleurs et les polices du style.

## 4. Décisions

| Sujet | Décision (validée le 2026-12-16) |
|-------|----------|
| Aléatoire et répétition en CD | développés |
| Choix d'une plage CD dans la liste | développé |
| Vu-mètres gauche/droite en CD et USB | développés |
| Année | développée ; genre et label affichés seulement quand ils sont connus |
| Titre précédent en radio | développé (le dernier suffit) |
| Forme d'onde (style C) | remplacée par une barre de progression à la forme décorative fixe |
| « ENREG. » et « FAVORI » | mémorisent la station ; pas d'enregistrement du son |
| Tampon et signal | valeurs mesurées (%), sans secondes ni dBm inventés |
| INTRO | masqué ou remplacé par « Éjecter » |
| Favoris et récents USB | masqués : les 8 touches montrent artistes ou dossiers |
| « CD-TEXT » | remplacé par la source réelle de la pochette ; pas de lecture du CD-Text |
