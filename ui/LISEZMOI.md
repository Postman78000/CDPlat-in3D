# Textes et réglages partagés de CDPlat-in3D : le dossier `ui/`

Les textes, les raccourcis clavier, les durées et la description des appareils sont écrits ici, pas
dans le code C++. `cdpack` emballe ce dossier en `interface.cdpack`, que le programme lit au démarrage.
L'apparence, elle, est dans les paquets de style (`styles/`).

## Arborescence

| Chemin | Contenu |
|---|---|
| `manifest.json` | Langues, langue par défaut, fichiers d'entrée. `version` est ajoutée à l'emballage. |
| `appareils/cd/standard.json` | Commandes et géométrie logique du lecteur de CD, télécommande. Copié aussi en `styles/commun/cd.json`. |
| `appareils/tuner/standard.json` | Bande, genres, réglages audio et annuaire des web radios. |
| `appareils/tuner/scene.json` | Instruments du tuner. |
| `commun/clavier.json`, `commun/delais.json` | Raccourcis clavier ; durées et pas des contrôleurs. |
| `messages/<langue>.json` | Tous les textes, une clé par texte. |
| `schemas/` | Schémas JSON (`<chemin>.schema.json`). Non emballés. |

## Vérifier, emballer, essayer

```text
cdpack check ui                         # valide le dossier (schémas, références, messages)
cdpack build ui -o interface.cdpack --version <x.y.z> --key <clé>   # emballe et signe
cdpack list interface.cdpack            # contenu et empreintes
cdplayer --ui-source ui                 # lit le dossier directement, sans pack ni signature
```

## Recettes

**Ajouter une langue** : créer `messages/<code>.json` avec **les mêmes clés et les mêmes `{paramètres}`**
que `fr.json` (une clé absente est lue en français, avec un avertissement), ajouter le code à `langues`
dans `manifest.json`. Choix de la langue, par priorité : `--lang`, `CDPLAT_IN3D_LANG`, réglage
d'installation, langue du système, `langue_par_defaut`. Les afficheurs matriciels n'affichent que
l'ASCII : un texte `*.afficheur.*` doit se translittérer (accents retirés).

**Changer une touche du clavier** : `commun/clavier.json`, par appareil puis par contexte
(`principal`, `ctrl`, `debug`...) : commande → noms de touches.

**Changer une durée** : `commun/delais.json`.

## Programme installé

Le programme publié n'accepte qu'un pack **signé par la clé officielle** de l'auteur.
