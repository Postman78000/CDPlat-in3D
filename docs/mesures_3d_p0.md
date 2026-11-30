# Interface 3D : rapport de mesures (phase P0)

**État : incomplet.** Seules les machines de développement ont été mesurées.
Les cartes cibles restent à mesurer et les décisions du cahier des charges
(§11, P0) restent à prendre.

## Mesures disponibles

| Machine | GPU / pilote | Niveau | Génération | Démarrage (médiane) | Rendu |
|---|---|---|---|---|---|
| PC Windows 11 | GeForce GTX 1060, ANGLE sur Direct3D 11, OpenGL ES 3.0 | haut, MSAA 4× | 170 ms | 0,5 ms (p95 1,2 ms) | 18 tests sur 18 |
| WSL Debian 13 x86_64 | Mesa 25.0 `llvmpipe` (**rendu logiciel**), OpenGL ES 3.2 | haut | 151 ms | non représentatif | 18 tests sur 18 |

La génération sous WSL et sous Windows ne dit rien du Raspberry Pi 3.

Budgets vérifiés par `test_gles_render` (sur PC) :

| Mesure | Obtenu | Budget du niveau |
|---|---|---|
| Niveau bas : appels de dessin | 26 | ≤ 40 |
| Niveau bas : sommets | 2 980 | ≤ 30 000 |
| Niveau bas : mémoire GPU estimée | 2,8 Mo | ≤ 24 Mo |
| Niveau haut : appels de dessin (popup PIN, cas le plus chargé) | 53 | libre |
| Niveau haut : mémoire GPU estimée | 15 Mo | ≤ 128 Mo |

Charge CPU, plugin dans `plugin_harness` sur le PC, en pourcentage d'un cœur :
environ 5 à 8 % avec la dérive du parallaxe au niveau haut, 0 à 7 % pendant le
défilement, 0 à 10 % appareil éteint. Mesures courtes (3 s) et dispersées, qui
incluent le banc de test : elles ne valident pas l'objectif « ≤ 2 % au repos sur
Raspberry Pi 3 » (§7.7).

## Procédure sur une carte

1. Compiler ([README_BUILD.md](README_BUILD.md), section « Interface 3D »).
2. Lancer `cdplayer --ui 3d --debug-fps -v`, avec `--quality low` sur Raspberry
   Pi 3 et Orange Pi PC. Sans session graphique, ajouter
   `SDL_VIDEO_DRIVER=kmsdrm`.
3. Mettre sous tension, lire un CD pendant au moins 2 minutes, ouvrir la popup
   Bluetooth.
4. Relever la surimpression et les lignes `[GLES]` de
   `~/.cache/cdplat-in3d/runtime.log` : pilote vidéo, `GL_VENDOR`,
   `GL_RENDERER`, `GL_VERSION`, mode d'affichage, durée de génération, mesure de
   démarrage, résumé écrit chaque minute.
5. Rendu hors écran : `./test_gles_render --quality low --output captures`
   (les comparaisons aux références ne valent qu'au niveau haut).

## À remplir

| Carte | Affichage | Pilote | `GL_RENDERER` | Génération | img/s | p95 | CPU au repos | Remarques |
|---|---|---|---|---|---|---|---|---|
| Raspberry Pi 3 | Wayland | | | | | | | |
| Raspberry Pi 3 | DRM/KMS | | | | | | | |
| Orange Pi PC (armhf) | Wayland | | | | | | | |
| Orange Pi PC (armhf) | DRM/KMS | | | | | | | |
| Orange Pi 4 Pro | DRM/KMS | propriétaire | | | | | | EGL sur GBM : oui / non |
| Raspberry Pi 4 / 5 | Wayland | | | | | | | |

Orange Pi 4 Pro : noter les versions exactes de l'image, du noyau et du pilote.
Si le backend `kmsdrm` de SDL échoue, relever les plateformes EGL disponibles
(§8.2) : le module EGL de secours pour `fbdev` ou la plateforme « null » **n'est
pas écrit**.

## Décisions à prendre

- [ ] Budgets confirmés ou ajustés
- [ ] Plateforme EGL de l'Orange Pi 4 Pro
- [ ] Mode d'affichage par défaut sur chaque carte
