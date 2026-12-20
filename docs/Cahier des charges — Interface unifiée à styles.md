# Cahier des charges — Interface unifiée à styles

Version cible : **4.0.0** (refonte). Maquettes de référence : [maquettes/interface-unifiee](maquettes/interface-unifiee/index.html).

Ce cahier **remplace** les interfaces actuelles et les cahiers qui les décrivent (migration 3D, tuner 3D,
format compact et mode pile, façade 3D du lecteur USB). Les règles de fonctionnement des appareils
(lecture, stations, bibliothèque USB, sources, Bluetooth, reprise) restent valables.

## 1. Besoin

Les interfaces actuelles ne conviennent pas : trop de retouches successives, résultat insatisfaisant.
Elles sont remplacées par **une interface unique**, déclinée en **styles**.

## 2. Principes

- **Un seul appareil** à l'écran avec trois sources : CD, webradio, fichiers USB. Le style est commun aux
  trois ; chaque source n'apporte que de légères adaptations (contenu de l'afficheur, liste, touches
  propres à la source).
- **Deux dispositions par style** : paysage et portrait. Aucune autre variante par appareil ou par écran.
- **Plus de superposition** d'appareils (mode pile), plus de format compact.
- **Plus d'animations 3D** : ni séquence de démarrage, ni tiroir, ni disque, ni caméra, ni transition.
  Les animations 2D présentes dans les maquettes (spectre, vu-mètres, ondes, chenillard, œil magique,
  anneaux…) font partie du style et sont reproduites.
- Les **anciennes interfaces sont obsolètes** et retirées.

## 3. Styles

| Id | Style | Signature | Particularités à reproduire |
|----|-------|-----------|-----------------------------|
| A | Champagne (**style par défaut**) | façade champagne, afficheur bleu matriciel | spectre pleine largeur, liste plages / mémoires / à suivre, touches de fonction à voyant, curseur de volume |
| B | Anthracite | métal sombre, afficheur ambre | deux vu-mètres à aiguille avec témoin de crête, rotacteur de source à 3 positions, 8 présélections, voyants Wi-Fi/flux/lecture |
| C | Galerie | pochette en vedette, fond teinté par la pochette | crêtes-mètres, forme d'onde de progression, étiquettes d'information |
| D | Scandinave audiophile | blanc cassé et chêne clair | vu-mètres fins gradués en dB, bouton de volume en aluminium, volume en dB |
| E | Japonais | papier washi, bandeau indigo | touches kanji sous-titrées, ronds dans l'eau, spectre en traits d'encre |
| F | Rustique | noyer et laiton | cadran à aiguille avec noms de stations, œil magique, grille en tissu, touches piano |
| G | Art déco | laque noire et or | soleil de rayons autour de la pochette, vu-mètre en gradins, touches octogonales, chiffres romains |
| H | Futuriste | cyan et magenta | spectre circulaire, anneaux tournants, cases de données |
| I | American fifties | juke-box et diner | chenillard d'ampoules, étiquette manuscrite, panneau « Sélection », damier |
| J | Zen | eau et bambou | ronds dans l'eau autour de la pochette, bandeau vert, spectre en tiges de bambou, touches rondes |

## 4. Plateformes et modes d'affichage

| Système | 2D | 3D | Choix du mode |
|---------|----|----|---------------|
| Windows | oui | oui | à l'installation |
| Linux (PC) | oui | oui | à l'installation |
| Android | oui | oui | au premier lancement (pas d'installateur) |
| Raspberry Pi (framebuffer) | oui | non | aucun |

- **2D** : reproduction **fidèle** des maquettes (géométrie, couleurs, polices, comportement).
- **3D** : même disposition et même style, avec relief, matières et éclairage ; l'aspect reste le plus
  proche possible de la maquette. Sans animation 3D.
- Le choix du mode est modifiable ensuite dans les réglages.

## 5. Choix du style

- À l'**installation** (avec aperçu de chaque style).
- À l'**écran**, par la **roue crantée** placée à côté de Marche, dans tous les styles (elle remplace l'appui long sur le fond) ; le
  changement est immédiat, sans redémarrage et sans interrompre la lecture.
- Le choix est mémorisé. Option de ligne de commande pour le forcer.

## 6. Architecture : styles découplés du programme

- Le moteur, les trois appareils et leur logique d'écran ne connaissent **aucun style**.
- Ils exposent un **contrat unique** : un état (textes, niveaux, spectre, pochette, liste, voyants,
  états des touches) et des commandes.
- Un **style est un paquet autonome** : description déclarative (disposition paysage et portrait),
  couleurs, polices, images, et au besoin sa **bibliothèque** de composants (boutons, afficheurs,
  indicateurs). Les composants utiles à plusieurs styles sont dans une **bibliothèque commune**.
- **Ajouter un style ne demande ni de modifier ni de recompiler le programme**, sauf composant
  entièrement nouveau, qui vit alors dans la bibliothèque de ce style.
- Un style absent, incomplet ou d'une version de contrat différente est refusé avec un message clair ;
  le style par défaut prend sa place.
- Le même paquet de style sert à tous les systèmes, en 2D comme en 3D.

## 7. Contraintes

- **Toutes les fonctions actuelles restent accessibles** dans chaque style, y compris celles qu'une
  maquette ne montre pas (Bluetooth, marche/arrêt, coupure du son, égaliseur, éjection, choix de la
  source USB et du dossier, liste et recherche des stations, code PIN, télécommande). Elles sont placées
  de la façon la plus discrète et la plus cohérente avec le style.
- **Toute taille d'écran** : les maquettes sont dessinées en 1440×700 (paysage) et 412×915 (portrait).
  La mise en page s'adapte aux autres proportions sans déformation ni bandes noires (zones extensibles).
- **Polices embarquées** avec leur licence : aucun téléchargement à l'exécution.
- **Raspberry** : écriture directe sur le framebuffer, sans OpenGL ; seules les zones modifiées sont
  redessinées ; cadence d'animation bornée, réglable pour les Pi Zero (#36).
- Fonctionnement identique à la souris, au toucher, au clavier et à la télécommande.
- Textes traduits (fr, en) par le mécanisme existant.

## 8. Réutilisation et retrait

**Conservé** : moteur (`core/`, `src/`), appareils et logique d'écran (contrôleurs CD, tuner, USB),
bascule de source (`SourceSwitcher`), pack d'interface, messages ; du travail 2D framebuffer : sortie
`/dev/fb0` et évènements tactiles, fenêtre SDL, composition par zones salies, choix d'après le mode
d'écran, décodage des pochettes, explorateur de dossiers, correctif Bluetooth PipeWire/PulseAudio.

**Retiré** : interface 3D actuelle et ses animations, mode pile et format compact, façades web 2D,
outil `export_2d` et composition à partir d'images exportées, anciens plugins framebuffer.

Le retrait se fait **après** que la nouvelle interface couvre les mêmes fonctions : la branche
principale reste utilisable à tout moment.

## 9. Décisions

Détail : [Inventaire — Interface unifiée](<Inventaire — Interface unifiée.md>).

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
| Présélections radio | 8 en mémoire, chaque style en montre autant qu'il peut |
| Finitions champagne, argent, noir, acajou | supprimées : le style les remplace |
| Commandes et fenêtres non dessinées | ajoutées discrètement ; jeu de fenêtres commun habillé par le style |
| Ordre de réalisation | socle, style A (Windows et Raspberry), autres styles, puis 3D |

## 10. Critères d'acceptation

1. En 2D, à 1440×700 et 412×915, chaque écran est conforme à son aperçu (comparaison d'images avec une
   tolérance définie au lot 1).
2. Les trois sources fonctionnent dans les dix styles, en paysage et en portrait.
3. Changer de style à l'écran ne coupe pas la lecture.
4. Un style d'essai ajouté par simple copie de dossier apparaît dans le choix, sans recompilation.
5. Sur Raspberry Pi 3, l'interface reste fluide et le son sans coupure.
