# Interface 3D : état de réalisation

Référence : [CDC_migration_interface_3D.md](CDC_migration_interface_3D.md).
Mesures : [mesures_3d_p0.md](mesures_3d_p0.md).

## Avancement par phase

| Phase | État | Ce qui manque |
|---|---|---|
| P0 – Prototype et mesure | **Non terminée** | Mesures sur les cartes et décisions écrites. Le plugin complet sert de prototype |
| P1 – Socle | Écrite, validée sur PC | Build armhf et paquets `.deb` non essayés |
| P2 – Moteur | Écrite, validée sur PC | — |
| P3 – Génération | Écrite, validée sur PC | Objectif « ≤ 500 ms sur Pi 3 » non mesuré |
| P4 – Widgets | Écrite, validée sur PC | **Captures à faire valider** (`tests/references/3d/`) |
| P5 – Popups | Écrite, validée sur PC | Recette manuelle §9.2 sur matériel |
| P6 – Animations | Écrite, testée sans écran (`test_anim`) | Appréciation visuelle des animations en mouvement ; latence §7.7 non mesurée |
| P7 – Finition | **Partielle** | Réglages par cible, installeur NSIS et publication non essayés, version 3.0.0 non attribuée (les critères §9.3 dépendent du matériel) |

Le cahier des charges demande une branche et une pull request par phase. La
réalisation tient sur une seule branche, `feature/3d-interface-native`.

Conformément au §3.4, `--ui auto` est déjà le mode par défaut : la 3D est tentée
d'abord, avec repli sur la 2D. À garder en tête avant de distribuer un paquet,
puisque le §11 prévoit que la 3D ne devienne la norme qu'à la fin de P7.

## Vérifié

- Windows 11 (MSVC `/W4`, sans avertissement) : 18 tests sur 18.
- WSL Debian 13 x86_64 (GCC `-Wall -Wextra`, sans avertissement dans le code du
  projet) : 18 tests sur 18, shaders compilés par Mesa, images à moins de 2
  niveaux sur 255 des références produites avec ANGLE. SDL3 compilée depuis les
  sources ; GLM fourni par les en-têtes de vcpkg (`-DCDP_GLM_INCLUDE_DIR`).
- Compilation croisée arm64 : réussie (sans l'interface web, faute de WebKitGTK
  arm64 sur la machine). Le plugin 3D n'est lié ni à `libEGL` ni à `libGLESv2`.
  Rien n'a été **exécuté** en arm64.
- `cmake --install` : le paquet Windows démarre avec un `PATH` réduit au système ;
  l'arborescence Linux résout la SDL3 livrée.
- Repli 2D : pilote vidéo sans OpenGL (`SDL_VIDEO_DRIVER=dummy`) → interface web
  en `auto`, arrêt avec code 1 en `3d`.
- `test_gles_plugin` : événements souris, tactiles et clavier injectés dans la
  boucle du plugin, commandes vérifiées jusqu'au moteur factice.

## Non vérifié

- Aucune carte cible : Raspberry Pi 3, 4, 5, Orange Pi PC, Orange Pi 4 Pro.
- Wayland, DRM/KMS, service systemd, pilote propriétaire, écran tactile réel.
- Clics d'une vraie souris et d'une vraie fenêtre (les événements du test sont
  injectés dans SDL).
- Lecture d'un vrai CD avec pochette dans l'interface 3D (le décodage de la
  pochette du plugin n'est exercé par aucun test).
- Compilation armhf (dépendances `:armhf` absentes de la machine), `build_deb.sh`,
  installeur NSIS, `publish_windows.ps1`.
- Perte réelle du contexte graphique (seule la recréation des ressources est
  testée) et dégradation automatique de la qualité en conditions réelles.

## Écarts par rapport au cahier des charges

| Sujet | Cahier des charges | Réalisation | Raison |
|---|---|---|---|
| Parallaxe (§4.3) | Rotation autour du centre | Caméra à axe décalé : l'œil se déplace, le plan de la façade reste fixe | Une rotation, même de 4°, déplacerait la façade de quelques pixels, contre l'exigence « au pixel près » du §3.3 |
| Chargeur OpenGL (§3.2) | glad | Chargeur propre au projet (`render/gl.h`) | Une cinquantaine de fonctions ; aucun code généré à maintenir |
| Textures procédurales (§7.3) | Rendu GPU hors écran | Calcul par le processeur | Résultat identique sur tous les GPU, testable sans écran. Durée à mesurer sur Pi 3 |
| Icônes | Tracés de type SVG | Formes définies par distance signée | Anticrénelage et halo directs |
| Points des LCD (§4.4) | Arrondi dans le shader | Arrondi au dessin de la texture ; le halo reste dans le shader | Même rendu, shader plus léger |
| Texte des popups (§4.5) | Atlas TrueType | Chaque libellé est dessiné dans sa texture | Plus simple ; quelques libellés seulement |
| Égaliseur | 14 colonnes | Valeur de `ressources.json`, soit **16** colonnes | La 2D lit déjà ce fichier ; le chiffre 14 du §2.2 et du §4.4 est à corriger |
| Façade (§4.1) | Non décrits | Tiroir « COMPACT disc » et quatre vis, repris de `boitier.png` ; réglables dans `scene3d.facade` | Fidélité à l'appareil |
| Voyants (§6) | Exemple : marche/arrêt rouge | Tous cyan, teinte des PNG `_on` (§4.2) | Réglable par `scene3d.buttons` |
| `--screenshot` (§7.4) | Option | Dans le plugin et dans `cdplayer` ; capture après 1,5 s | — |
| Cadence | Synchronisation verticale | Limite ajoutée à 62 images/s, et 31 pour la dérive au repos | Sans elle : plus de 100 % d'un cœur quand la synchronisation ne bloque pas |
| `core/plugin_loader.cpp` | Non cité | Recherche des DLL aussi à côté de `cdplayer.exe` | Sans cela, le paquet installé ne trouvait pas `SDL3.dll` |

## Point à juger à l'écran

De face, avec les valeurs du cahier des charges (focale longue, ±3° de
parallaxe), le relief se lit surtout par les ombres, les chanfreins et
l'enfoncement des boutons. Le décalage dû au parallaxe est de l'ordre du pixel.
Pour un effet plus marqué : augmenter `scene3d.camera.parallax_yaw_deg`,
`parallax_pitch_deg` et `pitch_deg`, ou `button_defaults.height`.

## Hors de ce lot

- Lecture LIRC du récepteur infrarouge de l'Orange Pi PC (§1.5).
- Module EGL de secours pour l'Orange Pi 4 Pro (§8.2), à écrire seulement si le
  backend `kmsdrm` de SDL ne fonctionne pas avec le pilote propriétaire.
