# Conception — contrat d'écran et paquets de style (lot 1, #42)

## 1. Vue d'ensemble

```text
moteur ─ contrôleurs (CD, radio, USB) ─ adaptateurs ═ CONTRAT ═ moteur de style ─ surface 2D / 3D
                                                          │
                                            paquet de style (données + composants)
```

- Les contrôleurs actuels (`UiController`, `RadioUiController`, `UsbController`) sont conservés tels quels.
- Un **adaptateur** par source traduit sa vue (`ViewState`, `RadioView`, `UsbView`) vers le contrat, et les
  commandes du contrat vers ses entrées (`UiInput`, `RadioInput`, `UsbInput`).
- Le **moteur de style** ne connaît que le contrat. Il est seul à dessiner et à recevoir le toucher.

## 2. Contrat

### 2.1 État : des champs nommés

L'état est une table de champs typés (texte, nombre, booléen, liste, image, niveaux). Un style lie ses
éléments à un champ par son nom. Un champ absent ou vide masque l'élément : rien n'est inventé.

| Groupe | Champs |
|--------|--------|
| source | `source` (cd, radio, usb), `marche`, `etat` (arrêt, lecture, pause, chargement, erreur) |
| titres | `surtitre`, `principal` (artiste ou station), `titre`, `album`, `annee`, `genre`, `label` |
| plage | `numero`, `total`, `temps`, `duree`, `reste`, `progression`, `direct`, `tampon` |
| son | `format`, `replaygain`, `volume`, `muet`, `bluetooth`, `egaliseur` |
| images | `pochette` (avec son origine), `couleurs` (deux teintes tirées de la pochette) |
| niveaux | `spectre[]`, `niveau_g`, `niveau_d` (niveau efficace en dBFS, -40 à 0, avec l'inertie d'un vu-mètre ; fourni par l'hôte) |
| liste | `liste.info`, `liste[]` (numéro, texte, détail, courant) ; le titre de la liste appartient au style |
| radio | `memoires[8]`, `cadran.position`, `reseau`, `qualite`, `memorisee`, `precedent_titre` |
| lecture | `aleatoire`, `repetition` |
| divers | `message`, `suivant`, `voyants` |

`progression` vaut de 0 à 1. Les textes sont traduits avant d'arriver au style.

### 2.2 Commandes

`source.cd|radio|usb`, `precedent`, `lecture`, `suivant`, `arret`, `ejecter`, `marche`, `bluetooth`,
`egaliseur`, `muet`, `volume(valeur)`, `volume.pas(n)`, `aleatoire`, `repetition`, `liste.choisir(i)`,
`liste.defiler(n)`, `memoire(i)` (appui long : enregistrer), `parcourir`, `recherche`, `pays`, `genre`,
`dossier`, `station.pas(n)`, `style.choisir`, et pour les fenêtres `fenetre.choisir(i)`,
`fenetre.defiler(n)`, `fenetre.valider`, `fenetre.fermer`, `fenetre.saisie(texte)`, `fenetre.effacer`.

Le style envoie des appuis (début, fin, annulation) : l'appui long reste décidé par le contrôleur. Chaque
commande a un état (`disponible`, `active`, `clignote`) que le style affiche.

### 2.3 Fenêtres

Les fenêtres sont décrites par le contrat, pas par le style : **liste** (Bluetooth, pays, genre, clés,
navigation), **saisie** (recherche, renommage), **clavier numérique** (code PIN), **message** (erreur,
décodeur, reprise, télécommande). Le moteur les dessine avec les couleurs et polices du style ; un style
peut en remplacer l'habillage. L'égaliseur est un écran à part, habillé de la même façon.

## 3. Paquet de style

```text
styles/champagne/
  style.json        identité, version du contrat, couleurs, polices, composants utilisés
  paysage.json      disposition 1440 × 700
  portrait.json     disposition 412 × 915
  images/  polices/  apercu.png
  lib/              facultatif : composants compilés propres au style
```

### 3.1 Disposition

Un arbre de **boîtes** (rangée, colonne, empilement) avec tailles fixes, proportionnelles et extensibles,
à la manière des maquettes, qui sont elles-mêmes en boîtes flexibles. L'écran réel est mis à l'échelle
puis l'espace en trop va aux boîtes extensibles : ni déformation, ni bandes noires.

Chaque élément a un type, un lien vers un champ ou une commande, un habillage, et éventuellement une
condition (`si: source == radio`). C'est ainsi que passent les « légères adaptations » par source.

### 3.2 Composants communs

| Famille | Composants |
|---------|------------|
| Fond et forme | rectangle arrondi, dégradé, ombre, trame, image, tracé vectoriel |
| Texte | texte (défilement, coupure), texte matriciel, icône vectorielle |
| Commandes | touche, touche à voyant, sélecteur de source, curseur, bouton rotatif |
| Indicateurs | voyant, spectre (barres, circulaire, traits), vu-mètre à aiguille, crêtes-mètre, barre de progression, cadran |
| Données | liste, pochette, étiquettes |

Propriétés ajoutées avec le style Galerie :

| Propriété | Sur | Effet |
|-----------|-----|-------|
| `teinte: true` | un élément à `fond` en dégradé | la première couleur vient de la pochette (moyenne assombrie) ; sans pochette, celle du style |
| `champ`, `echelle: [[de, 0], [à, 1]]` | `progression` | crête-mètre : barre de niveau découpée par `segments`, colorée par `paliers` |
| `nombre` | `progression` sans `champ` | forme d'onde décorative fixe ; `progression` colore la partie jouée |

Ajouts avec le style Rustique :

| Élément | Effet |
|---------|-------|
| `cadran` | graduation et aiguille ; à la radio, stations réparties sur la bande (`cadran.position`), sinon temps de la plage (`progression`) ; `couleurActive` : aiguille |
| `oeil` | œil magique : le secteur sombre (`couleurSecondaire`) se referme quand `niveau_g` ou `niveau_d` monte |
| `trame: [fil, pas, couleur, "croisee"]` | fils croisés en diagonale (toile de haut-parleur) au lieu de lignes horizontales |

Ajouts avec le style Art déco :

| Élément ou propriété | Effet |
|----------------------|-------|
| `coupe` | pans coupés à la place des coins arrondis |
| `bord: [épaisseur, couleur]` | filet autour de l'élément |
| `gradins` | vu-mètre en marches : `niveau_g` monte de la gauche vers le milieu, `niveau_d` de la droite |
| `{numero:romain}` | nombre en chiffres romains dans un texte |

Ajouts avec le style Futuriste :

| Propriété | Effet |
|-----------|-------|
| `couronne` | sur un `spectre` : rayons disposés en cercle ; la valeur est le rayon intérieur, en part du rayon |
| `biais` | bords latéraux en biais (parallélogramme) |
| `majuscules` | texte affiché en majuscules, accents compris |

Ajouts avec le style Années 50 :

| Élément ou propriété | Effet |
|----------------------|-------|
| `ampoules` | guirlande : une ampoule sur quatre allumée, avance d'un cran par seconde de lecture |
| `teintes` | sur un `spectre` : couleurs qui se suivent par groupes de trois barres |

Ajout avec le style Zen :

| Élément | Effet |
|---------|-------|
| `ondes` | ronds dans l'eau qui naissent au centre, s'élargissent et s'effacent pendant la lecture (dix images par seconde) |

Les animations des maquettes sont des propriétés déclarées (rotation, pulsation, onde, chenillard) avec
durée et décalage.

### 3.3 Composants propres à un style

Deux niveaux, dans cet ordre de préférence :

1. **Composition** : un composant fait d'éléments communs, décrit en JSON dans le paquet. Il couvre la
   plupart des cas et fonctionne partout sans compilation.
2. **Bibliothèque** (`lib/`) : pour un dessin impossible à composer (œil magique, soleil de rayons).
   Interface C stable et versionnée : le programme donne au composant une surface de dessin et ses champs,
   le composant ne voit rien d'autre du programme. Une bibliothèque est compilée par système (Windows,
   Linux, Android, ARM).

Un composant utile à un deuxième style est déplacé dans la bibliothèque commune.

### 3.4 Chargement et sécurité

- Les styles livrés sont dans le pack signé.
- Un style ajouté par l'utilisateur est un dossier : **données seulement**. Une bibliothèque n'est chargée
  que si elle est signée par la clé de l'auteur, car elle exécute du code.
- Contrôle au chargement (schémas, champs et commandes connus, ressources présentes, version du contrat) ;
  en cas d'échec, message et retour au style par défaut.
- `cdpack check` vérifie un style ; `--ui-source` le recharge à chaud comme aujourd'hui.

## 4. Dessin

- Un seul moteur de dessin 2D, logiciel, pour Windows, Linux, Android et le framebuffer : mêmes pixels
  partout, et la comparaison avec les aperçus se fait sans écran.
- Repris de la branche 2D : surface à zones salies, sorties fenêtre et `/dev/fb0`, tactile.
- À ajouter : formes anticrénelées, dégradés, ombres, rotation d'images, texte TrueType (`stb_truetype`,
  déjà utilisé par la 3D) avec police de secours pour le japonais.
- Sur un écran `/dev/fb0` de 16 bits, un tramage ordonné évite les anneaux dans les dégradés.
- Les fonds et ombres sont calculés une fois ; seuls les éléments changeants sont redessinés (Raspberry).
- **3D (#46)** : la même disposition, chaque élément recevant une hauteur et une matière ; le texte et les
  indicateurs sont des images du moteur 2D posées sur les faces.

## 5. Découpage du code

```text
style/contrat/     champs, commandes, fenêtres
style/adaptateurs/ cd, radio, usb
style/moteur/      chargement, disposition, composants, animations
style/surface/     dessin 2D et sorties
styles/<id>/       les paquets
```

Les adaptateurs ne connaissent aucun style ; le moteur ne connaît aucun contrôleur. Les deux se testent
séparément, sans affichage.

## 6. Ordre de réalisation

1. Contrat et adaptateurs, avec tests.
2. Surface de dessin et texte.
3. Moteur de disposition et composants nécessaires au style A.
4. Chargement, contrôle et comparaison avec les aperçus ; style d'essai.
