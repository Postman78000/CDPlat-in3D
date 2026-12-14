# Matrice de traçabilité du lecteur USB

Exigence → tests automatiques (`ctest`) et scénarios manuels (§12 du cahier des charges).
Fichier généré : `python tools/gen_traceability.py` (ne pas le modifier à la main ;
`--check` vérifie qu'il est à jour). Les tests se déclarent par la ligne « Exigences
couvertes » de leur en-tête et par les identifiants cités dans leur code.

| Exigence | Intitulé | Tests automatiques | Scénarios manuels | Autre vérification |
| --- | --- | --- | --- | --- |
| EF-ANI-01 | Modèle 3D de la clé | `test_usb_render.cpp` | — |  |
| EF-ANI-02 | Port | `test_stack3_render.cpp`, `test_usb_render.cpp` | — |  |
| EF-ANI-03 | Séquence d'insertion | `test_stack3_render.cpp`, `test_usb_key_sequence.cpp` | 1 |  |
| EF-ANI-04 | Séquence de retrait | `test_stack3_render.cpp`, `test_usb_key_sequence.cpp` | 2 |  |
| EF-ANI-05 | Toutes les durées, distances et angles sont des constantes nommées regroupées dans la section `sequence` de… | `test_usb_key_sequence.cpp` | — |  |
| EF-ANI-06 | Un clic ou une touche pendant l'animation la termine immédiatement (saut à l'état final) ; ce contact ne dé… | `test_usb_key_sequence.cpp` | 12 |  |
| EF-ANI-07 | Les événements qui arrivent pendant une animation (autre clé, retrait) sont mis en file et traités à la fin… | `test_usb_key_sequence.cpp` | — |  |
| EF-ANI-08 | La lecture demandée pendant l'animation démarre aussitôt que la piste est prête ; sinon le lecteur attend (… | — | — | par construction : la lecture ne dépend pas de l'animation |
| EF-CAR-01 | Ouverture | `test_usb_controller.cpp` | — |  |
| EF-CAR-02 | Disposition | `test_usb_carousel_window.cpp`, `test_usb_render.cpp`, `test_usb_surface.cpp` | — |  |
| EF-CAR-03 | Pochette commune des albums non identifiés | `test_usb_controller.cpp` | — |  |
| EF-CAR-04 | Pochettes | `test_usb_controller.cpp` | — |  |
| EF-CAR-05 | Commandes | `test_usb_controller.cpp`, `test_usb_surface.cpp` | — |  |
| EF-CAR-06 | Afficheur | `test_usb_controller.cpp` | — |  |
| EF-CAR-07 | Plein fenêtre (issue #28) | `test_usb_carousel_window.cpp`, `test_usb_surface.cpp`, `test_usb_web.cpp` | — |  |
| EF-COV-01 |  | `test_usb_controller.cpp`, `test_usb_cover.cpp` | — |  |
| EF-COV-02 | Requête | `test_usb_cover_service.cpp` | 9 |  |
| EF-COV-03 | Choix du résultat | `test_usb_cover_service.cpp` | 9 |  |
| EF-COV-04 | Image | `test_usb_cover_service.cpp` | 9 |  |
| EF-COV-05 | Règles d'usage | `test_online_common.cpp`, `test_usb_cover_service.cpp` | 9 |  |
| EF-COV-06 | Cache commun avec le lecteur de CD | `test_online_common.cpp`, `test_usb_cover_service.cpp` | 9 |  |
| EF-COV-07 | Hors ligne | `test_usb_controller.cpp`, `test_usb_cover_service.cpp` | 9 |  |
| EF-COV-08 | Affichage | `test_usb_controller.cpp`, `test_usb_cover_service.cpp` | 9 |  |
| EF-COV-09 | Recherche élargie pour le dématérialisé | `test_usb_cover_service.cpp` | — |  |
| EF-COV-10 | Adresse de contact | `test_debconf.sh`, `test_usb_controller.cpp`, `test_usb_cover_service.cpp` | — |  |
| EF-COV-11 | Tâches persistantes | `test_usb_cover_service.cpp`, `test_usb_store.cpp` | — |  |
| EF-COV-12 | Rang 2 | `test_usb_cover_service.cpp` | — |  |
| EF-COV-13 | Nouveautés seulement et reprise | `test_usb_cover_service.cpp` | — |  |
| EF-COV-14 | Déclinaisons d'images | `test_usb_cover_service.cpp` | — |  |
| EF-COV-15 | Sans gêner la lecture | `test_usb_cover_service.cpp` | — |  |
| EF-DB-01 | Création et emplacement | `test_user_db.cpp` | — |  |
| EF-DB-02 | Reprise des anciens stockages | `test_usb_store.cpp`, `test_user_db.cpp` | — |  |
| EF-DB-03 | Sauvegarde avant conversion | `test_usb_store.cpp`, `test_user_db.cpp` | — |  |
| EF-DB-04 | Base plus récente | `test_usb_store.cpp`, `test_user_db.cpp` | — |  |
| EF-DB-05 | Base illisible | `test_usb_store.cpp`, `test_user_db.cpp` | — |  |
| EF-DB-06 | Séparation et fils | `test_user_db.cpp` | — |  |
| EF-FMT-01 | Un fichier est retenu par son extension, puis validé par `avformat_open_input` au premier accès | `test_usb_audio.cpp`, `test_usb_engine.cpp`, `test_usb_scanner.cpp` | — |  |
| EF-FMT-02 | *(révisée selon D3)* Le lecteur USB utilise une nouvelle sortie commune, `IPcmOutput`, ajoutée à `cdp_audio… | `test_usb_audio.cpp`, `test_usb_engine.cpp` | — |  |
| EF-FMT-03 | Mono → stéréo par duplication | `test_usb_audio.cpp` | — |  |
| EF-FMT-04 | Les délais d'encodeur et le remplissage final sont retirés pour permettre l'enchaînement sans blanc : en-tê… | `test_usb_audio.cpp` | — |  |
| EF-FMT-05 | Le déplacement dans la piste (seek) doit être précis à 100 ms près, y compris sur un MP3 à débit variable | `test_usb_audio.cpp` | — |  |
| EF-FMT-06 | L'afficheur montre le format, le débit, la fréquence et la résolution de la source (ex | `test_usb_audio.cpp` | — |  |
| EF-FMT-07 | Le test `test_codecs_fournis` reste vrai : aucun décodeur ni encodeur AAC, aucun encodeur | `test_codecs_fournis.cpp` | — |  |
| EF-FMT-08 | L'AAC est décodé par les mêmes décodeurs que le tuner, chargés à l'exécution : Media Foundation ou le FFmpe… | `test_aac_decoders.cpp` | — |  |
| EF-FMT-09 | L'enchaînement sans blanc impose deux ajouts | `test_usb_audio.cpp` | — |  |
| EF-FMT-10 | La sortie est libérée à la mise en veille et à la bascule vers un autre appareil, avant que celui-ci n'ouvr… | `test_usb_engine.cpp` | 13 |  |
| EF-FMT-11 | Seul le bouton Bluetooth du lecteur de CD choisit la sortie | `test_usb_engine.cpp` | — |  |
| EF-FMT-12 | Sans décodeur AAC utilisable, les pistes AAC sont sautées et marquées « DÉCODEUR AAC ABSENT » (état non mém… | `test_usb_controller.cpp`, `test_usb_engine.cpp` | 15 |  |
| EF-ID-01 | Tags (confiance 100) | `test_usb_metadata.cpp`, `test_usb_scanner.cpp`, `test_usb_text.cpp` | — |  |
| EF-ID-02 | Nom des dossiers (confiance 70) | `test_usb_metadata.cpp` | 8 |  |
| EF-ID-03 | Sous-dossiers de disque | `test_usb_metadata.cpp` | — |  |
| EF-ID-04 | Nom du fichier (confiance 50) | `test_usb_metadata.cpp` | 8 |  |
| EF-ID-05 | Normalisation | `test_usb_metadata.cpp` | — |  |
| EF-ID-06 | Cohérence d'album | `test_usb_metadata.cpp` | — |  |
| EF-ID-07 | Valeurs de repli | `test_usb_metadata.cpp` | — |  |
| EF-ID-08 | Tri | `test_usb_metadata.cpp`, `test_usb_text.cpp` | — |  |
| EF-INST-01 | L'installeur Windows et le paquet `.deb` demandent l'adresse de contact à l'étape de la finition (EF-COV-10) | `test_debconf.sh`, `test_usb_sources.cpp` | — |  |
| EF-INST-02 | Les nouvelles dépendances sont ajoutées au paquet Windows (et à la liste de contrôle de `publish_windows.ps… | — | — | liste de contrôle de `publish_windows.ps1`, dépendances de `build_deb.sh`, `install_dependencies.sh`, `THIRD_PARTY.md` |
| EF-INST-03 | Un outil en ligne de commande `usb_probe` accompagne le programme, comme `webradio_probe` : liste des clés… | — | — | outil `usb_probe`, essayé à chaque jalon ; pas de test automatique |
| EF-NAV-01 | Chaque façade porte deux touches de bascule, une vers chacun des deux autres appareils | `test_usb_surface.cpp` | 13 |  |
| EF-NAV-02 | Chaque touche porte une icône et, si la place le permet, un libellé | `test_usb_surface.cpp` | 13 |  |
| EF-NAV-03 | `SourceSwitcher` reçoit l'identifiant de l'appareil demandé (`cd`, `radio`, `usb`) au lieu de passer à « l'… | — | 13 |  |
| EF-NAV-04 | En 3D, la bascule garde l'animation de mini-chaîne, avec les trois boîtiers empilés : CD en bas, tuner au m… | `test_stack3_render.cpp` | 13 |  |
| EF-NAV-05 | À l'arrivée par bascule, le lecteur de CD garde sa séquence de tiroir et le tuner son animation actuelle | — | 13 |  |
| EF-PLY-01 | La navigation affiche dans l'afficheur matriciel l'arborescence logique Artistes → Albums → Pistes, constru… | `test_usb_controller.cpp`, `test_usb_scanner.cpp` | 10 |  |
| EF-PLY-02 | Touches en navigation : Préc./Suiv | `test_usb_controller.cpp` | 10 |  |
| EF-PLY-03 | Sans action pendant 8 s, l'afficheur revient à l'écran de lecture | `test_usb_controller.cpp` | 10 |  |
| EF-PLY-04 | Préc | `test_usb_controller.cpp`, `test_usb_engine.cpp`, `test_usb_queue.cpp` | — |  |
| EF-PLY-05 | Le décodeur ouvre la piste suivante 10 s avant la fin de la piste en cours | `test_usb_audio.cpp` | 7 |  |
| EF-PLY-06 | Si les deux pistes n'ont pas le même taux d'échantillonnage, le rééchantillonneur est vidé puis reconfiguré… | `test_usb_audio.cpp` | 7 |  |
| EF-PLY-07 | Le changement de piste affiché (titre, pochette, compteur) est synchronisé sur l'échantillon réellement jou… | `test_usb_engine.cpp` | — |  |
| EF-PLY-08 | Lire `REPLAYGAIN_TRACK_GAIN`, `REPLAYGAIN_ALBUM_GAIN` et les crêtes (`_PEAK`) : Vorbis Comments, ID3v2 `TXX… | `test_usb_replaygain.cpp` | — |  |
| EF-PLY-09 | Gain appliqué = gain du tag + pré-amplification (réglable de −15 à +15 dB, 0 dB par défaut) | `test_usb_replaygain.cpp` | — |  |
| EF-PLY-10 | Le gain est appliqué en float avant le volume utilisateur, dans le thread de décodage | `test_usb_audio.cpp` | — |  |
| EF-PLY-11 | Pour chaque clé (par son identifiant), mémoriser dans SQLite : piste en cours (chemin relatif), position (à… | `test_usb_controller.cpp`, `test_usb_store.cpp` | — |  |
| EF-PLY-12 | À l'insertion d'une clé connue, l'afficheur propose « REPRENDRE : \<titre> · 2:34 » pendant 5 s | `test_usb_controller.cpp` | 3 |  |
| EF-PLY-13 | La reprise recule de 2 s par rapport à la position enregistrée (sans passer avant le début), avec un fondu… | `test_usb_controller.cpp`, `test_usb_engine.cpp` | 3 |  |
| EF-PLY-14 | Lancer la lecture depuis un niveau fixe la portée : « TOUT L'ARTISTE » (première entrée de la liste de ses… | `test_usb_controller.cpp`, `test_usb_queue.cpp`, `test_usb_scanner.cpp` | 11 |  |
| EF-PLY-15 | Stop arrête la lecture et revient au début de la piste en cours ; un second Stop revient au début de la portée | `test_usb_controller.cpp`, `test_usb_engine.cpp`, `test_usb_queue.cpp` | — |  |
| EF-PLY-16 | Changer un mode ne coupe pas la piste en cours : la file des pistes suivantes est reconstruite | `test_usb_controller.cpp`, `test_usb_queue.cpp` | — |  |
| EF-PLY-17 | *(révisée selon D5)* Le volume va de 0 à 100 (80 par défaut), appliqué dans le moteur du lecteur USB sans t… | `test_usb_controller.cpp`, `test_usb_engine.cpp` | — |  |
| EF-PLY-18 | L'insertion d'une clé ne lance pas la lecture : le lecteur attend un appui sur Lecture **[P14]**. | `test_usb_controller.cpp` | — |  |
| EF-SRC-01 | Sous Windows, détecter l'arrivée et le retrait des volumes USB (`WM_DEVICECHANGE`, `DBT_DEVICEARRIVAL`/`DBT… | `test_usb_sources.cpp` | 1 |  |
| EF-SRC-02 | Sous Linux, écouter libudev (sous-système `block`, `ID_BUS=usb`), puis attendre le point de montage dans `/… | `test_usb_sources.cpp` | 1 |  |
| EF-SRC-03 | Au démarrage, énumérer les clés déjà présentes | `test_usb_controller.cpp`, `test_usb_sources.cpp` | — |  |
| EF-SRC-04 | Sur retrait à chaud pendant la lecture : arrêt propre en moins de 200 ms, sans plantage, mémorisation de la… | `test_usb_controller.cpp`, `test_usb_io.cpp`, `test_usb_network.cpp`, `test_usb_sources.cpp` | 2 |  |
| EF-SRC-05 | L'utilisateur crée une clé virtuelle en choisissant un dossier (bouton Source, §9.5) | `test_usb_sources.cpp` | 4 |  |
| EF-SRC-06 | Sous Windows, les chemins UNC (`\\serveur\partage\Musique`) et les lecteurs réseau mappés sont acceptés | `test_usb_sources.cpp` | 5 |  |
| EF-SRC-07 | Les clés virtuelles sont enregistrées (8 au maximum) et restent dans la liste quand elles sont hors ligne,… | `test_usb_sources.cpp` | — |  |
| EF-SRC-08 | Sur une clé réseau, les fichiers sont lus par blocs de 256 Ko au moins, avec 10 s de pré-chargement audio | `test_usb_io.cpp`, `test_usb_network.cpp` | 6 |  |
| EF-SRC-09 | Le scan est progressif | `test_usb_scanner.cpp` | 5 |  |
| EF-SRC-10 | Le scan ignore les fichiers et dossiers cachés, `System Volume Information`, `$RECYCLE.BIN`, `.Trash-*` et… | `test_usb_scanner.cpp` | — |  |
| EF-SRC-11 | L'index d'une clé est gardé en cache SQLite, par identifiant de clé et chemin relatif | `test_usb_scanner.cpp`, `test_usb_store.cpp` | — |  |
| EF-SRC-12 | L'éjection demandée par le système doit réussir | `test_usb_controller.cpp`, `test_usb_sources.cpp` | 14 |  |
| EF-SRC-13 | Une clé insérée pendant qu'un autre appareil est affiché, ou quand le lecteur USB est en veille, est prise… | `test_usb_controller.cpp`, `test_usb_sources.cpp` | — |  |
| EF-SRC-14 | Un dossier local supprimé ou renommé pendant son utilisation est traité comme un retrait de clé | `test_usb_sources.cpp` | — |  |
| EF-SRC-15 | Retirer une clé virtuelle de la liste n'efface aucun fichier | `test_usb_sources.cpp`, `test_usb_store.cpp` | — |  |
| EF-UI-01 | Plaque supérieure : panneau USB | `test_usb_controller.cpp`, `test_usb_render.cpp`, `test_usb_surface.cpp` | — |  |
| EF-UI-02 | Vignette de gauche | `test_usb_controller.cpp`, `test_usb_render.cpp`, `test_usb_surface.cpp` | — |  |
| EF-UI-03 | Afficheur matriciel | `test_usb_controller.cpp`, `test_usb_render.cpp`, `test_usb_spectrum.cpp`, `test_usb_surface.cpp` | — |  |
| EF-UI-04 | Rangée de touches | `test_usb_controller.cpp`, `test_usb_render.cpp`, `test_usb_surface.cpp` | — |  |
| EF-UI-05 | - Icône : un dossier surmonté d'un connecteur USB, à la place du triangle d'éjection | `test_usb_controller.cpp` | 4 |  |
| EF-UI-06 | Espace : lecture/pause | `test_usb_controller.cpp`, `test_usb_surface.cpp` | — |  |
| EF-UI-07 | Comme le tuner, le lecteur USB a une interface 2D, utilisée quand la 3D n'est pas disponible ou avec `--ui… | — | 16 |  |
| EF-UI-08 | Texte matriciel | `test_usb_messages.cpp`, `test_usb_surface.cpp` | — |  |
| EF-VOL-01 | Aspect | `test_usb_controller.cpp`, `test_usb_render.cpp`, `test_usb_surface.cpp` | 17 |  |
| EF-VOL-02 | Glissement | `test_usb_controller.cpp`, `test_usb_surface.cpp` | 17 |  |
| EF-VOL-03 | Appui sur la rainure | `test_usb_controller.cpp`, `test_usb_surface.cpp` | 17 |  |
| EF-VOL-04 | Molette et clavier | `test_usb_controller.cpp`, `test_usb_surface.cpp` | 17 |  |
| EF-VOL-05 | Muet | `test_usb_controller.cpp`, `test_usb_render.cpp`, `test_usb_surface.cpp` | 17 |  |
| EF-VOL-06 | Lecteur de CD | — | 17 |  |
| EF-VOL-07 | Télécommandes (lecteur de CD) | — | 17 |  |
| EF-VOL-08 | Mémorisation et veille | `test_usb_controller.cpp`, `test_usb_surface.cpp` | 17 |  |
| EF-VOL-09 | Latence | — | 17 |  |
| ENF-01 | Rendu fluide pendant les animations, le scan et la lecture | — | — | non mesuré sur la machine de référence |
| ENF-02 | Première piste jouable après insertion (clé locale, index en cache) | — | 1 |  |
| ENF-03 | Scan complet d'une clé locale, sans cache | — | — | mesuré au jalon J2 (`docs/REALISATION_USB.md`) |
| ENF-04 | Scan complet d'un partage SMB en Wi-Fi | — | — | non vérifié : partage SMB réel |
| ENF-05 | Latence d'une touche (appui → réaction audio) | `test_usb_engine.cpp` | — |  |
| ENF-06 | Aucune coupure audio en charge (scan + réseau + animation) | — | — | non vérifié : charge combinée sur une heure |
| ENF-07 | Mémoire du programme entier | — | — | mesuré au jalon J2 (`docs/REALISATION_USB.md`) |
| ENF-08 | Robustesse aux fichiers corrompus, tags malformés, chemins de plus de 260 caractères, noms non UTF-8 | `test_usb_metadata.cpp`, `test_usb_scanner.cpp`, `test_usb_store.cpp`, `test_usb_text.cpp` | — |  |
| ENF-09 | Démarrage de l'application | `test_usb_sources.cpp` | — |  |
| ENF-10 | Une base de code unique | `test_dependencies.cmake` | — |  |
| ENF-11 | En interne, tout le texte est en UTF-8. Sous Windows, les chemins passent par `std::filesystem::path` et le… | `test_usb_scanner.cpp` | — |  |
| ENF-12 | *(précisée)* Trois emplacements : | `test_usb_store.cpp` | — |  |
| ENF-13 | Journalisation par niveaux (erreur, avertissement, info, débogage) dans un fichier tournant de 5 × 2 Mo | `test_runtime_log.cpp` | — |  |
| ENF-14 | L'interface est en français, avec toutes les chaînes externalisées dans `usb_messages_fr.json` pour une tra… | `test_usb_messages.cpp` | — |  |
| ENF-15 | Le code compile sans avertissement en `-Wall -Wextra` (GCC/Clang) et `/W4` (MSVC), et passe AddressSanitize… | — | — | 0 avertissement aux compilations ; AddressSanitizer, UBSan et TSan passés aux jalons J1 à J4 |
| ENF-16 | Contenu d'une clé considéré comme non fiable : aucune exécution, aucune lecture hors de la racine, images d… | `test_usb_audio.cpp`, `test_usb_cover.cpp`, `test_usb_metadata.cpp`, `test_usb_scanner.cpp`, `test_usb_text.cpp` | — |  |

130 exigences : 114 avec au moins un test automatique, 47 avec au moins un scénario
manuel, 9 sans l'un ni l'autre.

## Sans test automatique ni scénario manuel

- EF-ANI-08 : La lecture demandée pendant l'animation démarre aussitôt que la piste est prête ; sinon le lecteur attend (… — par construction : la lecture ne dépend pas de l'animation
- EF-INST-02 : Les nouvelles dépendances sont ajoutées au paquet Windows (et à la liste de contrôle de `publish_windows.ps… — liste de contrôle de `publish_windows.ps1`, dépendances de `build_deb.sh`, `install_dependencies.sh`, `THIRD_PARTY.md`
- EF-INST-03 : Un outil en ligne de commande `usb_probe` accompagne le programme, comme `webradio_probe` : liste des clés… — outil `usb_probe`, essayé à chaque jalon ; pas de test automatique
- ENF-01 : Rendu fluide pendant les animations, le scan et la lecture — non mesuré sur la machine de référence
- ENF-03 : Scan complet d'une clé locale, sans cache — mesuré au jalon J2 (`docs/REALISATION_USB.md`)
- ENF-04 : Scan complet d'un partage SMB en Wi-Fi — non vérifié : partage SMB réel
- ENF-06 : Aucune coupure audio en charge (scan + réseau + animation) — non vérifié : charge combinée sur une heure
- ENF-07 : Mémoire du programme entier — mesuré au jalon J2 (`docs/REALISATION_USB.md`)
- ENF-15 : Le code compile sans avertissement en `-Wall -Wextra` (GCC/Clang) et `/W4` (MSVC), et passe AddressSanitize… — 0 avertissement aux compilations ; AddressSanitizer, UBSan et TSan passés aux jalons J1 à J4

## Scénarios manuels

1. Brancher une clé FAT32 de 500 pistes MP3 — EF-SRC-01, EF-SRC-02, EF-ANI-03, ENF-02
2. Arracher la clé pendant la lecture — EF-SRC-04, EF-ANI-04
3. Rebrancher la même clé — EF-PLY-12, EF-PLY-13
4. Bouton Source → + AJOUTER UN DOSSIER → dossier local — EF-SRC-05, EF-UI-05
5. Ajouter `\\nas\musique` (Windows) ou `/mnt/nas` (Linux) — EF-SRC-06, EF-SRC-09
6. Couper le Wi-Fi 5 s puis 20 s pendant la lecture réseau, tampon plein — EF-SRC-08
7. Album live FLAC lu en entier — EF-PLY-05, EF-PLY-06
8. Album sans tags rangé en `Artiste/Album (Année)/NN - Titre.mp3` — EF-ID-02, EF-ID-04
9. Album sans image locale, connu de MusicBrainz — EF-COV-02, EF-COV-03, EF-COV-04, EF-COV-05, EF-COV-06, EF-COV-07, EF-COV-08
10. Navigation Artistes → Albums → Pistes au clavier et à la souris — EF-PLY-01, EF-PLY-02, EF-PLY-03
11. Aléatoire Albums + Répétition Portée sur un artiste — EF-PLY-14
12. Clic pendant l'animation d'insertion — EF-ANI-06
13. Depuis chaque appareil, aller vers chacun des deux autres, puis lire sur chacun, avec un vrai CD — EF-NAV-01, EF-NAV-02, EF-NAV-03, EF-NAV-04, EF-NAV-05, EF-FMT-10
14. Éjecter la clé par le système (retrait en toute sécurité) pendant la lecture — EF-SRC-12
15. Piste AAC sur une machine sans décodeur AAC, puis après installation — EF-FMT-12
16. Scénarios 1, 3 et 4 en interface 2D — EF-UI-07
17. Sur le lecteur de CD avec un vrai disque, puis sur le lecteur USB : faire glisser le curseur à la souris et au doigt, couper et rétablir le son, utiliser les flèches ; sur le lecteur de CD, la télécommande — EF-VOL-01, EF-VOL-02, EF-VOL-03, EF-VOL-04, EF-VOL-05, EF-VOL-06, EF-VOL-07, EF-VOL-08, EF-VOL-09
