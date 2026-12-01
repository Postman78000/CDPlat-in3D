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
projet (`plugins/player_champagne_gles/render/gl.h`) : aucun lien avec
`libEGL` ni `libGLESv2`.

## Pochettes (interfaces 2D et 3D)

| Composant | Version | Licence | Provenance |
|---|---|---|---|
| libwebp | vcpkg (Windows) ; `libwebp-dev` sous Linux | BSD-3-Clause | https://chromium.googlesource.com/webm/libwebp |

Il convertit les pochettes WebP en PNG, avec `stb_image_write`.

## Interface 2D et lecteur

libcurl (licence curl), zlib (licence zlib), FFTW (GPL v2 ou ultérieure),
nlohmann/json (MIT), miniaudio (domaine public ou MIT-0), webview (MIT).

## Pilotes graphiques

Mesa (MIT) sous Linux. Sur l'Orange Pi 4 Pro uniquement, le pilote GPU
propriétaire fourni par l'image Orange Pi est autorisé (dérogation du cahier des
charges, §8.2). Il n'est ni copié dans ce dépôt ni inclus dans les paquets.
