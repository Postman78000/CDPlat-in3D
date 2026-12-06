# Voyants de transport, sélecteur de source, thèmes : conception et vérifications

## Conception par point

| Point | Cause ou conception | Fichiers principaux |
|---|---|---|
| 0.1 | Composant commun `cdp::TransportLeds` : niveau piloté par l'état réel (Stopped, Connecting, Playing, Paused). Play fixe en lecture, clignotant 1 Hz à 50 % en pause, flash de 200 ms sur Précédent, Suivant et Arrêt. Connexion en cours : Play éteint (choix documenté). | `core/transport_leds.h`, `usb_scene.cpp`, `radio_scene.cpp`, `animator.cpp`, `ui_controller.cpp`, `ui/commun/delais.json` |
| 0.2 | `labelAlpha` : 1,0 actif, 0,5 inactif, appliqué aux libellés des trois façades. | `core/transport_leds.h`, `scene.cpp`, `usb_scene.cpp`, `radio_scene.cpp` |
| 0.3 | Seul l'appareil affiché est allumé : la touche de source de l'appareil affiché suit `power`, les autres restent éteintes. | `usb_scene.cpp`, `radio_scene.cpp`, `ui_controller.cpp` |
| 0.4 | Volume 50 au démarrage (CD, USB, tuner). Loi quadratique `gain = (v/100)²` commune à tous les moteurs. Mémorisation conservée pour la radio et l'USB. | `core/volume_law.h`, `preset_store.h`, `usb/store/store.h`, `usb_setup.cpp` |
| A1 | Tampon de démarrage ramené à 1 s, un échec puis un essai avec l'URL à jour, puis état Error « STATION INJOIGNABLE ». Un appui sur lecture réessaie. | `radio/stream_player.*`, `ui/appareils/tuner/standard.json` |
| A3 | Le bouton GENRE ouvre une liste : « Tous les genres », une entrée par zone, « Annuler ». Fermeture après choix. | `radio_ui_controller.*`, `radio_view.h`, `fr.json`, `en.json` |
| A4 | Touche « annuler » dans le clavier de recherche. Échap et Retour Android appellent `handleBack()` / `closePopups()`. | `radio_popup.h`, `appliance3d.h`, `gles_host.cpp` |
| B1 | Les touches de transport USB n'ont plus d'éclairage propre : elles passent par `TransportLeds`. | `usb_scene.cpp`, `usb_view.*` |
| B2 | `<parent>` en première ligne hors racine. Un dossier avec de l'audio à sa racine devient l'album courant, sinon on descend. Piste triée par numéro puis nom de fichier. | `usb_controller.cpp`, `fr.json` |
| B4 | Police fixe, troncature « … » calculée en pixels (`ellipsizeToWidth`), piste courante surlignée, défilement qui la garde visible. | `text_utils.*`, `usb_scene.cpp`, `usb_view.*` |
| C | Le lecteur de CD suit 0.1, 0.2 et 0.3 (pause = Play clignotant). | `ui_controller.cpp`, `animator.cpp`, `scene.cpp` |
| D | Voir ci-dessous. | `theme.*`, `theme_overlay.*`, `ui/themes/` |
| E | Mode 4/3 : les touches CD, USB et TUNER sont toujours actives. Appareil éteint, un clic affiche l'appareil choisi et le met sous tension sans lecture (`activateIdle`). | `gles_host.cpp`, `appliance.h`, contrôleurs |

Limites connues :
- Les touches de source ajoutées n'ont pas d'icône : l'atlas 4×3 est plein dans les trois jeux.
- Pour une URL de playlist, seule la première entrée est essayée.
- La reconfiguration du build officiel exige `CDPLAT_IN3D_PACK_KEY`. Les essais ont été faits dans `build/dev-check` avec la clé de développement.

## D. Thèmes

### Architecture

- Un thème est un fichier JSON du pack (`ui/themes/<id>.json`), cité dans `manifest.json` sous `entrees/themes`.
- `plugins/common/gles_core/theme.*` (commun Windows et Android) charge la liste, mémorise le choix dans `theme.json` du dossier des réglages, et se branche sur `resolveFinish()` (textures) et `finishStyle()` (couleurs).
- `theme_overlay.*` dessine l'écran Paramètres, rubrique Design : liste des thèmes avec vignette d'aperçu, application immédiate au toucher, bouton Fermer.
- Ouverture : pastille de réglages en haut à droite sous Android, Ctrl+T sous Windows. Retour Android ou n'importe quelle touche ferme.
- Application : `setActiveTheme()` puis relecture de l'interface (`applyInterface`). Les appareils libèrent leurs textures et les recréent, comme après une perte de contexte GL. L'écran Paramètres est recréé de la même façon et reste ouvert.
- Repli : un thème illisible est ignoré (journal), un choix mémorisé inconnu ou un `theme.json` corrompu donne le thème Classique. Le thème Classique est recréé en code s'il manque au pack.

### Schéma commenté (`ui/schemas/themes/<id>.schema.json`)

```jsonc
{
  "format": 1,                           // version du schéma
  "id": "sombre_neon",                   // identifiant stable, égal au nom du fichier
  "nom": "parametres.theme.sombre_neon", // clé de message (ui/messages/<langue>.json)
  "finition": "noir",                    // champagne | argent | noir | acajou : jeu de textures
  "apercu": {                            // vignette de l'écran Paramètres, triplets 0..255
    "facade": [28, 28, 30],
    "voyant": [0, 255, 200],
    "texte":  [0, 230, 255]
  },
  "style": {                             // facultatif : surcharge de commun/finitions.json
    "reflets": [90, 240, 255],
    "encre": [0, 230, 255],
    "encre_alpha": 0.9,
    "voyant_eteint": [0, 150, 170]
  }
}
```

Les trois thèmes livrés : `classique` (champagne), `aluminium` (argent, encre froide), `sombre_neon` (noir, encre et reflets cyan).

## Checklist de tests manuels

### Windows (mode empilé 16/9 ou 16/10)
1. Lancer. Volume à 50 % sur les trois appareils. Le son est audible sans monter le volume.
2. CD : arrêt, tous les voyants de transport éteints. Lecture : Play fixe. Pause : Play clignote à 1 Hz. Précédent, Suivant, Arrêt : flash bref.
3. Tuner : choisir une station. Pendant la connexion, Play éteint. Une fois le son établi, Play fixe. Une URL morte donne « STATION INJOIGNABLE » en moins de quelques secondes ; Lecture relance un essai.
4. Tuner : GENRE ouvre la liste (« Tous les genres », zones, « Annuler »). Choisir ou annuler la ferme. Recherche : touche « annuler » et Échap la ferment.
5. USB : au démarrage, aucun voyant de transport. Choisir un dossier : `<parent>` en première ligne ; un dossier contenant de l'audio devient l'album. Titres longs tronqués par « … », piste courante surlignée et visible.
6. Libellés : un bouton actif est nettement plus lumineux qu'un bouton inactif.
7. Sélecteur : seule la touche de l'appareil affiché est allumée.
8. Ctrl+T : écran Paramètres, trois thèmes avec aperçu. Toucher un thème l'applique immédiatement (textures et couleurs). Quitter et relancer : le thème est conservé.
9. Renommer ou corrompre `theme.json` : retour au thème Classique.

### Windows (mode 4/3)
1. Éteindre l'appareil affiché. Les boutons CD, USB et TUNER restent cliquables.
2. Cliquer sur un autre appareil : il s'affiche et se met sous tension sans lancer de lecture.

### Android
1. USB et TUNER seuls dans le sélecteur ; seul l'appareil affiché est allumé.
2. Bouton Retour : ferme dans l'ordre l'égaliseur, l'écran Paramètres, la popup de l'appareil, puis quitte.
3. Pastille de réglages en haut à droite : ouvre Paramètres. Changer de thème, vérifier l'application immédiate, tourner l'écran, mettre l'application en veille puis la rouvrir (perte de contexte) : le thème reste appliqué.
4. Station webradio en HTTP clair : lecture ou message « STATION INJOIGNABLE ».
5. USB : navigation `<parent>`, album automatique, troncature des titres.
