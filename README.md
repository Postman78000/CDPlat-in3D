# CDPlat-in3D

Lecteur de CD audio connecté.

> [!IMPORTANT]
> **Seule une IA modifie le code source de ce dépôt.** Aucune modification écrite à la main et aucune
> pull request ne sont acceptées.
>
> Toute demande de correction ou d'évolution **doit impérativement passer par les
> [issues](https://github.com/Postman78000/CDPlat-in3D/issues/new/choose)**, avec le plus de détails
> possible. L'IA, avec l'accord du propriétaire du dépôt, donne suite ou non à la demande.
> Voir [CONTRIBUTING.md](CONTRIBUTING.md).

Compilation et publication : [docs/README_BUILD.md](docs/README_BUILD.md).

<!-- version:debut -->
## Dernière version publiée : 3.7.0

[Télécharger la version 3.7.0](https://github.com/Postman78000/CDPlat-in3D/releases/tag/v3.7.0)

Prenez `CDPlat-in3D-3.7.0-win64-setup.exe` pour une installation, ou le zip pour une version portable.
L'APK `CDPlat-in3D-3.7.0-android-arm64.apk` est la version Android (préliminaire).

## Pré-version 4.1.0

[Télécharger la pré-version 4.1.0](https://github.com/Postman78000/CDPlat-in3D/releases/tag/v4.1.0) : une seule interface, à dix styles, sur Windows,
Linux, Raspberry Pi et Android. Champagne est le style par défaut ; un appui long hors de toute touche
permet d'en choisir un autre. Cette version ajoute le paquet Raspberry Pi OS 32 bits (dont le Pi Zero W)
et installe elle-même les bibliothèques manquantes sous Linux. Essais faits : le paquet 32 bits sur un
Raspberry Pi 3 en système 32 bits, le paquet 64 bits en chroot émulé. Les autres paquets sont construits,
pas encore installés ; la fluidité sur Pi Zero W n'est pas mesurée.

| Système | Fichier |
|---|---|
| Windows 10 / 11 | `CDPlat-in3D-4.1.0-win64-setup.exe`, ou le zip pour une version portable |
| Android (sans lecteur de CD) | `CDPlat-in3D-4.1.0-android-arm64.apk` |
| Debian 13 / Raspberry Pi OS 64 bits | `cdplat-in3d_4.1.0_arm64.deb` |
| Raspberry Pi OS 32 bits (Pi Zero W, Pi 1 à 4) | `cdplat-in3d_4.1.0_armhf.deb` |
| Debian 13, PC 64 bits | `cdplat-in3d_4.1.0_amd64.deb` |

Les limites connues et les empreintes SHA-256 accompagnent chaque version.

Toutes les versions : [releases](https://github.com/Postman78000/CDPlat-in3D/releases).
<!-- version:fin -->
