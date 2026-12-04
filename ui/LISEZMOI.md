# Interface de CDPlat-in3D : le dossier `ui/`

Tout ce que l'interface 3D affiche (mises en page, couleurs, textures, icônes, police, textes,
raccourcis clavier, durées) est écrit ici, pas dans le code C++. `cdpack` emballe ce dossier en
`interface.cdpack`, que le programme lit au démarrage. Modifier l'apparence ne demande donc **pas** de
recompiler le programme.

## Arborescence

| Chemin | Contenu |
|---|---|
| `manifest.json` | Langues, langue par défaut, fichiers d'entrée de chaque appareil. `version` est ajoutée à l'emballage. |
| `appareils/<cd\|tuner\|usb>/standard.json`, `compact.json` | Mise en page de l'appareil (format standard et compact). |
| `appareils/<appareil>/scene.json` | Réglages 3D de l'appareil (matières, relief, instruments, animations). |
| `commun/` | Réglages partagés : `camera`, `sequences`, `pile`, `qualite`, `finitions`, `clavier`, `delais`, `scene` (profondeurs et couleurs nommées), `textures`, `icones`, `polices`. |
| `images/{textures,effets,icones}` | Images PNG citées par les JSON. |
| `polices/` | Police DejaVu Sans Mono (et sa licence) et la matrice 5×7 de l'afficheur. |
| `messages/<langue>.json` | Tous les textes, une clé par texte. |
| `schemas/` | Schémas JSON (`<chemin>.schema.json`) : tous les champs sont obligatoires. Non emballés. |
| `LISEZMOI.md` | Ce fichier, non emballé. |

## Conventions

- JSON en UTF-8 sans BOM ; clés en français, ce sont celles déjà en usage dans chaque fichier.
- **Aucune valeur par défaut dans le code** : un champ absent est une erreur, avec le fichier, le
  chemin du champ et la valeur attendue. Les champs commençant par `_` (ex. `_commentaire`) sont des notes.
- Unités : positions et tailles de mise en page en pixels de la scène (1024 × 600 en standard),
  angles en degrés, durées en millisecondes, couleurs `[r, v, b]` en octets (0-255) pour les
  finitions et en flottants (0-1) dans `commun/scene.json`, `#rrggbb` là où le schéma le dit.
- Un fichier est cité par son **chemin logique** relatif à `ui/`, en `/`, sans `..`.
- Un texte visible est une **clé de message** : dans une mise en page, `"@tuner.afficheur.hd"`.
  Les clés `journal.*` sont les lignes du journal.
- Un élément est lié à une fonction par son champ `commande` uniquement. Les commandes (et les
  types d'éléments) sont fixées par le code ; en ajouter une demande de recompiler.

## Vérifier, emballer, essayer

```text
cdpack check ui                         # valide le dossier (schémas, références, messages, textes)
cdpack build ui -o interface.cdpack --version <x.y.z> --key <clé>   # emballe et signe
cdpack list interface.cdpack            # contenu et empreintes
cdplayer --ui-source ui                 # lit le dossier directement, sans pack ni signature
```

Avec `--ui-source`, le programme **surveille le dossier** : une modification enregistrée est relue
au bout de 300 ms. **Ctrl+R** force la relecture (avec un pack aussi). Une source invalide est refusée,
l'interface en cours reste affichée et l'erreur est écrite dans le journal. Après un rechargement, le
lecteur de CD garde son état ; le tuner et le lecteur USB sont recréés (lecture arrêtée). Un changement de
format (standard/compact) demande de relancer.

## Recettes

**Changer une couleur de finition** : `commun/finitions.json`, champs de la finition (`base`,
`reflets`, `encre`...), puis Ctrl+R.

**Ajouter une finition** : ajouter son objet dans `commun/finitions.json` et ses images de métal dans
`images/textures` (déclarées dans `commun/textures.json`) ; `--finish <nom>` l'accepte aussitôt. Le
setup Windows garde sa propre liste de finitions proposées à l'installation.

**Ajouter ou changer une icône** : déposer le PNG dans `images/icones`, l'ajouter au jeu de
`commun/icones.json` (`nom`, `image`). Le nom doit être connu du code pour être utilisé par un appareil.

**Ajouter une langue** : créer `messages/<code>.json` avec **les mêmes clés et les mêmes `{paramètres}`**
que `fr.json` (une clé absente est lue en français, avec un avertissement), ajouter le code à `langues`
dans `manifest.json`. Choix de la langue, par priorité : `--lang`, `CDPLAT_IN3D_LANG`, réglage
d'installation, langue du système, `langue_par_defaut`. Les afficheurs matriciels n'affichent que
l'ASCII : un texte `*.afficheur.*` doit se translittérer (accents retirés).

**Changer une touche du clavier** : `commun/clavier.json`, par appareil puis par contexte
(`principal`, `ctrl`, `debug`...) : commande → noms de touches (`KeyboardEvent.key`).

**Changer une durée** : `commun/delais.json` (durées d'affichage et pas des contrôleurs).

## Modifier l'interface d'un programme installé

Le programme publié n'accepte qu'un pack **signé par la clé officielle** de l'auteur. Pour essayer une
modification sur une installation : utiliser `--ui-source` (aucune signature requise, développement
seulement). Pour la diffuser, refaire le pack et le faire signer par l'auteur.
