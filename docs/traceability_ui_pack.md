# Matrice de traçabilité du pack d'interface

Exigence → tests automatiques (`ctest`) et scénarios manuels (§12 du cahier des charges).
Fichier généré : `python tools/gen_traceability.py` (ne pas le modifier à la main ;
`--check` vérifie qu'il est à jour). Les tests se déclarent par la ligne « Exigences
couvertes » de leur en-tête et par les identifiants cités dans leur code.

| Exigence | Intitulé | Tests automatiques | Scénarios manuels | Autre vérification |
| --- | --- | --- | --- | --- |
| EF-DIV-01 | — `CameraConfig`, `SequenceConfig` et les réglages de pile (pas entre appareils, pieds, ca | — | — |  |
| EF-DIV-02 | (Q8) — `commun/clavier | — | — |  |
| EF-DIV-03 | — `commun/qualite | — | — |  |
| EF-FIN-01 | — `finishStyle()` lit `commun/finitions | — | — |  |
| EF-FIN-02 | — La liste des finitions vient du JSON | — | — |  |
| EF-FRT-01 | — Va dans le pack **toute valeur dont le changement modifie ce que l'utilisateur voit ou l | — | — |  |
| EF-FRT-02 | — Reste dans le code | — | — |  |
| EF-FRT-03 | — En cas de doute sur une valeur, appliquer le critère de l'EF-FRT-01 ; si le doute persis | — | — |  |
| EF-FRT-04 | (Q3, Q4) — Vont dans le pack, par appareil, les **durées d'affichage** : message, volume a | — | — |  |
| EF-ICO-01 | — Les trois atlas dessinés par le code (`iconAtlas`, `usbIconAtlas`, `radioIconAtlas`) son | — | — |  |
| EF-ICO-02 | — `commun/icones | — | — |  |
| EF-ICO-03 | — Les images sont produites **une fois** par un outil (`tools/export_icons`) qui appelle l | — | — |  |
| EF-JSON-01 | — Encodage UTF-8 sans BOM | `test_ui_pack_format.cpp` | — |  |
| EF-JSON-02 | — Unités, à rappeler en tête de chaque schéma | — | — |  |
| EF-JSON-03 | — Une ressource est désignée par son **chemin logique** (§5), relatif à la racine du pack | `test_ui_pack_format.cpp` | — |  |
| EF-JSON-04 | — Un texte visible est désigné par sa **clé de message**, préfixée par `@` : `"texte": "@c | `test_ui_messages.cpp` | — |  |
| EF-JSON-05 | — Les noms de champs restent ceux déjà en usage dans chaque fichier (`rect`, `commande`, ` | — | — |  |
| EF-JSON-06 | — Une valeur d'interface **n'a plus de valeur par défaut dans le code | — | — |  |
| EF-JSON-07 | — Exception : un champ peut rester facultatif si son absence a un sens **fonctionnel** doc | — | — |  |
| EF-JSON-08 | — Pour éviter les répétitions, un fichier peut déclarer des **valeurs communes** réutilisé | — | — |  |
| EF-JSON-09 | — Chaque fichier JSON a un schéma **JSON Schema 2020-12** dans `ui/schemas/` | — | — |  |
| EF-JSON-10 | — Les **énumérations fermées** viennent du programme : liste des **commandes** par apparei | — | — |  |
| EF-JSON-11 | — La validation a lieu **à l'emballage** (le pack n'est pas produit si un fichier est inva | `test_ui_pack_format.cpp` | — |  |
| EF-JSON-12 | — Les vérifications que JSON Schema ne sait pas faire sont codées dans l'outil et le charg | `test_ui_pack_format.cpp` | — |  |
| EF-JSON-13 | — Message d'erreur : **fichier, chemin JSON, valeur, attendu**, en français, une erreur pa | `test_ui_pack_errors.cpp` | — |  |
| EF-LIA-01 | — Un élément est lié à une fonction **uniquement par son champ `commande` | — | — |  |
| EF-LIA-02 | — Sans recompiler, on peut | — | — |  |
| EF-LIA-03 | — Il faut recompiler pour : une **nouvelle commande**, un **nouveau type d'élément** ou un | — | — |  |
| EF-LIA-04 | — Le pointage (picking), les zones de clic et l'ordre de dessin se déduisent **uniquement | — | — |  |
| EF-LOAD-01 | — Une bibliothèque commune `plugins/common/ui_pack/` (espace de noms `cdpui::pack`, ou aut | — | — |  |
| EF-LOAD-02 | — Le service est ouvert **une fois** par l'hôte (`gles_host | `test_ui_reload.cpp` | — |  |
| EF-LOAD-03 | (D4) — Source de l'interface, par priorité | `test_ui_reload.cpp` | — |  |
| EF-LOAD-04 | ), seuls textes autorisés dans le code, en français et en anglais | `test_ui_pack_errors.cpp` | — |  |
| EF-LOAD-05 | — `format` du manifeste différent de celui que connaît le programme, ou `version` du pack | `test_ui_pack_errors.cpp` | — |  |
| EF-LOAD-06 | — Ce cas est différent du **repli actuel** vers l'interface web 2D quand la 3D est impossi | — | — |  |
| EF-LOAD-07 | ) suffit en développement | `test_ui_reload.cpp` | — |  |
| EF-LOAD-08 | — Le rechargement à chaud **n'est pas disponible** avec un pack (production) | — | — |  |
| EF-MEP-01 | — Les six fichiers de mise en page (CD, tuner, USB × standard, compact) passent dans `ui/a | — | — |  |
| EF-MEP-02 | — `radio_layout | — | — |  |
| EF-MEP-03 | — **Le lecteur de CD standard n'a aucune section `scene3d`** (rapport J0, §4) : ses formes | — | — |  |
| EF-PCK-01 | — Un outil en ligne de commande, `cdpack`, est compilé avec le projet (cible CMake) | `test_ui_pack_format.cpp` | — |  |
| EF-PCK-02 | — `ui/schemas/` et `ui/LISEZMOI | `test_ui_pack_format.cpp` | — |  |
| EF-PCK-03 | (D3) — Le pack est une **archive ZIP** standard nommée `interface | `test_ui_pack_format.cpp` | — |  |
| EF-PCK-04 | — Contenu : `manifest | `test_ui_pack_format.cpp` | — |  |
| EF-PCK-05 | — `index | `test_ui_pack_format.cpp` | — |  |
| EF-PCK-06 | — **Pack reproductible** : à contenu identique, le fichier produit est identique octet pou | `test_ui_pack_reproductible.cpp` | — |  |
| EF-PCK-07 | — Bibliothèque : **miniz** (vcpkg `miniz`, licence MIT), ajoutée à `vcpkg | — | — |  |
| EF-PCK-08 | — Une cible CMake `ui_pack` produit `${CMAKE_BINARY_DIR}/interface | — | — |  |
| EF-PCK-09 | ), lue par du code C++ de l'hôte web : **le JavaScript du web ne change pas | — | — |  |
| EF-PCK-10 | — `install()` installe `interface | — | — |  |
| EF-PCK-11 | — `publish_windows | — | — |  |
| EF-PCK-12 | — Le setup NSIS reprend le pack sans traitement particulier (listes de fichiers produites | — | — |  |
| EF-PCK-13 | — Paquet Debian (`tools/build_debian_ | — | — |  |
| EF-POL-01 | — DejaVu Sans Mono quitte `embedded | — | — |  |
| EF-POL-02 | — La police matricielle 5 × 7 de l'afficheur (`core/font5x7 | — | — |  |
| EF-POL-03 | — `commun/polices | — | — |  |
| EF-SCN-01 | — Les `constexpr` d'apparence de `radio_scene | — | — |  |
| EF-SCN-02 | — Les **littéraux numériques d'apparence** écrits dans les fonctions de dessin sont recens | — | — |  |
| EF-SCN-03 | — `AnimationConfig` (CD) a un équivalent explicite pour le tuner et l'USB dans leur `scene | — | — |  |
| EF-SCN-04 | — Une inscription, un libellé ou un repère **dessiné par une fonction dédiée** alors qu'il | — | — |  |
| EF-SCN-05 | (Q5) — **Pas d'uniformisation** pendant cette migration : le CD, le tuner et l'USB gardent | — | — |  |
| EF-SCN-06 | — **Une seule source** pour les hauteurs de dessin et les hauteurs de pointage : `usb_inte | — | — |  |
| EF-SIG-01 | — Algorithme : **Ed25519**, avec **libsodium** (vcpkg `libsodium`, licence ISC), ajoutée à | `test_ui_pack_signature.cpp` | — |  |
| EF-SIG-02 | — Deux paires de clés | `test_ui_pack_signature.cpp` | — |  |
| EF-SIG-03 | — La clé publique est **compilée** dans le programme (ce n'est pas une donnée d'interface | `test_ui_pack_signature.cpp` | — |  |
| EF-SIG-04 | — `cdpack build` signe le pack quand il reçoit une clé privée (`--key <fichier>`) | `test_ui_pack_signature.cpp` | — |  |
| EF-SIG-05 | — `cdpack keygen -o <prefixe>` produit une paire de clés (fichier privé lisible par son se | `test_ui_pack_signature.cpp` | — |  |
| EF-SIG-06 | — Au chargement d'un **pack**, une signature absente, invalide ou d'une autre clé est une | `test_ui_pack_errors.cpp`, `test_ui_pack_signature.cpp` | — |  |
| EF-SIG-07 | — Conséquence voulue : pour modifier l'interface d'un programme **installé** sans recompil | `test_ui_pack_signature.cpp` | — |  |
| EF-SIG-08 | — `publish_windows | `test_ui_pack_signature.cpp` | — | chemin officiel de `publish_windows.ps1` à essayer avec la clé de l'auteur |
| EF-SRC-01 | — Arborescence de départ | `test_usb_sources.cpp` | — |  |
| EF-SRC-02 | — Les fichiers d'origine sont **déplacés** dans `ui/` avec `git mv`, pour garder l'histori | `test_usb_sources.cpp` | — |  |
| EF-SRC-03 | — Le découpage en fichiers ci-dessus est un point de départ | `test_usb_controller.cpp`, `test_usb_sources.cpp` | — |  |
| EF-SRC-04 | — `manifest | `test_usb_controller.cpp`, `test_usb_io.cpp`, `test_usb_network.cpp`, `test_usb_sources.cpp` | — |  |
| EF-TEX-01 | (D5) — Le métal brossé des façades **et des boutons** vient des images du pack | — | — |  |
| EF-TEX-02 | — Le **brossage concentrique** des boutons ronds et des touches (`brushRound`, calculé auj | — | — |  |
| EF-TEX-03 | — Les textures **déduites de la géométrie** (`facadeOcclusion`, calculée à partir des ouve | — | — |  |
| EF-TEX-04 | — `matcap(256)` et `blurred()` (ombre, halo) : même traitement que l'EF-TEX-02 | — | — |  |
| EF-TEX-05 | — Pour chaque texture, le JSON déclare : chemin, répétition (`repeter` / `bord`), mipmaps | — | — |  |
| EF-TEX-06 | — Formats acceptés : PNG (obligatoire) et WebP (libwebp est déjà une dépendance) | — | — |  |
| EF-TEX-07 | (Q7) — Les images exportées (brossage des touches et concentrique, `matcap`, ombre, halo) | — | — |  |
| EF-TXT-01 | (D6) — Tous les textes visibles de l'interface 3D sont dans `ui/messages/<langue> | `test_ui_messages.cpp` | — |  |
| EF-TXT-02 | — Clés hiérarchiques, en minuscules, séparées par des points : `<appareil | `test_ui_messages.cpp` | — |  |
| EF-TXT-03 | — Langue : la langue choisie est, par priorité, `--lang`, puis `CDPLAT_IN3D_LANG`, puis le | `test_ui_messages.cpp` | — |  |
| EF-TXT-04 | — Afficheurs matriciels : le texte d'une clé passe par la translittération actuelle (`usbs | `test_ui_messages.cpp` | — |  |
| EF-TXT-05 | — Le test `test_usb_messages` (aucun littéral en majuscules dans les sources USB) est **ét | `test_ui_messages.cpp` | — |  |
| EF-TXT-06 | — Le réglage de la langue s'ajoute aux réglages d'installation : page NSIS (Windows), ques | — | — |  |
| EF-TXT-07 | (D9) — **Journal traduit | `test_ui_journal.cpp` | — |  |
| EF-TXT-08 | (Q1) — **Noms de pays** : une clé `pays | `test_ui_messages.cpp` | — |  |
| EF-TXT-09 | (Q2) — **Interface `MessageSource`** : tout contrôleur partagé avec le web 2D (`UiControll | `test_ui_messages.cpp` | — |  |
| EF-UI-08 |  | `test_usb_messages.cpp` | — |  |
| ENF-DOC-01 | — `ui/LISEZMOI | — | — |  |
| ENF-HARD-01 | (§12) passe | — | — |  |
| ENF-HARD-02 | — Plus aucun `*_embedded | — | — |  |
| ENF-PERF-01 | — Démarrage : l'ouverture du pack, la vérification et le chargement des JSON et des textur | — | — | mesuré à J2 et J3 (démarrage), non remesuré depuis |
| ENF-PERF-02 | — Mémoire : le pack n'est pas chargé en entier en mémoire | — | — |  |
| ENF-PERF-03 | — Taille : le pack livré ne dépasse pas la somme de ses ressources + 5 % | — | — | taille du pack ~14 Mo : voir le compte rendu J8 |
| ENF-PORT-01 | — Windows (MSVC) et Linux (GCC, ARM compris, `tools/build_debian_arm64 | — | — | Linux non compilé sur cette machine (WSL) ; chemins en `/` et `cdp::pathFromUtf8` partout |
| ENF-SEC-01 | — La signature est vérifiée **avant** toute analyse du contenu (JSON, images) | `test_ui_pack_errors.cpp` | — |  |
| ENF-TEST-01 | — Tests **hors ligne**, comme aujourd'hui : `CDPLAT_IN3D_STATE_DIR` isolé, `CDPLAT_IN3D_RA | — | — |  |

100 exigences : 39 avec au moins un test automatique, 0 avec au moins un scénario
manuel, 61 sans l'un ni l'autre.

## Sans test automatique ni scénario manuel

- EF-DIV-01 : — `CameraConfig`, `SequenceConfig` et les réglages de pile (pas entre appareils, pieds, ca
- EF-DIV-02 : (Q8) — `commun/clavier
- EF-DIV-03 : — `commun/qualite
- EF-FIN-01 : — `finishStyle()` lit `commun/finitions
- EF-FIN-02 : — La liste des finitions vient du JSON
- EF-FRT-01 : — Va dans le pack **toute valeur dont le changement modifie ce que l'utilisateur voit ou l
- EF-FRT-02 : — Reste dans le code
- EF-FRT-03 : — En cas de doute sur une valeur, appliquer le critère de l'EF-FRT-01 ; si le doute persis
- EF-FRT-04 : (Q3, Q4) — Vont dans le pack, par appareil, les **durées d'affichage** : message, volume a
- EF-ICO-01 : — Les trois atlas dessinés par le code (`iconAtlas`, `usbIconAtlas`, `radioIconAtlas`) son
- EF-ICO-02 : — `commun/icones
- EF-ICO-03 : — Les images sont produites **une fois** par un outil (`tools/export_icons`) qui appelle l
- EF-JSON-02 : — Unités, à rappeler en tête de chaque schéma
- EF-JSON-05 : — Les noms de champs restent ceux déjà en usage dans chaque fichier (`rect`, `commande`, `
- EF-JSON-06 : — Une valeur d'interface **n'a plus de valeur par défaut dans le code
- EF-JSON-07 : — Exception : un champ peut rester facultatif si son absence a un sens **fonctionnel** doc
- EF-JSON-08 : — Pour éviter les répétitions, un fichier peut déclarer des **valeurs communes** réutilisé
- EF-JSON-09 : — Chaque fichier JSON a un schéma **JSON Schema 2020-12** dans `ui/schemas/`
- EF-JSON-10 : — Les **énumérations fermées** viennent du programme : liste des **commandes** par apparei
- EF-LIA-01 : — Un élément est lié à une fonction **uniquement par son champ `commande`
- EF-LIA-02 : — Sans recompiler, on peut
- EF-LIA-03 : — Il faut recompiler pour : une **nouvelle commande**, un **nouveau type d'élément** ou un
- EF-LIA-04 : — Le pointage (picking), les zones de clic et l'ordre de dessin se déduisent **uniquement
- EF-LOAD-01 : — Une bibliothèque commune `plugins/common/ui_pack/` (espace de noms `cdpui::pack`, ou aut
- EF-LOAD-06 : — Ce cas est différent du **repli actuel** vers l'interface web 2D quand la 3D est impossi
- EF-LOAD-08 : — Le rechargement à chaud **n'est pas disponible** avec un pack (production)
- EF-MEP-01 : — Les six fichiers de mise en page (CD, tuner, USB × standard, compact) passent dans `ui/a
- EF-MEP-02 : — `radio_layout
- EF-MEP-03 : — **Le lecteur de CD standard n'a aucune section `scene3d`** (rapport J0, §4) : ses formes
- EF-PCK-07 : — Bibliothèque : **miniz** (vcpkg `miniz`, licence MIT), ajoutée à `vcpkg
- EF-PCK-08 : — Une cible CMake `ui_pack` produit `${CMAKE_BINARY_DIR}/interface
- EF-PCK-09 : ), lue par du code C++ de l'hôte web : **le JavaScript du web ne change pas
- EF-PCK-10 : — `install()` installe `interface
- EF-PCK-11 : — `publish_windows
- EF-PCK-12 : — Le setup NSIS reprend le pack sans traitement particulier (listes de fichiers produites
- EF-PCK-13 : — Paquet Debian (`tools/build_debian_
- EF-POL-01 : — DejaVu Sans Mono quitte `embedded
- EF-POL-02 : — La police matricielle 5 × 7 de l'afficheur (`core/font5x7
- EF-POL-03 : — `commun/polices
- EF-SCN-01 : — Les `constexpr` d'apparence de `radio_scene
- EF-SCN-02 : — Les **littéraux numériques d'apparence** écrits dans les fonctions de dessin sont recens
- EF-SCN-03 : — `AnimationConfig` (CD) a un équivalent explicite pour le tuner et l'USB dans leur `scene
- EF-SCN-04 : — Une inscription, un libellé ou un repère **dessiné par une fonction dédiée** alors qu'il
- EF-SCN-05 : (Q5) — **Pas d'uniformisation** pendant cette migration : le CD, le tuner et l'USB gardent
- EF-SCN-06 : — **Une seule source** pour les hauteurs de dessin et les hauteurs de pointage : `usb_inte
- EF-TEX-01 : (D5) — Le métal brossé des façades **et des boutons** vient des images du pack
- EF-TEX-02 : — Le **brossage concentrique** des boutons ronds et des touches (`brushRound`, calculé auj
- EF-TEX-03 : — Les textures **déduites de la géométrie** (`facadeOcclusion`, calculée à partir des ouve
- EF-TEX-04 : — `matcap(256)` et `blurred()` (ombre, halo) : même traitement que l'EF-TEX-02
- EF-TEX-05 : — Pour chaque texture, le JSON déclare : chemin, répétition (`repeter` / `bord`), mipmaps
- EF-TEX-06 : — Formats acceptés : PNG (obligatoire) et WebP (libwebp est déjà une dépendance)
- EF-TEX-07 : (Q7) — Les images exportées (brossage des touches et concentrique, `matcap`, ombre, halo)
- EF-TXT-06 : — Le réglage de la langue s'ajoute aux réglages d'installation : page NSIS (Windows), ques
- ENF-DOC-01 : — `ui/LISEZMOI
- ENF-HARD-01 : (§12) passe
- ENF-HARD-02 : — Plus aucun `*_embedded
- ENF-PERF-01 : — Démarrage : l'ouverture du pack, la vérification et le chargement des JSON et des textur — mesuré à J2 et J3 (démarrage), non remesuré depuis
- ENF-PERF-02 : — Mémoire : le pack n'est pas chargé en entier en mémoire
- ENF-PERF-03 : — Taille : le pack livré ne dépasse pas la somme de ses ressources + 5 % — taille du pack ~14 Mo : voir le compte rendu J8
- ENF-PORT-01 : — Windows (MSVC) et Linux (GCC, ARM compris, `tools/build_debian_arm64 — Linux non compilé sur cette machine (WSL) ; chemins en `/` et `cdp::pathFromUtf8` partout
- ENF-TEST-01 : — Tests **hors ligne**, comme aujourd'hui : `CDPLAT_IN3D_STATE_DIR` isolé, `CDPLAT_IN3D_RA

