# Composants tiers de CDPlat-in3D

## Interface 3D

| Composant | Version | Licence | Provenance |
|---|---|---|---|
| SDL3 | 3.4.20 (vcpkg, Windows) ; paquet du système sous Linux, sinon 3.2.10 compilée | zlib | https://github.com/libsdl-org/SDL |
| ANGLE (`libEGL.dll`, `libGLESv2.dll`, Windows) | chromium_7258 (vcpkg) | BSD-3-Clause | https://chromium.googlesource.com/angle/angle |
| GLM | 1.0.3 (vcpkg) ; `libglm-dev` sous Linux | MIT | https://github.com/g-truc/glm |
| earcut.hpp | 3.2.4 (`third_party/earcut/`) | ISC | https://github.com/mapbox/earcut.hpp |
| stb_truetype, stb_image, stb_image_resize2, stb_image_write | instantané 2026-08-02 (`third_party/stb/`) | MIT ou domaine public | https://github.com/nothings/stb |
| DejaVu Sans Mono (police embarquée) | paquet Debian `fonts-dejavu-mono` (`third_party/dejavu/`) | Bitstream Vera, modifications DejaVu dans le domaine public | https://dejavu-fonts.github.io/ |
| En-têtes OpenGL ES / EGL | registre Khronos | MIT, Apache 2.0 | vcpkg ou `libgles-dev` |

Les fonctions OpenGL ES sont chargées à l'exécution par un chargeur propre au
projet (`plugins/common/gles_core/gl.h`) : aucun lien avec
`libEGL` ni `libGLESv2`.

## Pochettes (interfaces 2D et 3D)

| Composant | Version | Licence | Provenance |
|---|---|---|---|
| libwebp | vcpkg (Windows) ; `libwebp-dev` sous Linux | BSD-3-Clause | https://chromium.googlesource.com/webm/libwebp |

Il convertit les pochettes WebP en PNG, avec `stb_image_write`.

## Interface 2D et lecteur

libcurl (licence curl), zlib (licence zlib), FFTW (GPL v2 ou ultérieure),
nlohmann/json (MIT), miniaudio (domaine public ou MIT-0), webview (MIT).

## Tuner de web radios

| Composant | Version | Licence | Provenance |
|---|---|---|---|
| FFmpeg (`libavformat`, `libavcodec`, `libswresample`, `libavutil`) | 9.1 (vcpkg, Windows, port de surcharge `vcpkg-overlay/ffmpeg`) ; paquets de la distribution sous Linux | LGPL 2.1 ou ultérieure, sans `--enable-gpl` ; liaison dynamique | https://ffmpeg.org |

Le FFmpeg fourni sous Windows ne contient **aucun décodeur ni encodeur AAC** et
décode seulement des formats libres (MP3, Vorbis, Opus, FLAC). **Aucun décodeur
AAC n'est fourni** avec le programme : l'AAC est décodé par une bibliothèque du
système (Media Foundation sous Windows) ou installée par l'utilisateur (FFmpeg,
libfdk-aac, GStreamer), chargée à l'exécution.

**Annuaire** : [Radio Browser](https://www.radio-browser.info), service
communautaire, pour un usage privé ; ses données ne sont pas redistribuées. Les
requêtes portent le nom générique `CDPlat-in3D-WebRadio/<version>` et aucune
donnée personnelle.

## Lecteur USB

| Composant | Version | Licence | Provenance |
|---|---|---|---|
| TagLib | 2.x (vcpkg, Windows) ; `libtag1-dev` sous Linux (2.0.2 sous Debian 13) | LGPL 2.1 ou MPL 1.1 ; liaison dynamique | https://taglib.org |
| SQLite | vcpkg (Windows) ; `libsqlite3-dev` sous Linux | domaine public | https://sqlite.org |
| libudev (Linux, détection des clés) | bibliothèque du système (`libudev-dev`) | LGPL 2.1 ou ultérieure ; liaison dynamique | https://systemd.io |

### Services en ligne du lecteur USB

Les pochettes des albums sont cherchées sur [MusicBrainz](https://musicbrainz.org)
(recherche par artiste et album) puis téléchargées depuis
[Cover Art Archive](https://coverartarchive.org). Ce ne sont pas des composants
livrés : le programme les interroge, au plus une fois par seconde, avec un en-tête
User-Agent `CDPlat-in3D/<version> ( <adresse de contact> )`. L'adresse de contact est
celle que vous donnez à l'installation ou dans `usb.json` ; elle n'est envoyée qu'à ces
deux services et n'est jamais écrite dans le journal. Les données de MusicBrainz sont
dans le domaine public (CC0) ; chaque image de Cover Art Archive reste soumise à la
licence de son auteur : elle n'est qu'affichée et gardée dans votre cache local, jamais
redistribuée. Sans adresse de contact, aucune requête n'est envoyée. Voir les
[limites de débit](https://musicbrainz.org/doc/MusicBrainz_API/Rate_Limiting).

Le lecteur USB utilise aussi FFmpeg (voir le tuner : mêmes bibliothèques, mêmes
restrictions, avec en plus les décodeurs ALAC, WavPack et Monkey's Audio et les
formats AIFF et PCM). TagLib ne lit que les étiquettes : ni les images intégrées
ni le son.

## Pilotes graphiques

Mesa (MIT) sous Linux. Sur l'Orange Pi 4 Pro uniquement, le pilote GPU
propriétaire fourni par l'image Orange Pi est autorisé (dérogation du cahier des
charges, §8.2). Il n'est ni copié dans ce dépôt ni inclus dans les paquets.
